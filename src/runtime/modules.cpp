#include "modules.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>
#include <filesystem>
#include <regex>
#include <ctime>
#include <cstdio>

#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#define PNH_HAS_X86_AVX2_DISPATCH 1
#else
#define PNH_HAS_X86_AVX2_DISPATCH 0
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#endif

namespace pnh {

namespace {

double val_as_double(const Value& v) {
    if (v.is_int()) return static_cast<double>(std::get<int64_t>(v.data));
    if (v.is_float()) return std::get<double>(v.data);
    throw std::runtime_error("Expected numeric value.");
}

std::vector<double> read_numeric_list(const Value& value, const char* module_function) {
    if (!std::holds_alternative<ListPtr>(value.data)) {
        throw std::runtime_error(std::string(module_function) + "() expects a list of numbers.");
    }
    const auto& list = *std::get<ListPtr>(value.data);
    if (list.empty()) throw std::runtime_error(std::string(module_function) + "() does not accept an empty list.");
    std::vector<double> values;
    values.reserve(list.size());
    for (const auto& item : list) {
        const double number = val_as_double(item);
        if (!std::isfinite(number)) throw std::runtime_error(std::string(module_function) + "() requires finite numbers.");
        values.push_back(number);
    }
    return values;
}

bool utf8_boundaries(const std::string& text, std::vector<size_t>& boundaries) {
    boundaries.clear();
    boundaries.reserve(text.size() + 1);
    size_t i = 0;
    while (i < text.size()) {
        boundaries.push_back(i);
        const auto lead = static_cast<unsigned char>(text[i]);
        uint32_t codepoint = 0;
        size_t width = 0;
        uint32_t minimum = 0;
        if (lead <= 0x7F) { codepoint = lead; width = 1; minimum = 0; }
        else if (lead >= 0xC2 && lead <= 0xDF) { codepoint = lead & 0x1F; width = 2; minimum = 0x80; }
        else if (lead >= 0xE0 && lead <= 0xEF) { codepoint = lead & 0x0F; width = 3; minimum = 0x800; }
        else if (lead >= 0xF0 && lead <= 0xF4) { codepoint = lead & 0x07; width = 4; minimum = 0x10000; }
        else return false;
        if (width > text.size() - i) return false;
        for (size_t j = 1; j < width; ++j) {
            const auto continuation = static_cast<unsigned char>(text[i + j]);
            if ((continuation & 0xC0) != 0x80) return false;
            codepoint = (codepoint << 6) | (continuation & 0x3F);
        }
        if (codepoint < minimum || codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF))
            return false;
        i += width;
    }
    boundaries.push_back(text.size());
    return true;
}

std::vector<size_t> require_utf8_boundaries(const std::string& text, const char* function_name) {
    std::vector<size_t> boundaries;
    if (!utf8_boundaries(text, boundaries))
        throw std::runtime_error(std::string(function_name) + "() expects valid UTF-8 text.");
    return boundaries;
}

std::string encode_utf8(uint32_t codepoint) {
    std::string result;
    if (codepoint <= 0x7F) result.push_back(static_cast<char>(codepoint));
    else if (codepoint <= 0x7FF) {
        result.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        result.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        result.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        result.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return result;
}

#if PNH_HAS_X86_AVX2_DISPATCH
bool host_has_avx2() {
    static const bool available = []() {
        __builtin_cpu_init();
        return __builtin_cpu_supports("avx2");
    }();
    return available;
}

bool host_has_fma() {
    static const bool available = []() {
        __builtin_cpu_init();
        return __builtin_cpu_supports("fma");
    }();
    return available;
}

using MatmulRowKernel = void (*)(double*, const double*, double, size_t);

__attribute__((target("avx2")))
void matmul_accumulate_avx2(double* out, const double* rhs, double lhs, size_t count) {
    const __m256d vlhs = _mm256_set1_pd(lhs);
    size_t j = 0;
    for (; j + 4 <= count; j += 4) {
        const __m256d vo = _mm256_loadu_pd(out + j);
        const __m256d vr = _mm256_loadu_pd(rhs + j);
        _mm256_storeu_pd(out + j, _mm256_add_pd(vo, _mm256_mul_pd(vlhs, vr)));
    }
    for (; j < count; ++j) out[j] += lhs * rhs[j];
}

__attribute__((target("avx2,fma")))
void matmul_accumulate_fma(double* out, const double* rhs, double lhs, size_t count) {
    const __m256d vlhs = _mm256_set1_pd(lhs);
    size_t j = 0;
    for (; j + 4 <= count; j += 4) {
        const __m256d vo = _mm256_loadu_pd(out + j);
        const __m256d vr = _mm256_loadu_pd(rhs + j);
        _mm256_storeu_pd(out + j, _mm256_fmadd_pd(vlhs, vr, vo));
    }
    for (; j < count; ++j) out[j] += lhs * rhs[j];
}

void matmul_accumulate_scalar(double* out, const double* rhs, double lhs, size_t count) {
    for (size_t j = 0; j < count; ++j) out[j] += lhs * rhs[j];
}

MatmulRowKernel matmul_row_kernel() {
    if (host_has_avx2() && host_has_fma()) return matmul_accumulate_fma;
    if (host_has_avx2()) return matmul_accumulate_avx2;
    return matmul_accumulate_scalar;
}

__attribute__((target("avx2")))
void vector_add_avx2(const double* a, const double* b, double* out, size_t count) {
    size_t i = 0;
    for (; i + 4 <= count; i += 4) {
        const __m256d va = _mm256_loadu_pd(a + i);
        const __m256d vb = _mm256_loadu_pd(b + i);
        _mm256_storeu_pd(out + i, _mm256_add_pd(va, vb));
    }
    for (; i < count; ++i) out[i] = a[i] + b[i];
}

__attribute__((target("avx2")))
void vector_mul_avx2(const double* a, const double* b, double* out, size_t count) {
    size_t i = 0;
    for (; i + 4 <= count; i += 4) {
        const __m256d va = _mm256_loadu_pd(a + i);
        const __m256d vb = _mm256_loadu_pd(b + i);
        _mm256_storeu_pd(out + i, _mm256_mul_pd(va, vb));
    }
    for (; i < count; ++i) out[i] = a[i] * b[i];
}
__attribute__((target("avx2")))
double dot_avx2(const double* a, const double* b, size_t count) {
    __m256d acc = _mm256_setzero_pd();
    size_t i = 0;
    for (; i + 4 <= count; i += 4) {
        const __m256d va = _mm256_loadu_pd(a + i);
        const __m256d vb = _mm256_loadu_pd(b + i);
        acc = _mm256_add_pd(acc, _mm256_mul_pd(va, vb));
    }
    alignas(32) double lanes[4];
    _mm256_store_pd(lanes, acc);
    double result = lanes[0] + lanes[1] + lanes[2] + lanes[3];
    for (; i < count; ++i) result += a[i] * b[i];
    return result;
}
#else
bool host_has_avx2() { return false; }
bool host_has_fma() { return false; }
using MatmulRowKernel = void (*)(double*, const double*, double, size_t);
void matmul_accumulate_scalar(double* out, const double* rhs, double lhs, size_t count) {
    for (size_t j = 0; j < count; ++j) out[j] += lhs * rhs[j];
}
MatmulRowKernel matmul_row_kernel() { return matmul_accumulate_scalar; }
void vector_mul_avx2(const double* a, const double* b, double* out, size_t count) {
    for (size_t i = 0; i < count; ++i) out[i] = a[i] * b[i];
}
void vector_add_avx2(const double* a, const double* b, double* out, size_t count) {
    for (size_t i = 0; i < count; ++i) out[i] = a[i] + b[i];
}
double dot_avx2(const double* a, const double* b, size_t count) {
    double result = 0.0;
    for (size_t i = 0; i < count; ++i) result += a[i] * b[i];
    return result;
}
#endif

#ifdef _WIN32
struct WsaInitGuard {
    WsaInitGuard() {
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
    }
    ~WsaInitGuard() { WSACleanup(); }
};

void ensure_wsa() {
    static WsaInitGuard guard;
}

bool socket_send_all(SOCKET socket, const char* data, size_t size) {
    size_t sent = 0;
    while (sent < size) {
        const size_t remaining = size - sent;
        const int chunk = static_cast<int>(std::min(remaining, static_cast<size_t>(std::numeric_limits<int>::max())));
        const int result = send(socket, data + sent, chunk, 0);
        if (result == SOCKET_ERROR || result == 0) return false;
        sent += static_cast<size_t>(result);
    }
    return true;
}
#endif

MapPtr create_machine_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();

    const auto numeric_value = [](const Value& value, const char* function_name) -> double {
        if (value.is_int()) return static_cast<double>(std::get<int64_t>(value.data));
        if (value.is_float()) return std::get<double>(value.data);
        throw std::runtime_error(std::string("machine.") + function_name + "() expects lists of numbers.");
    };

    (*m)["cpu_cores"] = Value(NativeFn([](const std::vector<Value>&, const SourceLocation&) -> Value {
        unsigned int n = std::thread::hardware_concurrency();
        return Value(static_cast<int64_t>(n == 0 ? 1 : n));
    }));

    (*m)["simd_backend"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (!args.empty()) throw std::runtime_error("machine.simd_backend() takes no arguments.");
        return Value(std::string(host_has_avx2() ? "avx2" : "scalar"));
    }));

    (*m)["parallel_sum"] = Value(NativeFn([numeric_value](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.empty() || args.size() > 2 || !std::holds_alternative<ListPtr>(args[0].data)) {
            throw std::runtime_error("machine.parallel_sum(values, workers=0) expects a numeric list and optional worker count.");
        }
        const auto& values = *std::get<ListPtr>(args[0].data);

        unsigned int available = std::thread::hardware_concurrency();
        if (available == 0) available = 1;
        size_t worker_count = available;
        if (args.size() == 2) {
            if (!args[1].is_int() || std::get<int64_t>(args[1].data) < 0 || std::get<int64_t>(args[1].data) > 256) {
                throw std::runtime_error("machine.parallel_sum() worker count must be an integer from 0 to 256.");
            }
            if (std::get<int64_t>(args[1].data) > 0) worker_count = static_cast<size_t>(std::get<int64_t>(args[1].data));
        }
        if (values.empty()) return Value(0.0);

        // Thread startup dominates small inputs; keep them allocation-free and sequential.
        constexpr size_t parallel_threshold = 16U * 1024U;
        if (values.size() <= parallel_threshold || worker_count == 1) {
            double total = 0.0;
            for (const auto& value : values) total += numeric_value(value, "parallel_sum");
            return Value(total);
        }

        // Convert and validate once on the caller thread, both avoiding exceptions escaping
        // worker threads and removing repeated variant checks from the summation loop.
        std::vector<double> numbers;
        numbers.reserve(values.size());
        for (const auto& value : values) numbers.push_back(numeric_value(value, "parallel_sum"));

        // Keep each worker busy enough to amortize thread startup and scheduling overhead.
        constexpr size_t min_items_per_worker = 16U * 1024U;
        const size_t useful_workers = 1 + (numbers.size() - 1) / min_items_per_worker;
        worker_count = std::min({worker_count, useful_workers, numbers.size()});
        if (worker_count <= 1) {
            double total = 0.0;
            for (double value : numbers) total += value;
            return Value(total);
        }

        std::vector<double> partials(worker_count, 0.0);
        std::vector<std::jthread> workers;
        workers.reserve(worker_count);
        for (size_t worker = 0; worker < worker_count; ++worker) {
            const size_t begin = numbers.size() * worker / worker_count;
            const size_t end = numbers.size() * (worker + 1) / worker_count;
            workers.emplace_back([&, worker, begin, end]() {
                double sum = 0.0;
                for (size_t i = begin; i < end; ++i) sum += numbers[i];
                partials[worker] = sum;
            });
        }
        workers.clear(); // jthread destructors join before partial results are read.
        double total = 0.0;
        for (double partial : partials) total += partial;
        return Value(total);
    }));

    (*m)["vector_add"] = Value(NativeFn([numeric_value](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<ListPtr>(args[0].data) || !std::holds_alternative<ListPtr>(args[1].data))
            throw std::runtime_error("machine.vector_add(a, b) expects two numeric lists.");
        const auto& a = *std::get<ListPtr>(args[0].data);
        const auto& b = *std::get<ListPtr>(args[1].data);
        if (a.size() != b.size()) throw std::runtime_error("machine.vector_add() lists must have the same length.");
        std::vector<double> left(a.size()), right(b.size()), sums(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            left[i] = numeric_value(a[i], "vector_add");
            right[i] = numeric_value(b[i], "vector_add");
        }
        if (host_has_avx2()) vector_add_avx2(left.data(), right.data(), sums.data(), sums.size());
        else for (size_t i = 0; i < left.size(); ++i) sums[i] = left[i] + right[i];
        auto result = std::make_shared<std::vector<Value>>();
        result->reserve(sums.size());
        for (double value : sums) result->emplace_back(value);
        return Value(std::move(result));
    }));

    (*m)["vector_mul"] = Value(NativeFn([numeric_value](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<ListPtr>(args[0].data) || !std::holds_alternative<ListPtr>(args[1].data))
            throw std::runtime_error("machine.vector_mul(a, b) expects two numeric lists.");
        const auto& a = *std::get<ListPtr>(args[0].data);
        const auto& b = *std::get<ListPtr>(args[1].data);
        if (a.size() != b.size()) throw std::runtime_error("machine.vector_mul() lists must have the same length.");
        std::vector<double> left(a.size()), right(a.size()), products(a.size());
        for (size_t i = 0; i < a.size(); ++i) {
            left[i] = numeric_value(a[i], "vector_mul");
            right[i] = numeric_value(b[i], "vector_mul");
        }
        if (host_has_avx2()) vector_mul_avx2(left.data(), right.data(), products.data(), products.size());
        else for (size_t i = 0; i < left.size(); ++i) products[i] = left[i] * right[i];
        auto result = std::make_shared<std::vector<Value>>();
        result->reserve(products.size());
        for (double value : products) result->emplace_back(value);
        return Value(std::move(result));
    }));    (*m)["dot"] = Value(NativeFn([numeric_value](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<ListPtr>(args[0].data) || !std::holds_alternative<ListPtr>(args[1].data)) {
            throw std::runtime_error("machine.dot(a, b) expects two numeric lists.");
        }
        const auto& a = *std::get<ListPtr>(args[0].data);
        const auto& b = *std::get<ListPtr>(args[1].data);
        if (a.size() != b.size()) throw std::runtime_error("machine.dot() lists must have the same length.");
        std::vector<double> left(a.size());
        std::vector<double> right(b.size());
        for (size_t i = 0; i < a.size(); ++i) {
            left[i] = numeric_value(a[i], "dot");
            right[i] = numeric_value(b[i], "dot");
        }
        if (host_has_avx2()) return Value(dot_avx2(left.data(), right.data(), left.size()));
        double result = 0.0;
        for (size_t i = 0; i < left.size(); ++i) result += left[i] * right[i];
        return Value(result);
    }));

    (*m)["os"] = Value(NativeFn([](const std::vector<Value>&, const SourceLocation&) -> Value {
#ifdef _WIN32
        return Value(std::string("Windows"));
#elif defined(__APPLE__)
        return Value(std::string("macOS"));
#else
        return Value(std::string("Linux"));
#endif
    }));

    (*m)["arch"] = Value(NativeFn([](const std::vector<Value>&, const SourceLocation&) -> Value {
#if defined(__x86_64__) || defined(_M_X64)
        return Value(std::string("x86_64"));
#elif defined(__aarch64__) || defined(_M_ARM64)
        return Value(std::string("arm64"));
#else
        return Value(std::string("unknown"));
#endif
    }));

    (*m)["memory_mb"] = Value(NativeFn([](const std::vector<Value>&, const SourceLocation&) -> Value {
#ifdef _WIN32
        MEMORYSTATUSEX st{};
        st.dwLength = sizeof(st);
        if (GlobalMemoryStatusEx(&st)) {
            return Value(static_cast<int64_t>(st.ullTotalPhys / (1024ULL * 1024ULL)));
        }
#endif
        return Value(int64_t{0});
    }));

    (*m)["clock_ms"] = Value(NativeFn([](const std::vector<Value>&, const SourceLocation&) -> Value {
        auto now = std::chrono::steady_clock::now().time_since_epoch();
        return Value(std::chrono::duration<double, std::milli>(now).count());
    }));

    return m;
}

MapPtr create_str_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();
    const auto require_string = [](const std::vector<Value>& args, size_t count, const char* name) -> const std::string& {
        if (args.size() != count || !args[0].is_string())
            throw std::runtime_error(std::string("str.") + name + "() received invalid arguments.");
        return std::get<std::string>(args[0].data);
    };
    const auto unary_string = [require_string](const char* name, std::function<std::string(const std::string&)> operation) {
        return Value(NativeFn([name, require_string, operation = std::move(operation)](const std::vector<Value>& args,
                                                                                       const SourceLocation&) -> Value {
            return Value(operation(require_string(args, 1, name)));
        }));
    };
    (*m)["trim"] = unary_string("trim", [](const std::string& text) {
        size_t begin = 0, end = text.size();
        while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
        while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
        return text.substr(begin, end - begin);
    });
    (*m)["upper"] = unary_string("upper", [](const std::string& text) {
        std::string result = text;
        for (char& ch : result) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return result;
    });
    (*m)["lower"] = unary_string("lower", [](const std::string& text) {
        std::string result = text;
        for (char& ch : result) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return result;
    });
    (*m)["contains"] = Value(NativeFn([require_string](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[0].is_string() || !args[1].is_string())
            throw std::runtime_error("str.contains(text, part) expects two strings.");
        return Value(require_string(args, 2, "contains").find(std::get<std::string>(args[1].data)) != std::string::npos);
    }));
    (*m)["starts_with"] = Value(NativeFn([require_string](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[0].is_string() || !args[1].is_string())
            throw std::runtime_error("str.starts_with(text, prefix) expects two strings.");
        const auto& text = require_string(args, 2, "starts_with");
        const auto& prefix = std::get<std::string>(args[1].data);
        return Value(text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0);
    }));
    (*m)["ends_with"] = Value(NativeFn([require_string](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[0].is_string() || !args[1].is_string())
            throw std::runtime_error("str.ends_with(text, suffix) expects two strings.");
        const auto& text = require_string(args, 2, "ends_with");
        const auto& suffix = std::get<std::string>(args[1].data);
        return Value(text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0);
    }));
    (*m)["replace"] = Value(NativeFn([require_string](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3 || !args[0].is_string() || !args[1].is_string() || !args[2].is_string())
            throw std::runtime_error("str.replace(text, old, new) expects three strings.");
        std::string result = require_string(args, 3, "replace");
        const auto& old_text = std::get<std::string>(args[1].data);
        const auto& new_text = std::get<std::string>(args[2].data);
        if (old_text.empty()) throw std::runtime_error("str.replace() old value cannot be empty.");
        size_t position = 0;
        while ((position = result.find(old_text, position)) != std::string::npos) {
            result.replace(position, old_text.size(), new_text);
            position += new_text.size();
        }
        return Value(std::move(result));
    }));
    (*m)["split"] = Value(NativeFn([require_string](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[0].is_string() || !args[1].is_string())
            throw std::runtime_error("str.split(text, separator) expects two strings.");
        const auto& text = require_string(args, 2, "split");
        const auto& separator = std::get<std::string>(args[1].data);
        if (separator.empty()) throw std::runtime_error("str.split() separator cannot be empty.");
        auto parts = std::make_shared<std::vector<Value>>();
        size_t begin = 0, found = 0;
        while ((found = text.find(separator, begin)) != std::string::npos) {
            parts->emplace_back(text.substr(begin, found - begin));
            begin = found + separator.size();
        }
        parts->emplace_back(text.substr(begin));
        return Value(std::move(parts));
    }));
    (*m)["join"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<ListPtr>(args[0].data) || !args[1].is_string())
            throw std::runtime_error("str.join(parts, separator) expects a list and a string separator.");
        const auto& parts = *std::get<ListPtr>(args[0].data);
        const auto& separator = std::get<std::string>(args[1].data);
        std::string result;
        for (size_t i = 0; i < parts.size(); ++i) {
            if (!parts[i].is_string()) throw std::runtime_error("str.join() list elements must all be strings.");
            if (i) result += separator;
            result += std::get<std::string>(parts[i].data);
        }
        return Value(std::move(result));
    }));
    return m;
}

MapPtr create_random_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();
    auto engine = std::make_shared<std::mt19937_64>(std::random_device{}());
    auto engine_mutex = std::make_shared<std::mutex>();

    (*m)["seed"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !args[0].is_int()) throw std::runtime_error("random.seed(value) expects one integer.");
        std::lock_guard<std::mutex> lock(*engine_mutex);
        engine->seed(static_cast<uint64_t>(std::get<int64_t>(args[0].data)));
        return Value();
    }));
    (*m)["random"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (!args.empty()) throw std::runtime_error("random.random() takes no arguments.");
        std::lock_guard<std::mutex> lock(*engine_mutex);
        return Value(std::generate_canonical<double, 53>(*engine));
    }));
    (*m)["uniform"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("random.uniform(minimum, maximum) expects two numbers.");
        const double low = val_as_double(args[0]), high = val_as_double(args[1]);
        if (!std::isfinite(low) || !std::isfinite(high) || low > high)
            throw std::runtime_error("random.uniform() requires finite bounds with minimum <= maximum.");
        std::lock_guard<std::mutex> lock(*engine_mutex);
        return Value(std::uniform_real_distribution<double>(low, high)(*engine));
    }));
    (*m)["randint"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[0].is_int() || !args[1].is_int())
            throw std::runtime_error("random.randint(minimum, maximum) expects two integers.");
        const int64_t low = std::get<int64_t>(args[0].data), high = std::get<int64_t>(args[1].data);
        if (low > high) throw std::runtime_error("random.randint() minimum cannot exceed maximum.");
        std::lock_guard<std::mutex> lock(*engine_mutex);
        return Value(std::uniform_int_distribution<int64_t>(low, high)(*engine));
    }));
    (*m)["choice"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<ListPtr>(args[0].data))
            throw std::runtime_error("random.choice(values) expects one list.");
        const auto& values = *std::get<ListPtr>(args[0].data);
        if (values.empty()) throw std::runtime_error("random.choice() cannot choose from an empty list.");
        std::lock_guard<std::mutex> lock(*engine_mutex);
        return values[std::uniform_int_distribution<size_t>(0, values.size() - 1)(*engine)];
    }));
    (*m)["shuffle"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<ListPtr>(args[0].data))
            throw std::runtime_error("random.shuffle(values) expects one list.");
        auto result = std::make_shared<std::vector<Value>>(*std::get<ListPtr>(args[0].data));
        std::lock_guard<std::mutex> lock(*engine_mutex);
        std::shuffle(result->begin(), result->end(), *engine);
        return Value(std::move(result));
    }));
    (*m)["sample"] = Value(NativeFn([engine, engine_mutex](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<ListPtr>(args[0].data) || !args[1].is_int())
            throw std::runtime_error("random.sample(values, count) expects a list and an integer count.");
        auto values = *std::get<ListPtr>(args[0].data);
        const int64_t count = std::get<int64_t>(args[1].data);
        if (count < 0 || static_cast<uint64_t>(count) > values.size())
            throw std::runtime_error("random.sample() count must be between zero and the list length.");
        std::lock_guard<std::mutex> lock(*engine_mutex);
        for (size_t i = 0; i < static_cast<size_t>(count); ++i) {
            std::uniform_int_distribution<size_t> pick(i, values.size() - 1);
            std::swap(values[i], values[pick(*engine)]);
        }
        values.resize(static_cast<size_t>(count));
        return Value(std::make_shared<std::vector<Value>>(std::move(values)));
    }));
    return m;
}

MapPtr create_stats_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();
    const auto reduce = [](const char* name, std::function<double(const std::vector<double>&)> operation) {
        return Value(NativeFn([name, operation = std::move(operation)](const std::vector<Value>& args,
                                                                       const SourceLocation&) -> Value {
            if (args.size() != 1) throw std::runtime_error(std::string("stats.") + name + "() expects one numeric list.");
            const std::string function_name = std::string("stats.") + name;
            const double result = operation(read_numeric_list(args[0], function_name.c_str()));
            if (!std::isfinite(result)) throw std::runtime_error(std::string("stats.") + name + "() result is not finite.");
            return Value(result);
        }));
    };
    (*m)["mean"] = reduce("mean", [](const std::vector<double>& values) {
        return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
    });
    (*m)["median"] = reduce("median", [](const std::vector<double>& values) {
        auto sorted = values;
        const size_t middle = sorted.size() / 2;
        std::nth_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(middle), sorted.end());
        if (sorted.size() % 2 != 0) return sorted[middle];
        const double upper = sorted[middle];
        const double lower = *std::max_element(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(middle));
        return lower / 2.0 + upper / 2.0;
    });
    (*m)["variance"] = reduce("variance", [](const std::vector<double>& values) {
        const double mean = std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
        double sum = 0.0;
        for (double value : values) { const double delta = value - mean; sum += delta * delta; }
        return sum / static_cast<double>(values.size());
    });
    (*m)["stdev"] = reduce("stdev", [](const std::vector<double>& values) {
        const double mean = std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
        double sum = 0.0;
        for (double value : values) { const double delta = value - mean; sum += delta * delta; }
        return std::sqrt(sum / static_cast<double>(values.size()));
    });
    (*m)["min"] = reduce("min", [](const std::vector<double>& values) {
        return *std::min_element(values.begin(), values.end());
    });
    (*m)["max"] = reduce("max", [](const std::vector<double>& values) {
        return *std::max_element(values.begin(), values.end());
    });
    (*m)["normalize"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("stats.normalize(values) expects one numeric list.");
        auto values = read_numeric_list(args[0], "stats.normalize");
        const auto bounds = std::minmax_element(values.begin(), values.end());
        const double low = *bounds.first, span = *bounds.second - low;
        auto result = std::make_shared<std::vector<Value>>();
        result->reserve(values.size());
        for (double value : values) result->emplace_back(span == 0.0 ? 0.0 : (value - low) / span);
        return Value(std::move(result));
    }));
    return m;
}

MapPtr create_math_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();
    (*m)["pi"] = Value(3.14159265358979323846);
    (*m)["e"] = Value(2.71828182845904523536);

    const auto unary = [](const char* name, double (*operation)(double), bool positive_only = false,
                          bool non_negative = false) {
        return Value(NativeFn([name, operation, positive_only, non_negative](const std::vector<Value>& args,
                                                                           const SourceLocation&) -> Value {
            if (args.size() != 1) throw std::runtime_error(std::string("math.") + name + "() expects one number.");
            const double value = val_as_double(args[0]);
            if (!std::isfinite(value)) throw std::runtime_error(std::string("math.") + name + "() requires a finite number.");
            if (positive_only && value <= 0.0) throw std::runtime_error(std::string("math.") + name + "() requires a value greater than zero.");
            if (non_negative && value < 0.0) throw std::runtime_error(std::string("math.") + name + "() requires a non-negative value.");
            const double result = operation(value);
            if (!std::isfinite(result)) throw std::runtime_error(std::string("math.") + name + "() result is not finite.");
            return Value(result);
        }));
    };

    (*m)["sqrt"] = unary("sqrt", static_cast<double(*)(double)>(std::sqrt), false, true);
    (*m)["sin"] = unary("sin", static_cast<double(*)(double)>(std::sin));
    (*m)["cos"] = unary("cos", static_cast<double(*)(double)>(std::cos));
    (*m)["tan"] = unary("tan", static_cast<double(*)(double)>(std::tan));
    (*m)["exp"] = unary("exp", static_cast<double(*)(double)>(std::exp));
    (*m)["log"] = unary("log", static_cast<double(*)(double)>(std::log), true);
    (*m)["log10"] = unary("log10", static_cast<double(*)(double)>(std::log10), true);
    (*m)["floor"] = unary("floor", static_cast<double(*)(double)>(std::floor));
    (*m)["ceil"] = unary("ceil", static_cast<double(*)(double)>(std::ceil));
    (*m)["round"] = unary("round", static_cast<double(*)(double)>(std::round));
    (*m)["abs"] = unary("abs", static_cast<double(*)(double)>(std::fabs));

    (*m)["pow"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("math.pow(base, exponent) expects two numbers.");
        const double base = val_as_double(args[0]), exponent = val_as_double(args[1]);
        if (!std::isfinite(base) || !std::isfinite(exponent)) throw std::runtime_error("math.pow() requires finite inputs.");
        const double result = std::pow(base, exponent);
        if (!std::isfinite(result)) throw std::runtime_error("math.pow() result is not finite.");
        return Value(result);
    }));
    (*m)["min"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("math.min(a, b) expects two numbers.");
        const double a = val_as_double(args[0]), b = val_as_double(args[1]);
        if (!std::isfinite(a) || !std::isfinite(b)) throw std::runtime_error("math.min() requires finite inputs.");
        return Value(std::min(a, b));
    }));
    (*m)["max"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("math.max(a, b) expects two numbers.");
        const double a = val_as_double(args[0]), b = val_as_double(args[1]);
        if (!std::isfinite(a) || !std::isfinite(b)) throw std::runtime_error("math.max() requires finite inputs.");
        return Value(std::max(a, b));
    }));
    (*m)["clamp"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3) throw std::runtime_error("math.clamp(value, minimum, maximum) expects three numbers.");
        const double value = val_as_double(args[0]), low = val_as_double(args[1]), high = val_as_double(args[2]);
        if (!std::isfinite(value) || !std::isfinite(low) || !std::isfinite(high))
            throw std::runtime_error("math.clamp() requires finite inputs.");
        if (low > high) throw std::runtime_error("math.clamp() minimum cannot exceed maximum.");
        return Value(std::clamp(value, low, high));
    }));

    (*m)["asin"] = unary("asin", static_cast<double(*)(double)>(std::asin), false, false);
    (*m)["acos"] = unary("acos", static_cast<double(*)(double)>(std::acos), false, false);
    (*m)["atan"] = unary("atan", static_cast<double(*)(double)>(std::atan));
    (*m)["sinh"] = unary("sinh", static_cast<double(*)(double)>(std::sinh));
    (*m)["cosh"] = unary("cosh", static_cast<double(*)(double)>(std::cosh));
    (*m)["tanh"] = unary("tanh", static_cast<double(*)(double)>(std::tanh));
    (*m)["asinh"] = unary("asinh", static_cast<double(*)(double)>(std::asinh));
    (*m)["acosh"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("math.acosh() expects one number.");
        const double x = val_as_double(args[0]);
        if (!std::isfinite(x) || x < 1.0) throw std::runtime_error("math.acosh() requires a finite value >= 1.");
        const double result = std::acosh(x);
        if (!std::isfinite(result)) throw std::runtime_error("math.acosh() result is not finite.");
        return Value(result);
    }));
    (*m)["atanh"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("math.atanh() expects one number.");
        const double x = val_as_double(args[0]);
        if (!std::isfinite(x) || x <= -1.0 || x >= 1.0)
            throw std::runtime_error("math.atanh() requires a finite value strictly between -1 and 1.");
        return Value(std::atanh(x));
    }));
    (*m)["exp2"] = unary("exp2", static_cast<double(*)(double)>(std::exp2));
    (*m)["log2"] = unary("log2", static_cast<double(*)(double)>(std::log2), true);
    (*m)["cbrt"] = unary("cbrt", static_cast<double(*)(double)>(std::cbrt));
    (*m)["trunc"] = unary("trunc", static_cast<double(*)(double)>(std::trunc));
    (*m)["degrees"] = unary("degrees", [](double x) { return x * (180.0 / 3.14159265358979323846); });
    (*m)["radians"] = unary("radians", [](double x) { return x * (3.14159265358979323846 / 180.0); });
    (*m)["is_finite"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("math.is_finite() expects one number.");
        return Value(std::isfinite(val_as_double(args[0])));
    }));
    (*m)["is_nan"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("math.is_nan() expects one number.");
        return Value(std::isnan(val_as_double(args[0])));
    }));
    (*m)["is_integer"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("math.is_integer() expects one number.");
        const double value = val_as_double(args[0]);
        return Value(std::isfinite(value) && std::trunc(value) == value);
    }));

    (*m)["atan2"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("math.atan2(y, x) expects two numbers.");
        const double y = val_as_double(args[0]), x = val_as_double(args[1]);
        if (!std::isfinite(x) || !std::isfinite(y)) throw std::runtime_error("math.atan2() requires finite inputs.");
        return Value(std::atan2(y, x));
    }));
    (*m)["hypot"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("math.hypot(x, y) expects two numbers.");
        const double x = val_as_double(args[0]), y = val_as_double(args[1]);
        if (!std::isfinite(x) || !std::isfinite(y)) throw std::runtime_error("math.hypot() requires finite inputs.");
        const double result = std::hypot(x, y);
        if (!std::isfinite(result)) throw std::runtime_error("math.hypot() result is not finite.");
        return Value(result);
    }));
    (*m)["lerp"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3) throw std::runtime_error("math.lerp(start, end, amount) expects three numbers.");
        const double start = val_as_double(args[0]), end = val_as_double(args[1]), amount = val_as_double(args[2]);
        if (!std::isfinite(start) || !std::isfinite(end) || !std::isfinite(amount))
            throw std::runtime_error("math.lerp() requires finite inputs.");
        const double result = std::lerp(start, end, amount);
        if (!std::isfinite(result)) throw std::runtime_error("math.lerp() result is not finite.");
        return Value(result);
    }));
    (*m)["sign"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("math.sign() expects one number.");
        const double value = val_as_double(args[0]);
        if (!std::isfinite(value)) throw std::runtime_error("math.sign() requires a finite number.");
        return Value(static_cast<int64_t>((value > 0.0) - (value < 0.0)));
    }));
    (*m)["mod"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("math.mod(a, b) expects two numbers.");
        const double a = val_as_double(args[0]), b = val_as_double(args[1]);
        if (!std::isfinite(a) || !std::isfinite(b) || b == 0.0)
            throw std::runtime_error("math.mod() requires finite inputs and a non-zero divisor.");
        const double result = std::fmod(a, b);
        if (!std::isfinite(result)) throw std::runtime_error("math.mod() result is not finite.");
        return Value(result);
    }));
    (*m)["round_to"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[1].is_int())
            throw std::runtime_error("math.round_to(value, digits) expects a number and an integer digit count.");
        const double value = val_as_double(args[0]);
        const int64_t digits = std::get<int64_t>(args[1].data);
        if (!std::isfinite(value) || digits < -12 || digits > 12)
            throw std::runtime_error("math.round_to() requires a finite value and digits in -12..12.");
        const double scale = std::pow(10.0, static_cast<double>(digits));
        const double result = std::round(value * scale) / scale;
        if (!std::isfinite(result)) throw std::runtime_error("math.round_to() result is not finite.");
        return Value(result);
    }));
    (*m)["distance"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 4) throw std::runtime_error("math.distance(x1, y1, x2, y2) expects four numbers.");
        const double x1 = val_as_double(args[0]), y1 = val_as_double(args[1]);
        const double x2 = val_as_double(args[2]), y2 = val_as_double(args[3]);
        if (!std::isfinite(x1) || !std::isfinite(y1) || !std::isfinite(x2) || !std::isfinite(y2))
            throw std::runtime_error("math.distance() requires finite coordinates.");
        const double result = std::hypot(x2 - x1, y2 - y1);
        if (!std::isfinite(result)) throw std::runtime_error("math.distance() result is not finite.");
        return Value(result);
    }));
    return m;
}
MapPtr create_tensor_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();

    const auto make_filled = [](const std::vector<Value>& args, double fill, const char* name) -> Value {
        if (args.size() > 2) {
            throw std::runtime_error(std::string("tensor.") + name + "() accepts at most two dimensions.");
        }
        int64_t rows = 1;
        int64_t cols = 1;
        if (!args.empty()) {
            if (!args[0].is_int()) throw std::runtime_error(std::string("tensor.") + name + "() dimensions must be integers.");
            rows = std::get<int64_t>(args[0].data);
            cols = rows;
        }
        if (args.size() == 2) {
            if (!args[1].is_int()) throw std::runtime_error(std::string("tensor.") + name + "() dimensions must be integers.");
            cols = std::get<int64_t>(args[1].data);
        }
        if (rows < 0 || cols < 0) {
            throw std::runtime_error(std::string("tensor.") + name + "() dimensions cannot be negative.");
        }
        const auto max_elements = std::vector<double>().max_size();
        if (cols != 0 && static_cast<uint64_t>(rows) > max_elements / static_cast<uint64_t>(cols)) {
            throw std::runtime_error(std::string("tensor.") + name + "() dimensions are too large.");
        }
        auto t = std::make_shared<TensorVal>();
        t->rows = rows;
        t->cols = cols;
        t->data.assign(static_cast<size_t>(rows) * static_cast<size_t>(cols), fill);
        return Value(std::move(t));
    };

    (*m)["zeros"] = Value(NativeFn([make_filled](const std::vector<Value>& args, const SourceLocation&) -> Value {
        return make_filled(args, 0.0, "zeros");
    }));

    (*m)["ones"] = Value(NativeFn([make_filled](const std::vector<Value>& args, const SourceLocation&) -> Value {
        return make_filled(args, 1.0, "ones");
    }));

    (*m)["from"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<ListPtr>(args[0].data)) {
            throw std::runtime_error("tensor.from() expects one non-empty 2D list.");
        }
        const auto& outer = *std::get<ListPtr>(args[0].data);
        if (outer.empty() || !std::holds_alternative<ListPtr>(outer.front().data)) {
            throw std::runtime_error("tensor.from() expects a non-empty 2D list.");
        }
        const auto& first_row = *std::get<ListPtr>(outer.front().data);
        if (first_row.empty()) throw std::runtime_error("tensor.from() rows cannot be empty.");

        auto t = std::make_shared<TensorVal>();
        t->rows = static_cast<int64_t>(outer.size());
        t->cols = static_cast<int64_t>(first_row.size());
        if (t->cols != 0 && static_cast<uint64_t>(t->rows) > t->data.max_size() / static_cast<uint64_t>(t->cols)) {
            throw std::runtime_error("tensor.from() dimensions are too large.");
        }
        t->data.reserve(static_cast<size_t>(t->rows) * static_cast<size_t>(t->cols));
        for (const auto& row_val : outer) {
            if (!std::holds_alternative<ListPtr>(row_val.data)) {
                throw std::runtime_error("tensor.from() expects every row to be a list.");
            }
            const auto& row = *std::get<ListPtr>(row_val.data);
            if (row.size() != static_cast<size_t>(t->cols)) {
                throw std::runtime_error("tensor.from() rows must all have the same length.");
            }
            for (const auto& cell : row) t->data.push_back(val_as_double(cell));
        }
        return Value(std::move(t));
    }));

    const auto require_tensor = [](const std::vector<Value>& args, const char* name) -> TensorPtr {
        if (args.size() != 1 || !std::holds_alternative<TensorPtr>(args[0].data))
            throw std::runtime_error(std::string("tensor.") + name + "() expects one Tensor.");
        return std::get<TensorPtr>(args[0].data);
    };

    (*m)["matmul"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<TensorPtr>(args[0].data) ||
            !std::holds_alternative<TensorPtr>(args[1].data))
            throw std::runtime_error("tensor.matmul(a, b) expects two Tensors.");
        const auto& a = *std::get<TensorPtr>(args[0].data);
        const auto& b = *std::get<TensorPtr>(args[1].data);
        if (a.cols != b.rows) throw std::runtime_error("tensor.matmul() shape mismatch.");
        const size_t rows = static_cast<size_t>(a.rows), inner = static_cast<size_t>(a.cols);
        const size_t cols = static_cast<size_t>(b.cols);
        if ((cols && rows > std::vector<double>().max_size() / cols) ||
            (inner && rows > std::vector<double>().max_size() / inner) ||
            (inner && cols > std::vector<double>().max_size() / inner))
            throw std::runtime_error("tensor.matmul() tensor is too large.");
        if (a.data.size() != rows * inner || b.data.size() != inner * cols)
            throw std::runtime_error("tensor.matmul() received inconsistent Tensor storage.");
        auto out = std::make_shared<TensorVal>();
        out->rows = a.rows; out->cols = b.cols; out->data.assign(rows * cols, 0.0);
        constexpr size_t tile = 32;
        const MatmulRowKernel row_kernel = matmul_row_kernel();
        const auto compute_rows = [&](size_t row_begin, size_t row_end) {
            for (size_t i0 = row_begin; i0 < row_end; i0 += tile)
                for (size_t k0 = 0; k0 < inner; k0 += tile)
                    for (size_t j0 = 0; j0 < cols; j0 += tile)
                        for (size_t i = i0; i < std::min(row_end, i0 + tile); ++i)
                            for (size_t k = k0; k < std::min(inner, k0 + tile); ++k) {
                                const double aik = a.data[i * inner + k];
                                const size_t j_end = std::min(cols, j0 + tile);
                                row_kernel(out->data.data() + i * cols + j0,
                                            b.data.data() + k * cols + j0, aik, j_end - j0);
                            }
        };
        constexpr size_t parallel_work_threshold = 1U << 20;
        const size_t row_work = inner * cols;
        const bool enough_work = rows >= 32 && inner >= 32 && cols >= 32 && row_work != 0 &&
                                 rows >= (parallel_work_threshold / row_work + (parallel_work_threshold % row_work != 0 ? 1 : 0));
        unsigned int cores = std::thread::hardware_concurrency();
        if (cores == 0) cores = 1;
        const size_t worker_count = enough_work ? std::min(static_cast<size_t>(cores), rows) : 1;
        if (worker_count <= 1) {
            compute_rows(0, rows);
        } else {
            std::vector<std::jthread> workers;
            workers.reserve(worker_count);
            for (size_t worker = 0; worker < worker_count; ++worker) {
                const size_t begin = rows * worker / worker_count;
                const size_t end = rows * (worker + 1) / worker_count;
                workers.emplace_back([&, begin, end]() { compute_rows(begin, end); });
            }
            workers.clear();
        }
        return Value(std::move(out));
    }));    (*m)["transpose"] = Value(NativeFn([require_tensor](const std::vector<Value>& args, const SourceLocation&) -> Value {
        const auto src = require_tensor(args, "transpose");
        auto out = std::make_shared<TensorVal>();
        out->rows = src->cols; out->cols = src->rows; out->data.resize(src->data.size());
        // Tile the transpose so source and destination stay in cache together.
        constexpr size_t tile = 32;
        const size_t rows = static_cast<size_t>(src->rows);
        const size_t cols = static_cast<size_t>(src->cols);
        for (size_t r0 = 0; r0 < rows; r0 += tile) {
            const size_t r_end = std::min(rows, r0 + tile);
            for (size_t c0 = 0; c0 < cols; c0 += tile) {
                const size_t c_end = std::min(cols, c0 + tile);
                for (size_t c = c0; c < c_end; ++c)
                    for (size_t r = r0; r < r_end; ++r)
                        out->data[c * rows + r] = src->data[r * cols + c];
            }
        }
        return Value(std::move(out));
    }));

    (*m)["to_list"] = Value(NativeFn([require_tensor](const std::vector<Value>& args, const SourceLocation&) -> Value {
        const auto src = require_tensor(args, "to_list");
        auto rows = std::make_shared<std::vector<Value>>();
        rows->reserve(static_cast<size_t>(src->rows));
        for (int64_t r = 0; r < src->rows; ++r) {
            auto row = std::make_shared<std::vector<Value>>();
            row->reserve(static_cast<size_t>(src->cols));
            for (int64_t c = 0; c < src->cols; ++c)
                row->emplace_back(src->data[static_cast<size_t>(r * src->cols + c)]);
            rows->emplace_back(std::move(row));
        }
        return Value(std::move(rows));
    }));

    (*m)["sigmoid"] = Value(NativeFn([require_tensor](const std::vector<Value>& args, const SourceLocation&) -> Value {
        auto out = std::make_shared<TensorVal>(*require_tensor(args, "sigmoid"));
        for (double& x : out->data) {
            if (x >= 0.0) x = 1.0 / (1.0 + std::exp(-x));
            else { const double e = std::exp(x); x = e / (1.0 + e); }
        }
        return Value(std::move(out));
    }));

    (*m)["softmax"] = Value(NativeFn([require_tensor](const std::vector<Value>& args, const SourceLocation&) -> Value {
        const auto src = require_tensor(args, "softmax");
        if (src->cols == 0) throw std::runtime_error("tensor.softmax() requires at least one column.");
        auto out = std::make_shared<TensorVal>(*src);
        for (int64_t r = 0; r < src->rows; ++r) {
            const size_t begin = static_cast<size_t>(r * src->cols);
            const size_t end = begin + static_cast<size_t>(src->cols);
            double max_value = -std::numeric_limits<double>::infinity();
            for (size_t i = begin; i < end; ++i) {
                if (!std::isfinite(src->data[i])) throw std::runtime_error("tensor.softmax() requires finite values.");
                max_value = std::max(max_value, src->data[i]);
            }
            double total = 0.0;
            for (size_t i = begin; i < end; ++i) { out->data[i] = std::exp(src->data[i] - max_value); total += out->data[i]; }
            for (size_t i = begin; i < end; ++i) out->data[i] /= total;
        }
        return Value(std::move(out));
    }));

    (*m)["argmax"] = Value(NativeFn([require_tensor](const std::vector<Value>& args, const SourceLocation&) -> Value {
        const auto src = require_tensor(args, "argmax");
        if (src->cols == 0) throw std::runtime_error("tensor.argmax() requires at least one column.");
        auto indices = std::make_shared<std::vector<Value>>();
        indices->reserve(static_cast<size_t>(src->rows));
        for (int64_t r = 0; r < src->rows; ++r) {
            const size_t begin = static_cast<size_t>(r * src->cols);
            size_t best = begin;
            for (int64_t c = 0; c < src->cols; ++c) {
                const size_t i = begin + static_cast<size_t>(c);
                if (!std::isfinite(src->data[i])) throw std::runtime_error("tensor.argmax() requires finite values.");
                if (src->data[i] > src->data[best]) best = i;
            }
            indices->emplace_back(static_cast<int64_t>(best - begin));
        }
        return Value(std::move(indices));
    }));

    (*m)["cross_entropy"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<TensorPtr>(args[0].data) ||
            !std::holds_alternative<TensorPtr>(args[1].data))
            throw std::runtime_error("tensor.cross_entropy(logits, targets) expects two Tensors.");
        const auto& logits = *std::get<TensorPtr>(args[0].data);
        const auto& targets = *std::get<TensorPtr>(args[1].data);
        if (logits.rows != targets.rows || logits.cols != targets.cols)
            throw std::runtime_error("tensor.cross_entropy() logits and targets must have the same shape.");
        if (logits.rows == 0 || logits.cols == 0)
            throw std::runtime_error("tensor.cross_entropy() requires a non-empty batch and class dimension.");
        double batch_loss = 0.0;
        for (int64_t r = 0; r < logits.rows; ++r) {
            const size_t begin = static_cast<size_t>(r * logits.cols);
            const size_t end = begin + static_cast<size_t>(logits.cols);
            double maximum = -std::numeric_limits<double>::infinity();
            double target_total = 0.0;
            for (size_t i = begin; i < end; ++i) {
                const double score = logits.data[i], target = targets.data[i];
                if (!std::isfinite(score) || !std::isfinite(target) || target < 0.0)
                    throw std::runtime_error("tensor.cross_entropy() expects finite logits and finite non-negative targets.");
                maximum = std::max(maximum, score);
                target_total += target;
            }
            if (!std::isfinite(target_total) || target_total <= 0.0)
                throw std::runtime_error("tensor.cross_entropy() each target row must have positive finite weight.");
            double exp_total = 0.0;
            for (size_t i = begin; i < end; ++i) exp_total += std::exp(logits.data[i] - maximum);
            const double log_norm = maximum + std::log(exp_total);
            double row_loss = 0.0;
            for (size_t i = begin; i < end; ++i)
                row_loss += (targets.data[i] / target_total) * (log_norm - logits.data[i]);
            batch_loss += row_loss;
        }
        return Value(batch_loss / static_cast<double>(logits.rows));
    }));
    (*m)["mse_loss"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<TensorPtr>(args[0].data) ||
            !std::holds_alternative<TensorPtr>(args[1].data))
            throw std::runtime_error("tensor.mse_loss(predictions, targets) expects two Tensors.");
        const auto& predictions = *std::get<TensorPtr>(args[0].data);
        const auto& targets = *std::get<TensorPtr>(args[1].data);
        if (predictions.rows != targets.rows || predictions.cols != targets.cols)
            throw std::runtime_error("tensor.mse_loss() predictions and targets must have the same shape.");
        if (predictions.data.empty() || predictions.data.size() != targets.data.size())
            throw std::runtime_error("tensor.mse_loss() requires non-empty, consistent Tensor storage.");
        double squared_error_sum = 0.0;
        for (size_t i = 0; i < predictions.data.size(); ++i) {
            const double predicted = predictions.data[i], target = targets.data[i];
            if (!std::isfinite(predicted) || !std::isfinite(target))
                throw std::runtime_error("tensor.mse_loss() requires finite predictions and targets.");
            const double difference = predicted - target;
            squared_error_sum += difference * difference;
            if (!std::isfinite(squared_error_sum))
                throw std::runtime_error("tensor.mse_loss() result overflowed.");
        }
        return Value(squared_error_sum / static_cast<double>(predictions.data.size()));
    }));
    (*m)["mae_loss"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<TensorPtr>(args[0].data) ||
            !std::holds_alternative<TensorPtr>(args[1].data))
            throw std::runtime_error("tensor.mae_loss(predictions, targets) expects two Tensors.");
        const auto& predictions = *std::get<TensorPtr>(args[0].data);
        const auto& targets = *std::get<TensorPtr>(args[1].data);
        if (predictions.rows != targets.rows || predictions.cols != targets.cols)
            throw std::runtime_error("tensor.mae_loss() predictions and targets must have the same shape.");
        if (predictions.data.empty() || predictions.data.size() != targets.data.size())
            throw std::runtime_error("tensor.mae_loss() requires non-empty, consistent Tensor storage.");
        double absolute_error_sum = 0.0;
        for (size_t i = 0; i < predictions.data.size(); ++i) {
            const double predicted = predictions.data[i], target = targets.data[i];
            if (!std::isfinite(predicted) || !std::isfinite(target))
                throw std::runtime_error("tensor.mae_loss() requires finite predictions and targets.");
            absolute_error_sum += std::abs(predicted - target);
            if (!std::isfinite(absolute_error_sum))
                throw std::runtime_error("tensor.mae_loss() result overflowed.");
        }
        return Value(absolute_error_sum / static_cast<double>(predictions.data.size()));
    }));
    (*m)["mean"] = Value(NativeFn([require_tensor](const std::vector<Value>& args, const SourceLocation&) -> Value {
        const auto src = require_tensor(args, "mean");
        if (src->data.empty()) throw std::runtime_error("tensor.mean() cannot reduce an empty Tensor.");
        double total = 0.0;
        for (double x : src->data) total += x;
        return Value(total / static_cast<double>(src->data.size()));
    }));
    (*m)["relu"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<TensorPtr>(args[0].data)) {
            throw std::runtime_error("tensor.relu() expects one Tensor.");
        }
        const auto& src = *std::get<TensorPtr>(args[0].data);
        auto out = std::make_shared<TensorVal>(src);
        for (double& x : out->data) x = std::max(0.0, x);
        return Value(std::move(out));
    }));

    (*m)["sum"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<TensorPtr>(args[0].data)) {
            throw std::runtime_error("tensor.sum() expects one Tensor.");
        }
        const auto& src = *std::get<TensorPtr>(args[0].data);
        double total = 0.0;
        for (double x : src.data) total += x;
        return Value(total);
    }));

    (*m)["shape"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<TensorPtr>(args[0].data)) {
            throw std::runtime_error("tensor.shape() expects one Tensor.");
        }
        const auto& src = *std::get<TensorPtr>(args[0].data);
        auto lst = std::make_shared<std::vector<Value>>();
        lst->push_back(Value(src.rows));
        lst->push_back(Value(src.cols));
        return Value(std::move(lst));
    }));

    return m;
}
MapPtr create_fs_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();

    (*m)["read"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.empty() || !args[0].is_string()) throw std::runtime_error("fs.read(path) expects a string.");
        std::ifstream in(std::get<std::string>(args[0].data), std::ios::binary);
        if (!in) throw std::runtime_error("Cannot open file: " + std::get<std::string>(args[0].data));
        std::ostringstream ss;
        ss << in.rdbuf();
        return Value(ss.str());
    }));

    (*m)["write"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() < 2 || !args[0].is_string() || !args[1].is_string()) {
            throw std::runtime_error("fs.write(path, content) expects two strings.");
        }
        std::ofstream out(std::get<std::string>(args[0].data), std::ios::binary);
        if (!out) return Value(false);
        out << std::get<std::string>(args[1].data);
        return Value(true);
    }));

    (*m)["exists"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.empty() || !args[0].is_string()) return Value(false);
        std::ifstream in(std::get<std::string>(args[0].data));
        return Value(static_cast<bool>(in));
    }));

    return m;
}

using RGB = std::array<uint8_t, 3>;

int64_t color_channel(const Value& value) {
    if (!value.is_int()) throw std::runtime_error("Color channels must be integers in the range 0..255.");
    int64_t channel = std::get<int64_t>(value.data);
    if (channel < 0 || channel > 255) throw std::runtime_error("Color channels must be integers in the range 0..255.");
    return channel;
}

RGB read_color(const Value& value) {
    if (!std::holds_alternative<ListPtr>(value.data)) {
        throw std::runtime_error("Expected a color created by color.rgb() or color.hex().");
    }
    const auto& channels = *std::get<ListPtr>(value.data);
    if (channels.size() != 3) throw std::runtime_error("A color must contain exactly three RGB channels.");
    return {static_cast<uint8_t>(color_channel(channels[0])),
            static_cast<uint8_t>(color_channel(channels[1])),
            static_cast<uint8_t>(color_channel(channels[2]))};
}

Value make_color(RGB color) {
    auto channels = std::make_shared<std::vector<Value>>();
    channels->emplace_back(static_cast<int64_t>(color[0]));
    channels->emplace_back(static_cast<int64_t>(color[1]));
    channels->emplace_back(static_cast<int64_t>(color[2]));
    return Value(std::move(channels));
}

double numeric_value(const Value& value, const char* name) {
    if (value.is_int()) return static_cast<double>(std::get<int64_t>(value.data));
    if (value.is_float()) return std::get<double>(value.data);
    throw std::runtime_error(std::string(name) + " must be numeric.");
}

ImagePtr require_image(const Value& value) {
    if (!std::holds_alternative<ImagePtr>(value.data)) throw std::runtime_error("Expected an image created by image.create().");
    auto image = std::get<ImagePtr>(value.data);
    if (!image) throw std::runtime_error("Cannot use an empty image handle.");
    constexpr uint64_t max_pixels = 16ULL * 1024ULL * 1024ULL;
    if (image->width <= 0 || image->height <= 0 ||
        static_cast<uint64_t>(image->width) > max_pixels / static_cast<uint64_t>(image->height) ||
        static_cast<uint64_t>(image->width) * static_cast<uint64_t>(image->height) != image->pixels.size())
        throw std::runtime_error("Image storage is inconsistent with its dimensions.");
    return image;
}

size_t image_offset(const ImageVal& image, const Value& x_value, const Value& y_value) {
    if (!x_value.is_int() || !y_value.is_int()) throw std::runtime_error("Pixel coordinates must be integers.");
    int64_t x = std::get<int64_t>(x_value.data);
    int64_t y = std::get<int64_t>(y_value.data);
    if (x < 0 || y < 0 || x >= image.width || y >= image.height) throw std::runtime_error("Pixel coordinates are outside the image.");
    return static_cast<size_t>(y) * static_cast<size_t>(image.width) + static_cast<size_t>(x);
}

int64_t draw_coordinate(const Value& value, const char* name) {
    if (!value.is_int()) throw std::runtime_error(std::string(name) + " must be an integer.");
    int64_t result = std::get<int64_t>(value.data);
    if (result < -10000000 || result > 10000000) throw std::runtime_error(std::string(name) + " is outside the supported drawing range.");
    return result;
}

MapPtr create_color_module() {
    auto module = std::make_shared<std::unordered_map<std::string, Value>>();
    (*module)["rgb"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3) throw std::runtime_error("color.rgb(r, g, b) expects exactly three channels.");
        return make_color({static_cast<uint8_t>(color_channel(args[0])),
                           static_cast<uint8_t>(color_channel(args[1])),
                           static_cast<uint8_t>(color_channel(args[2]))});
    }));
    (*module)["hex"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !args[0].is_string()) throw std::runtime_error("color.hex() expects one string such as '#336699'.");
        std::string value = std::get<std::string>(args[0].data);
        if (!value.empty() && value[0] == '#') value.erase(0, 1);
        if (value.size() != 6) throw std::runtime_error("color.hex() expects exactly six hexadecimal digits.");
        RGB color{};
        try {
            for (size_t i = 0; i < 3; ++i) {
                if (!std::isxdigit(static_cast<unsigned char>(value[i * 2])) ||
                    !std::isxdigit(static_cast<unsigned char>(value[i * 2 + 1]))) {
                    throw std::runtime_error("bad hex channel");
                }
                size_t consumed = 0;
                unsigned long channel = std::stoul(value.substr(i * 2, 2), &consumed, 16);
                if (consumed != 2 || channel > 255) throw std::runtime_error("bad hex channel");
                color[i] = static_cast<uint8_t>(channel);
            }
        } catch (...) {
            throw std::runtime_error("color.hex() received invalid hexadecimal digits.");
        }
        return make_color(color);
    }));
    (*module)["to_hex"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("color.to_hex() expects one RGB color.");
        RGB color = read_color(args[0]);
        std::ostringstream out;
        out << '#' << std::uppercase << std::hex << std::setfill('0');
        for (uint8_t channel : color) out << std::setw(2) << static_cast<int>(channel);
        return Value(out.str());
    }));
    (*module)["blend"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3) throw std::runtime_error("color.blend(a, b, amount) expects two colors and an amount from 0 to 1.");
        RGB a = read_color(args[0]);
        RGB b = read_color(args[1]);
        double amount = numeric_value(args[2], "Blend amount");
        if (amount < 0.0 || amount > 1.0) throw std::runtime_error("Blend amount must be in the range 0..1.");
        RGB mixed{};
        for (size_t i = 0; i < 3; ++i) mixed[i] = static_cast<uint8_t>(std::lround(a[i] * (1.0 - amount) + b[i] * amount));
        return make_color(mixed);
    }));
    return module;
}

MapPtr create_image_module() {
    auto module = std::make_shared<std::unordered_map<std::string, Value>>();
    (*module)["create"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if ((args.size() != 2 && args.size() != 3) || !args[0].is_int() || !args[1].is_int()) {
            throw std::runtime_error("image.create(width, height[, background]) expects integer dimensions and an optional RGB color.");
        }
        int64_t width = std::get<int64_t>(args[0].data);
        int64_t height = std::get<int64_t>(args[1].data);
        constexpr uint64_t max_pixels = 16ULL * 1024ULL * 1024ULL;
        if (width <= 0 || height <= 0 || static_cast<uint64_t>(width) > max_pixels / static_cast<uint64_t>(height)) {
            throw std::runtime_error("Image dimensions must be positive and contain no more than 16,777,216 pixels.");
        }
        RGB background{0, 0, 0};
        if (args.size() == 3) background = read_color(args[2]);
        auto image = std::make_shared<ImageVal>();
        image->width = width;
        image->height = height;
        image->pixels.assign(static_cast<size_t>(width) * static_cast<size_t>(height), background);
        return Value(std::move(image));
    }));
    (*module)["set_pixel"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 4) throw std::runtime_error("image.set_pixel(image, x, y, color) expects four arguments.");
        auto image = require_image(args[0]);
        size_t offset = image_offset(*image, args[1], args[2]);
        image->pixels[offset] = read_color(args[3]);
        return Value(true);
    }));
    (*module)["get_pixel"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3) throw std::runtime_error("image.get_pixel(image, x, y) expects three arguments.");
        auto image = require_image(args[0]);
        return make_color(image->pixels[image_offset(*image, args[1], args[2])]);
    }));
    (*module)["fill"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2) throw std::runtime_error("image.fill(image, color) expects two arguments.");
        auto image = require_image(args[0]);
        std::fill(image->pixels.begin(), image->pixels.end(), read_color(args[1]));
        return Value(true);
    }));
    (*module)["fill_rect"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 6) throw std::runtime_error("image.fill_rect(image, x, y, width, height, color) expects six arguments.");
        auto image = require_image(args[0]);
        int64_t x = draw_coordinate(args[1], "x");
        int64_t y = draw_coordinate(args[2], "y");
        int64_t width = draw_coordinate(args[3], "width");
        int64_t height = draw_coordinate(args[4], "height");
        if (width <= 0 || height <= 0) throw std::runtime_error("Rectangle width and height must be positive.");
        RGB color = read_color(args[5]);
        int64_t x0 = std::max<int64_t>(0, x);
        int64_t y0 = std::max<int64_t>(0, y);
        int64_t x1 = std::min<int64_t>(image->width, x + width);
        int64_t y1 = std::min<int64_t>(image->height, y + height);
        for (int64_t py = y0; py < y1; ++py) {
            for (int64_t px = x0; px < x1; ++px) {
                image->pixels[static_cast<size_t>(py) * static_cast<size_t>(image->width) + static_cast<size_t>(px)] = color;
            }
        }
        return Value(true);
    }));
    (*module)["fill_triangle"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 8) throw std::runtime_error("image.fill_triangle(image, x1, y1, x2, y2, x3, y3, color) expects eight arguments.");
        auto image = require_image(args[0]);
        int64_t x1 = draw_coordinate(args[1], "x1"), y1 = draw_coordinate(args[2], "y1");
        int64_t x2 = draw_coordinate(args[3], "x2"), y2 = draw_coordinate(args[4], "y2");
        int64_t x3 = draw_coordinate(args[5], "x3"), y3 = draw_coordinate(args[6], "y3");
        RGB color = read_color(args[7]);
        double area = static_cast<double>(x2 - x1) * static_cast<double>(y3 - y1) -
                      static_cast<double>(y2 - y1) * static_cast<double>(x3 - x1);
        if (area == 0.0) throw std::runtime_error("Triangle points must not be collinear.");
        int64_t min_x = std::max<int64_t>(0, std::min({x1, x2, x3}));
        int64_t max_x = std::min<int64_t>(image->width - 1, std::max({x1, x2, x3}));
        int64_t min_y = std::max<int64_t>(0, std::min({y1, y2, y3}));
        int64_t max_y = std::min<int64_t>(image->height - 1, std::max({y1, y2, y3}));
        for (int64_t py = min_y; py <= max_y; ++py) {
            for (int64_t px = min_x; px <= max_x; ++px) {
                double px1 = static_cast<double>(px) - x1, py1 = static_cast<double>(py) - y1;
                double px2 = static_cast<double>(px) - x2, py2 = static_cast<double>(py) - y2;
                double d1 = (x2 - x1) * py1 - (y2 - y1) * px1;
                double d2 = (x3 - x2) * py2 - (y3 - y2) * px2;
                double d3 = (x1 - x3) * (static_cast<double>(py) - y3) - (y1 - y3) * (static_cast<double>(px) - x3);
                bool negative = d1 < 0.0 || d2 < 0.0 || d3 < 0.0;
                bool positive = d1 > 0.0 || d2 > 0.0 || d3 > 0.0;
                if (!(negative && positive)) {
                    image->pixels[static_cast<size_t>(py) * static_cast<size_t>(image->width) + static_cast<size_t>(px)] = color;
                }
            }
        }
        return Value(true);
    }));
    (*module)["fill_polygon"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3 || !std::holds_alternative<ListPtr>(args[1].data)) {
            throw std::runtime_error("image.fill_polygon(image, points, color) expects a list of [x, y] integer points and an RGB color.");
        }
        auto image = require_image(args[0]);
        const auto input_list = std::get<ListPtr>(args[1].data);
        if (!input_list) throw std::runtime_error("Polygon point list is empty or invalid.");
        const auto& input = *input_list;
        if (input.size() < 3 || input.size() > 1024) {
            throw std::runtime_error("A polygon must have from 3 to 1024 points.");
        }
        std::vector<std::pair<int64_t, int64_t>> points;
        points.reserve(input.size());
        int64_t min_y = 10000000, max_y = -10000000;
        for (const auto& point_value : input) {
            if (!std::holds_alternative<ListPtr>(point_value.data)) {
                throw std::runtime_error("Each polygon point must be a two-item [x, y] list.");
            }
            const auto& point = *std::get<ListPtr>(point_value.data);
            if (point.size() != 2) throw std::runtime_error("Each polygon point must be a two-item [x, y] list.");
            int64_t x = draw_coordinate(point[0], "point x");
            int64_t y = draw_coordinate(point[1], "point y");
            points.emplace_back(x, y);
            min_y = std::min(min_y, y);
            max_y = std::max(max_y, y);
        }
        int64_t first_y = std::max<int64_t>(0, min_y);
        int64_t last_y = std::min<int64_t>(image->height - 1, max_y);
        uint64_t scan_rows = last_y >= first_y ? static_cast<uint64_t>(last_y - first_y + 1) : 0;
        if (scan_rows * static_cast<uint64_t>(points.size()) > 20000000ULL) {
            throw std::runtime_error("Polygon is too complex for this image size.");
        }
        RGB color = read_color(args[2]);
        std::vector<double> intersections;
        intersections.reserve(points.size());
        for (int64_t py = first_y; py <= last_y; ++py) {
            double scan_y = static_cast<double>(py) + 0.5;
            intersections.clear();
            for (size_t i = 0; i < points.size(); ++i) {
                const auto& a = points[i];
                const auto& b = points[(i + 1) % points.size()];
                if ((static_cast<double>(a.second) <= scan_y && scan_y < static_cast<double>(b.second)) ||
                    (static_cast<double>(b.second) <= scan_y && scan_y < static_cast<double>(a.second))) {
                    double cross_x = static_cast<double>(a.first) +
                        (scan_y - static_cast<double>(a.second)) *
                        static_cast<double>(b.first - a.first) / static_cast<double>(b.second - a.second);
                    intersections.push_back(cross_x);
                }
            }
            std::sort(intersections.begin(), intersections.end());
            for (size_t i = 0; i + 1 < intersections.size(); i += 2) {
                int64_t x0 = static_cast<int64_t>(std::ceil(intersections[i] - 0.5));
                int64_t x1 = static_cast<int64_t>(std::ceil(intersections[i + 1] - 0.5));
                x0 = std::max<int64_t>(0, x0);
                x1 = std::min<int64_t>(image->width, x1);
                for (int64_t px = x0; px < x1; ++px) {
                    image->pixels[static_cast<size_t>(py) * static_cast<size_t>(image->width) + static_cast<size_t>(px)] = color;
                }
            }
        }
        return Value(true);
    }));
    (*module)["fill_circle"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 5) throw std::runtime_error("image.fill_circle(image, center_x, center_y, radius, color) expects five arguments.");
        auto image = require_image(args[0]);
        int64_t cx = draw_coordinate(args[1], "center_x"), cy = draw_coordinate(args[2], "center_y");
        int64_t radius = draw_coordinate(args[3], "radius");
        if (radius <= 0) throw std::runtime_error("Circle radius must be positive.");
        RGB color = read_color(args[4]);
        int64_t min_x = std::max<int64_t>(0, cx - radius), max_x = std::min<int64_t>(image->width - 1, cx + radius);
        int64_t min_y = std::max<int64_t>(0, cy - radius), max_y = std::min<int64_t>(image->height - 1, cy + radius);
        double radius_squared = static_cast<double>(radius) * radius;
        for (int64_t py = min_y; py <= max_y; ++py) {
            for (int64_t px = min_x; px <= max_x; ++px) {
                double dx = static_cast<double>(px - cx), dy = static_cast<double>(py - cy);
                if (dx * dx + dy * dy <= radius_squared) {
                    image->pixels[static_cast<size_t>(py) * static_cast<size_t>(image->width) + static_cast<size_t>(px)] = color;
                }
            }
        }
        return Value(true);
    }));
    (*module)["draw_line"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 6) throw std::runtime_error("image.draw_line(image, x1, y1, x2, y2, color) expects six arguments.");
        auto image = require_image(args[0]);
        int64_t x0 = draw_coordinate(args[1], "x1"), y0 = draw_coordinate(args[2], "y1");
        int64_t x1 = draw_coordinate(args[3], "x2"), y1 = draw_coordinate(args[4], "y2");
        RGB color = read_color(args[5]);
        if (x0 < 0 || y0 < 0 || x0 >= image->width || y0 >= image->height ||
            x1 < 0 || y1 < 0 || x1 >= image->width || y1 >= image->height) {
            throw std::runtime_error("Line endpoints must lie inside the image.");
        }
        int64_t dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
        int64_t dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
        int64_t error = dx + dy;
        while (true) {
            image->pixels[static_cast<size_t>(y0) * static_cast<size_t>(image->width) + static_cast<size_t>(x0)] = color;
            if (x0 == x1 && y0 == y1) break;
            int64_t twice_error = 2 * error;
            if (twice_error >= dy) { error += dy; x0 += sx; }
            if (twice_error <= dx) { error += dx; y0 += sy; }
        }
        return Value(true);
    }));
    (*module)["outline_rect"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 7) throw std::runtime_error("image.outline_rect(image, x, y, width, height, thickness, color) expects seven arguments.");
        auto image = require_image(args[0]);
        int64_t x = draw_coordinate(args[1], "x"), y = draw_coordinate(args[2], "y");
        int64_t width = draw_coordinate(args[3], "width"), height = draw_coordinate(args[4], "height");
        int64_t thickness = draw_coordinate(args[5], "thickness");
        if (width <= 0 || height <= 0 || thickness <= 0) throw std::runtime_error("Rectangle dimensions and outline thickness must be positive.");
        RGB color = read_color(args[6]);
        int64_t x0 = std::max<int64_t>(0, x), y0 = std::max<int64_t>(0, y);
        int64_t x1 = std::min<int64_t>(image->width, x + width), y1 = std::min<int64_t>(image->height, y + height);
        int64_t inner_x0 = x + std::min(thickness, width), inner_y0 = y + std::min(thickness, height);
        int64_t inner_x1 = x + width - std::min(thickness, width), inner_y1 = y + height - std::min(thickness, height);
        for (int64_t py = y0; py < y1; ++py) for (int64_t px = x0; px < x1; ++px) {
            if (px < inner_x0 || px >= inner_x1 || py < inner_y0 || py >= inner_y1) {
                image->pixels[static_cast<size_t>(py) * static_cast<size_t>(image->width) + static_cast<size_t>(px)] = color;
            }
        }
        return Value(true);
    }));
    (*module)["outline_circle"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 6) throw std::runtime_error("image.outline_circle(image, center_x, center_y, radius, thickness, color) expects six arguments.");
        auto image = require_image(args[0]);
        int64_t cx = draw_coordinate(args[1], "center_x"), cy = draw_coordinate(args[2], "center_y");
        int64_t radius = draw_coordinate(args[3], "radius"), thickness = draw_coordinate(args[4], "thickness");
        if (radius <= 0 || thickness <= 0 || thickness > radius) throw std::runtime_error("Circle radius must be positive and outline thickness must be from 1 to the radius.");
        RGB color = read_color(args[5]);
        int64_t min_x = std::max<int64_t>(0, cx - radius), max_x = std::min<int64_t>(image->width - 1, cx + radius);
        int64_t min_y = std::max<int64_t>(0, cy - radius), max_y = std::min<int64_t>(image->height - 1, cy + radius);
        double outer_squared = static_cast<double>(radius) * radius;
        double inner_radius = static_cast<double>(radius - thickness);
        double inner_squared = inner_radius * inner_radius;
        for (int64_t py = min_y; py <= max_y; ++py) for (int64_t px = min_x; px <= max_x; ++px) {
            double dx = static_cast<double>(px - cx), dy = static_cast<double>(py - cy);
            double distance_squared = dx * dx + dy * dy;
            if (distance_squared <= outer_squared && distance_squared >= inner_squared) {
                image->pixels[static_cast<size_t>(py) * static_cast<size_t>(image->width) + static_cast<size_t>(px)] = color;
            }
        }
        return Value(true);
    }));
    (*module)["blit"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 4) throw std::runtime_error("image.blit(destination, source, x, y) expects two images and integer destination coordinates.");
        auto destination = require_image(args[0]);
        auto source = require_image(args[1]);
        int64_t x = draw_coordinate(args[2], "x"), y = draw_coordinate(args[3], "y");
        int64_t sx0 = std::max<int64_t>(0, -x), sy0 = std::max<int64_t>(0, -y);
        int64_t sx1 = std::min<int64_t>(source->width, destination->width - x);
        int64_t sy1 = std::min<int64_t>(source->height, destination->height - y);
        if (sx1 <= sx0 || sy1 <= sy0) return Value(true);
        std::vector<RGB> overlap_copy;
        const std::vector<RGB>* source_pixels = &source->pixels;
        if (destination == source) {
            overlap_copy = source->pixels;
            source_pixels = &overlap_copy;
        }
        size_t count = static_cast<size_t>(sx1 - sx0);
        for (int64_t sy = sy0; sy < sy1; ++sy) {
            size_t src_offset = static_cast<size_t>(sy) * static_cast<size_t>(source->width) + static_cast<size_t>(sx0);
            size_t dst_offset = static_cast<size_t>(y + sy) * static_cast<size_t>(destination->width) + static_cast<size_t>(x + sx0);
            std::copy_n(source_pixels->begin() + static_cast<std::ptrdiff_t>(src_offset), count,
                        destination->pixels.begin() + static_cast<std::ptrdiff_t>(dst_offset));
        }
        return Value(true);
    }));
    (*module)["crop"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 5) throw std::runtime_error("image.crop(image, x, y, width, height) expects an image and integer rectangle.");
        auto source = require_image(args[0]);
        int64_t x = draw_coordinate(args[1], "x"), y = draw_coordinate(args[2], "y");
        int64_t width = draw_coordinate(args[3], "width"), height = draw_coordinate(args[4], "height");
        if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > source->width || y + height > source->height) {
            throw std::runtime_error("Crop rectangle must have positive dimensions and lie entirely inside the image.");
        }
        auto output = std::make_shared<ImageVal>();
        output->width = width;
        output->height = height;
        output->pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
        size_t count = static_cast<size_t>(width);
        for (int64_t row = 0; row < height; ++row) {
            size_t src_offset = static_cast<size_t>(y + row) * static_cast<size_t>(source->width) + static_cast<size_t>(x);
            size_t dst_offset = static_cast<size_t>(row) * count;
            std::copy_n(source->pixels.begin() + static_cast<std::ptrdiff_t>(src_offset), count,
                        output->pixels.begin() + static_cast<std::ptrdiff_t>(dst_offset));
        }
        return Value(std::move(output));
    }));
    (*module)["resize_nearest"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3 || !args[1].is_int() || !args[2].is_int()) {
            throw std::runtime_error("image.resize_nearest(image, width, height) expects positive integer dimensions.");
        }
        auto source = require_image(args[0]);
        int64_t width = std::get<int64_t>(args[1].data), height = std::get<int64_t>(args[2].data);
        constexpr uint64_t max_pixels = 16ULL * 1024ULL * 1024ULL;
        if (width <= 0 || height <= 0 || static_cast<uint64_t>(width) > max_pixels / static_cast<uint64_t>(height)) {
            throw std::runtime_error("Resized image dimensions must be positive and contain no more than 16,777,216 pixels.");
        }
        auto output = std::make_shared<ImageVal>();
        output->width = width;
        output->height = height;
        output->pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
        for (int64_t y = 0; y < height; ++y) {
            int64_t source_y = static_cast<int64_t>(static_cast<uint64_t>(y) * static_cast<uint64_t>(source->height) / static_cast<uint64_t>(height));
            for (int64_t x = 0; x < width; ++x) {
                int64_t source_x = static_cast<int64_t>(static_cast<uint64_t>(x) * static_cast<uint64_t>(source->width) / static_cast<uint64_t>(width));
                output->pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] =
                    source->pixels[static_cast<size_t>(source_y) * static_cast<size_t>(source->width) + static_cast<size_t>(source_x)];
            }
        }
        return Value(std::move(output));
    }));
    (*module)["invert"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("image.invert(image) expects one image.");
        auto output = std::make_shared<ImageVal>(*require_image(args[0]));
        for (auto& pixel : output->pixels) for (auto& channel : pixel) channel = static_cast<uint8_t>(255 - channel);
        return Value(std::move(output));
    }));
    (*module)["grayscale"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("image.grayscale(image) expects one image.");
        auto output = std::make_shared<ImageVal>(*require_image(args[0]));
        for (auto& pixel : output->pixels) {
            uint8_t gray = static_cast<uint8_t>(std::lround(0.299 * pixel[0] + 0.587 * pixel[1] + 0.114 * pixel[2]));
            pixel = {gray, gray, gray};
        }
        return Value(std::move(output));
    }));
    (*module)["save_ppm"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !args[1].is_string()) throw std::runtime_error("image.save_ppm(image, path) expects an image and a path string.");
        auto image = require_image(args[0]);
        const std::string& path = std::get<std::string>(args[1].data);
        std::ofstream out(path, std::ios::binary);
        if (!out) throw std::runtime_error("Could not open image output path: " + path);
        out << "P6\n" << image->width << " " << image->height << "\n255\n";
        for (const auto& pixel : image->pixels) out.write(reinterpret_cast<const char*>(pixel.data()), 3);
        if (!out) throw std::runtime_error("Failed while writing PPM image: " + path);
        return Value(true);
    }));
    return module;
}

MapPtr create_memory_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();
    (*m)["alloc"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1) throw std::runtime_error("memory.alloc(value) expects one value.");
        auto ptr = std::make_shared<PointerVal>();
        ptr->value = std::make_shared<Value>(args[0]);
        return Value(std::move(ptr));
    }));
    (*m)["read"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 1 || !std::holds_alternative<std::shared_ptr<PointerVal>>(args[0].data)) {
            throw std::runtime_error("memory.read(pointer) expects one valid pointer.");
        }
        auto ptr = std::get<std::shared_ptr<PointerVal>>(args[0].data);
        if (!ptr || !ptr->value) throw std::runtime_error("Cannot read an empty pointer.");
        return *ptr->value;
    }));
    (*m)["write"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 2 || !std::holds_alternative<std::shared_ptr<PointerVal>>(args[0].data)) {
            throw std::runtime_error("memory.write(pointer, value) expects a pointer and a value.");
        }
        auto ptr = std::get<std::shared_ptr<PointerVal>>(args[0].data);
        if (!ptr || !ptr->value) throw std::runtime_error("Cannot write through an empty pointer.");
        *ptr->value = args[1];
        return args[1];
    }));
    return m;
}
MapPtr create_web_module() {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();

    (*m)["serve_once"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() > 2 || (!args.empty() && !args[0].is_int()) ||
            (args.size() == 2 && !args[1].is_string()))
            throw std::runtime_error("web.serve_once(port=8080, body=...) expects an optional integer port and string body.");
        const int64_t port_value = args.empty() ? 8080 : std::get<int64_t>(args[0].data);
        if (port_value < 1 || port_value > 65535) throw std::runtime_error("web.serve_once() port must be from 1 to 65535.");
        const int port = static_cast<int>(port_value);
        std::string body = args.size() == 2 ? std::get<std::string>(args[1].data) : "Hello from PNH Web Engine!";
        if (body.size() > 1024U * 1024U) throw std::runtime_error("web.serve_once() response body is limited to 1 MiB.");
#ifdef _WIN32
        ensure_wsa();
        SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (srv == INVALID_SOCKET) throw std::runtime_error("Failed to create socket.");

        int opt = 1;
        setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(static_cast<uint16_t>(port));

        if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
            listen(srv, 4) == SOCKET_ERROR) {
            closesocket(srv);
            throw std::runtime_error("Failed to bind/listen on port " + std::to_string(port));
        }

        fd_set readable;
        FD_ZERO(&readable);
        FD_SET(srv, &readable);
        timeval accept_timeout{30, 0};
        const int ready = select(0, &readable, nullptr, nullptr, &accept_timeout);
        if (ready <= 0) {
            closesocket(srv);
            throw std::runtime_error(ready == 0 ? "web.serve_once() timed out waiting for a client." : "Failed while waiting for an HTTP client.");
        }
        SOCKET client = accept(srv, nullptr, nullptr);
        if (client != INVALID_SOCKET) {
            const DWORD timeout_ms = 10000;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
            char buf[1024]{};
            const int received = recv(client, buf, sizeof(buf) - 1, 0);
            if (received <= 0) {
                closesocket(client);
                closesocket(srv);
                throw std::runtime_error("HTTP client did not send a request before the 10 second timeout.");
            }
            std::string resp = "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n"
                               "Content-Length: " + std::to_string(body.size()) +
                               "\r\nConnection: close\r\n\r\n" + body;
            const bool sent = socket_send_all(client, resp.data(), resp.size());
            closesocket(client);
            if (!sent) { closesocket(srv); throw std::runtime_error("Failed to send the complete HTTP response."); }
        } else {
            closesocket(srv);
            throw std::runtime_error("Failed to accept an HTTP client.");
        }
        closesocket(srv);
        return Value(true);
#else
        throw std::runtime_error("web.serve_once() is currently available only on Windows.");
#endif
    }));

    (*m)["get"] = Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        if (args.size() != 3 || !args[0].is_string() || !args[1].is_int() || !args[2].is_string()) {
            throw std::runtime_error("web.get(host, port, path) expects (str, int, str).");
        }
        std::string host = std::get<std::string>(args[0].data);
        const int64_t port_value = std::get<int64_t>(args[1].data);
        if (port_value < 1 || port_value > 65535) throw std::runtime_error("web.get() port must be from 1 to 65535.");
        int port = static_cast<int>(port_value);
        std::string path = std::get<std::string>(args[2].data);
        if (path.empty() || path.front() != '/' || path.find_first_of("\r\n") != std::string::npos)
            throw std::runtime_error("web.get() path must start with '/' and contain no line breaks.");
#ifdef _WIN32
        ensure_wsa();
        SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (sock == INVALID_SOCKET) throw std::runtime_error("Socket creation failed.");

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<uint16_t>(port));
        if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
            closesocket(sock);
            throw std::runtime_error("Invalid IPv4 host: " + host);
        }
        u_long nonblocking = 1;
        if (ioctlsocket(sock, FIONBIO, &nonblocking) == SOCKET_ERROR) {
            closesocket(sock);
            throw std::runtime_error("Could not configure a bounded TCP connection attempt.");
        }
        const int connect_result = connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
        if (connect_result == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK && WSAGetLastError() != WSAEINPROGRESS) {
            closesocket(sock);
            throw std::runtime_error("Connection failed to " + host + ":" + std::to_string(port));
        }
        if (connect_result == SOCKET_ERROR) {
            fd_set writable;
            FD_ZERO(&writable);
            FD_SET(sock, &writable);
            timeval connect_timeout{10, 0};
            const int ready = select(0, nullptr, &writable, nullptr, &connect_timeout);
            int socket_error = 0;
            int socket_error_size = sizeof(socket_error);
            if (ready <= 0 || getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&socket_error), &socket_error_size) == SOCKET_ERROR || socket_error != 0) {
                closesocket(sock);
                throw std::runtime_error(ready == 0 ? "TCP connection timed out after 10 seconds." : "Connection failed to " + host + ":" + std::to_string(port));
            }
        }
        nonblocking = 0;
        if (ioctlsocket(sock, FIONBIO, &nonblocking) == SOCKET_ERROR) {
            closesocket(sock);
            throw std::runtime_error("Could not restore blocking socket mode after connecting.");
        }

        const DWORD timeout_ms = 15000;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));
        const auto response_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);

        std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
        if (!socket_send_all(sock, req.data(), req.size())) {
            closesocket(sock);
            throw std::runtime_error("Failed to send the complete HTTP request.");
        }

        std::string raw;
        char buf[2048];
        int n = 0;
        constexpr size_t max_response_size = 16U * 1024U * 1024U;
        while (true) {
            if (std::chrono::steady_clock::now() >= response_deadline) {
                closesocket(sock);
                throw std::runtime_error("HTTP response exceeded the 60 second total time limit.");
            }
            n = recv(sock, buf, sizeof(buf), 0);
            if (n <= 0) break;
            if (raw.size() + static_cast<size_t>(n) > max_response_size) {
                closesocket(sock);
                throw std::runtime_error("HTTP response exceeds the 16 MiB limit.");
            }
            raw.append(buf, n);
        }
        closesocket(sock);
        if (n == SOCKET_ERROR) throw std::runtime_error("Failed while receiving the HTTP response.");

        auto pos = raw.find("\r\n\r\n");
        if (pos != std::string::npos) return Value(raw.substr(pos + 4));
        return Value(raw);
#else
        throw std::runtime_error("web.get() is currently available only on Windows.");
#endif
    }));

    return m;
}

MapPtr create_extra_module(const std::string& name) {
    auto m = std::make_shared<std::unordered_map<std::string, Value>>();
    auto add = [&](const std::string& fn, NativeFn impl) { (*m)[fn] = Value(std::move(impl)); };
    auto arity = [](const std::vector<Value>& a, size_t n, const char* f) {
        if (a.size() != n) throw std::runtime_error(std::string(f) + "() received the wrong number of arguments.");
    };
    auto str = [](const Value& v, const char* f) -> const std::string& {
        if (!v.is_string()) throw std::runtime_error(std::string(f) + "() expects a string.");
        return std::get<std::string>(v.data);
    };
    if (name == "collections") {
        constexpr size_t item_limit = 1'000'000;
        const auto list_arg = [](const std::vector<Value>& a, size_t index, const char* fn) -> const std::vector<Value>& {
            if (index >= a.size() || !std::holds_alternative<ListPtr>(a[index].data))
                throw std::runtime_error(std::string("collections.") + fn + "() expects a list.");
            const auto& ptr = std::get<ListPtr>(a[index].data);
            if (!ptr) throw std::runtime_error(std::string("collections.") + fn + "() received an invalid list.");
            return *ptr;
        };
        const auto scalar_equal = [](const Value& left, const Value& right) {
            if (left.is_none() || right.is_none()) return left.is_none() && right.is_none();
            if (left.is_bool() && right.is_bool()) return std::get<bool>(left.data) == std::get<bool>(right.data);
            if (left.is_string() && right.is_string()) return std::get<std::string>(left.data) == std::get<std::string>(right.data);
            if ((left.is_int() || left.is_float()) && (right.is_int() || right.is_float()))
                return val_as_double(left) == val_as_double(right);
            return false;
        };
        add("clone", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.clone");
            return Value(std::make_shared<std::vector<Value>>(list_arg(a,0,"clone")));
        });
        add("reverse", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.reverse");
            auto out = list_arg(a,0,"reverse");
            std::reverse(out.begin(),out.end());
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
        add("concat", [arity,list_arg](const auto& a,const auto&) {
            arity(a,2,"collections.concat");
            const auto& left=list_arg(a,0,"concat"); const auto& right=list_arg(a,1,"concat");
            if (right.size()>1'000'000-left.size()) throw std::runtime_error("collections.concat() exceeds the 1,000,000 item limit.");
            auto out=left; out.insert(out.end(),right.begin(),right.end());
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
        add("first", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.first"); const auto& values=list_arg(a,0,"first");
            return values.empty()?Value():values.front();
        });
        add("last", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.last"); const auto& values=list_arg(a,0,"last");
            return values.empty()?Value():values.back();
        });
        add("take", [arity,list_arg](const auto& a,const auto&) {
            arity(a,2,"collections.take"); const auto& values=list_arg(a,0,"take");
            if(!a[1].is_int()||std::get<int64_t>(a[1].data)<0) throw std::runtime_error("collections.take() count must be a non-negative integer.");
            const size_t count=std::min(values.size(),static_cast<size_t>(std::get<int64_t>(a[1].data)));
            return Value(std::make_shared<std::vector<Value>>(values.begin(),values.begin()+static_cast<std::ptrdiff_t>(count)));
        });
        add("drop", [arity,list_arg](const auto& a,const auto&) {
            arity(a,2,"collections.drop"); const auto& values=list_arg(a,0,"drop");
            if(!a[1].is_int()||std::get<int64_t>(a[1].data)<0) throw std::runtime_error("collections.drop() count must be a non-negative integer.");
            const size_t count=std::min(values.size(),static_cast<size_t>(std::get<int64_t>(a[1].data)));
            return Value(std::make_shared<std::vector<Value>>(values.begin()+static_cast<std::ptrdiff_t>(count),values.end()));
        });
        add("contains", [arity,list_arg,scalar_equal](const auto& a,const auto&) {
            arity(a,2,"collections.contains"); const auto& values=list_arg(a,0,"contains");
            return Value(std::any_of(values.begin(),values.end(),[&](const Value& v){return scalar_equal(v,a[1]);}));
        });
        add("index_of", [arity,list_arg,scalar_equal](const auto& a,const auto&) {
            arity(a,2,"collections.index_of"); const auto& values=list_arg(a,0,"index_of");
            for(size_t i=0;i<values.size();++i) if(scalar_equal(values[i],a[1])) return Value(static_cast<int64_t>(i));
            return Value(int64_t{-1});
        });
        add("count", [arity,list_arg,scalar_equal](const auto& a,const auto&) {
            arity(a,2,"collections.count"); const auto& values=list_arg(a,0,"count");
            return Value(static_cast<int64_t>(std::count_if(values.begin(),values.end(),[&](const Value& v){return scalar_equal(v,a[1]);})));
        });
        add("unique", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.unique"); const auto& values=list_arg(a,0,"unique");
            std::vector<Value> out; out.reserve(values.size()); std::unordered_map<std::string,bool> seen;
            size_t complex_index=0;
            for(const auto& value:values) {
                std::string key;
                if(value.is_none()) key="none";
                else if(value.is_bool()) key=std::get<bool>(value.data)?"bool:1":"bool:0";
                else if(value.is_string()) key="str:"+std::to_string(std::get<std::string>(value.data).size())+":"+std::get<std::string>(value.data);
                else if(value.is_int()||value.is_float()) { std::ostringstream number; number<<"num:"<<std::setprecision(17)<<val_as_double(value); key=number.str(); }
                else key="complex:"+std::to_string(complex_index++);
                if(seen.emplace(std::move(key),true).second) out.push_back(value);
            }
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
        add("sum", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.sum"); const auto& values=list_arg(a,0,"sum"); double total=0.0;
            for(const auto& value:values) { const double n=val_as_double(value); if(!std::isfinite(n)) throw std::runtime_error("collections.sum() requires finite numbers."); total+=n; }
            if(!std::isfinite(total)) throw std::runtime_error("collections.sum() result is not finite.");
            return Value(total);
        });
        add("mean", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.mean"); const auto& values=list_arg(a,0,"mean");
            if(values.empty()) throw std::runtime_error("collections.mean() does not accept an empty list.");
            double total=0.0; for(const auto& value:values) { const double n=val_as_double(value); if(!std::isfinite(n)) throw std::runtime_error("collections.mean() requires finite numbers."); total+=n; }
            const double result=total/static_cast<double>(values.size());
            if(!std::isfinite(result)) throw std::runtime_error("collections.mean() result is not finite.");
            return Value(result);
        });
        add("min", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.min"); const auto& values=list_arg(a,0,"min");
            if(values.empty()) throw std::runtime_error("collections.min() does not accept an empty list.");
            double best=std::numeric_limits<double>::infinity(); for(const auto& value:values) { const double n=val_as_double(value); if(!std::isfinite(n)) throw std::runtime_error("collections.min() requires finite numbers."); best=std::min(best,n); }
            return Value(best);
        });
        add("max", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.max"); const auto& values=list_arg(a,0,"max");
            if(values.empty()) throw std::runtime_error("collections.max() does not accept an empty list.");
            double best=-std::numeric_limits<double>::infinity(); for(const auto& value:values) { const double n=val_as_double(value); if(!std::isfinite(n)) throw std::runtime_error("collections.max() requires finite numbers."); best=std::max(best,n); }
            return Value(best);
        });
        add("sort_numeric", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.sort_numeric"); const auto& values=list_arg(a,0,"sort_numeric");
            std::vector<double> sorted; sorted.reserve(values.size());
            for(const auto& value:values) { const double n=val_as_double(value); if(!std::isfinite(n)) throw std::runtime_error("collections.sort_numeric() requires finite numbers."); sorted.push_back(n); }
            std::stable_sort(sorted.begin(),sorted.end());
            std::vector<Value> out; out.reserve(sorted.size()); for(double n:sorted) out.emplace_back(n);
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
        add("chunk", [arity,list_arg](const auto& a,const auto&) {
            arity(a,2,"collections.chunk"); const auto& values=list_arg(a,0,"chunk");
            if(!a[1].is_int()||std::get<int64_t>(a[1].data)<1) throw std::runtime_error("collections.chunk() size must be a positive integer.");
            const size_t width=static_cast<size_t>(std::get<int64_t>(a[1].data)); std::vector<Value> chunks;
            for(size_t begin=0;begin<values.size();) { const size_t end=begin+std::min(width,values.size()-begin); chunks.emplace_back(std::make_shared<std::vector<Value>>(values.begin()+static_cast<std::ptrdiff_t>(begin),values.begin()+static_cast<std::ptrdiff_t>(end))); begin=end; }
            return Value(std::make_shared<std::vector<Value>>(std::move(chunks)));
        });
        add("flatten", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.flatten"); const auto& values=list_arg(a,0,"flatten"); std::vector<Value> out;
            for(const auto& value:values) {
                if(std::holds_alternative<ListPtr>(value.data)) {
                    const auto& nested=std::get<ListPtr>(value.data); if(!nested) throw std::runtime_error("collections.flatten() found an invalid nested list.");
                    if(nested->size()>item_limit-out.size()) throw std::runtime_error("collections.flatten() exceeds the 1,000,000 item limit.");
                    out.insert(out.end(),nested->begin(),nested->end());
                } else { if(out.size()>=item_limit) throw std::runtime_error("collections.flatten() exceeds the 1,000,000 item limit."); out.push_back(value); }
            }
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
        add("enumerate", [arity,list_arg](const auto& a,const auto&) {
            arity(a,1,"collections.enumerate"); const auto& values=list_arg(a,0,"enumerate"); std::vector<Value> out; out.reserve(values.size());
            for(size_t i=0;i<values.size();++i) out.emplace_back(std::make_shared<std::vector<Value>>(std::vector<Value>{Value(static_cast<int64_t>(i)),values[i]}));
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
        add("zip", [arity,list_arg](const auto& a,const auto&) {
            arity(a,2,"collections.zip"); const auto& left=list_arg(a,0,"zip"); const auto& right=list_arg(a,1,"zip");
            const size_t count=std::min(left.size(),right.size()); std::vector<Value> out; out.reserve(count);
            for(size_t i=0;i<count;++i) out.emplace_back(std::make_shared<std::vector<Value>>(std::vector<Value>{left[i],right[i]}));
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
    } else if (name == "text") {
        add("word_count", [arity,str](const auto& a,const auto&) { arity(a,1,"text.word_count"); std::istringstream in(str(a[0],"text.word_count")); size_t n=0; std::string w; while(in>>w) ++n; return Value(static_cast<int64_t>(n)); });
        add("split_lines", [arity,str](const auto& a,const auto&) { arity(a,1,"text.split_lines"); std::vector<Value> out; std::istringstream in(str(a[0],"text.split_lines")); std::string line; while(std::getline(in,line)) out.emplace_back(line); return Value(std::make_shared<std::vector<Value>>(std::move(out))); });
        add("is_valid_utf8", [arity,str](const auto& a,const auto&) { arity(a,1,"text.is_valid_utf8"); std::vector<size_t> boundaries; return Value(utf8_boundaries(str(a[0],"text.is_valid_utf8"),boundaries)); });
        add("char_count", [arity,str](const auto& a,const auto&) { arity(a,1,"text.char_count"); const auto& text=str(a[0],"text.char_count"); return Value(static_cast<int64_t>(require_utf8_boundaries(text,"text.char_count").size()-1)); });
        add("split_chars", [arity,str](const auto& a,const auto&) { arity(a,1,"text.split_chars"); const auto& text=str(a[0],"text.split_chars"); const auto bounds=require_utf8_boundaries(text,"text.split_chars"); std::vector<Value> out; out.reserve(bounds.size()-1); for(size_t i=0;i+1<bounds.size();++i) out.emplace_back(text.substr(bounds[i],bounds[i+1]-bounds[i])); return Value(std::make_shared<std::vector<Value>>(std::move(out))); });
        add("reverse", [arity,str](const auto& a,const auto&) { arity(a,1,"text.reverse"); const auto& text=str(a[0],"text.reverse"); const auto bounds=require_utf8_boundaries(text,"text.reverse"); std::string out; out.reserve(text.size()); for(size_t i=bounds.size()-1;i>0;--i) out.append(text,bounds[i-1],bounds[i]-bounds[i-1]); return Value(std::move(out)); });
        add("char_at", [arity,str](const auto& a,const auto&) { arity(a,2,"text.char_at"); const auto& text=str(a[0],"text.char_at"); if(!a[1].is_int()) throw std::runtime_error("text.char_at() expects an integer index."); const auto bounds=require_utf8_boundaries(text,"text.char_at"); const int64_t count=static_cast<int64_t>(bounds.size()-1); int64_t index=std::get<int64_t>(a[1].data); if(index<0) index+=count; if(index<0||index>=count) throw std::runtime_error("text.char_at() index is out of range."); const size_t i=static_cast<size_t>(index); return Value(text.substr(bounds[i],bounds[i+1]-bounds[i])); });
        add("slice", [arity,str](const auto& a,const auto&) { arity(a,3,"text.slice"); const auto& text=str(a[0],"text.slice"); if(!a[1].is_int()||!a[2].is_int()) throw std::runtime_error("text.slice() expects integer start and end indices."); const auto bounds=require_utf8_boundaries(text,"text.slice"); const int64_t count=static_cast<int64_t>(bounds.size()-1); auto normalize=[count](int64_t value) { if(value<0) value=std::max<int64_t>(0,count+value); return std::min<int64_t>(count,value); }; const int64_t begin=normalize(std::get<int64_t>(a[1].data)),end=normalize(std::get<int64_t>(a[2].data)); if(begin>=end) return Value(std::string()); const size_t byte_begin=bounds[static_cast<size_t>(begin)],byte_end=bounds[static_cast<size_t>(end)]; return Value(text.substr(byte_begin,byte_end-byte_begin)); });
        add("codepoint_at", [arity,str](const auto& a,const auto&) { arity(a,2,"text.codepoint_at"); const auto& text=str(a[0],"text.codepoint_at"); if(!a[1].is_int()) throw std::runtime_error("text.codepoint_at() expects an integer index."); const auto bounds=require_utf8_boundaries(text,"text.codepoint_at"); const int64_t count=static_cast<int64_t>(bounds.size()-1); int64_t index=std::get<int64_t>(a[1].data); if(index<0) index+=count; if(index<0||index>=count) throw std::runtime_error("text.codepoint_at() index is out of range."); const size_t begin=bounds[static_cast<size_t>(index)],end=bounds[static_cast<size_t>(index+1)]; uint32_t cp=static_cast<unsigned char>(text[begin]); if(end-begin==1) return Value(static_cast<int64_t>(cp)); cp &= (end-begin==2 ? 0x1F : end-begin==3 ? 0x0F : 0x07); for(size_t pos=begin+1;pos<end;++pos) cp=(cp<<6)|(static_cast<unsigned char>(text[pos])&0x3F); return Value(static_cast<int64_t>(cp)); });
        add("from_codepoint", [arity](const auto& a,const auto&) { arity(a,1,"text.from_codepoint"); if(!a[0].is_int()) throw std::runtime_error("text.from_codepoint() expects an integer code point."); const int64_t cp=std::get<int64_t>(a[0].data); if(cp<0||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF)) throw std::runtime_error("text.from_codepoint() expects a Unicode scalar value."); return Value(encode_utf8(static_cast<uint32_t>(cp))); });
    } else if (name == "path") {
        add("join", [arity,str](const auto& a,const auto&) { if(a.empty()) throw std::runtime_error("path.join() expects one or more strings."); std::filesystem::path p; for(const auto& v:a) p/=str(v,"path.join"); return Value(p.lexically_normal().string()); });
        add("name", [arity,str](const auto& a,const auto&) { arity(a,1,"path.name"); return Value(std::filesystem::path(str(a[0],"path.name")).filename().string()); });
        add("extension", [arity,str](const auto& a,const auto&) { arity(a,1,"path.extension"); return Value(std::filesystem::path(str(a[0],"path.extension")).extension().string()); });
    } else if (name == "time") {
        add("now_ms", [arity](const auto& a,const auto&) { arity(a,0,"time.now_ms"); return Value(static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count())); });
        add("sleep_ms", [arity](const auto& a,const auto&) { arity(a,1,"time.sleep_ms"); if(!a[0].is_int() || std::get<int64_t>(a[0].data)<0 || std::get<int64_t>(a[0].data)>60000) throw std::runtime_error("time.sleep_ms() expects integer 0..60000."); std::this_thread::sleep_for(std::chrono::milliseconds(std::get<int64_t>(a[0].data))); return Value(); });
    } else if (name == "env") {
        add("get", [arity,str](const auto& a,const auto&) { arity(a,1,"env.get"); const char* v=std::getenv(str(a[0],"env.get").c_str()); return v ? Value(std::string(v)) : Value(); });
        add("has", [arity,str](const auto& a,const auto&) { arity(a,1,"env.has"); return Value(std::getenv(str(a[0],"env.has").c_str())!=nullptr); });
    } else if (name == "validate") {
        add("type_of", [arity](const auto& a,const auto&) { arity(a,1,"validate.type_of"); return Value(a[0].type_name()); });
        add("is_number", [arity](const auto& a,const auto&) { arity(a,1,"validate.is_number"); return Value(a[0].is_int()||a[0].is_float()); });
        add("is_list", [arity](const auto& a,const auto&) { arity(a,1,"validate.is_list"); return Value(std::holds_alternative<ListPtr>(a[0].data)); });
    } else if (name == "set") {
        add("unique", [arity](const auto& a,const auto&) { arity(a,1,"set.unique"); if(!std::holds_alternative<ListPtr>(a[0].data)) throw std::runtime_error("set.unique() expects a list."); std::vector<Value> o; std::unordered_map<std::string,bool> seen; for(const auto& x:*std::get<ListPtr>(a[0].data)) { const std::string key=x.type_name()+":"+x.to_string(); if(seen.emplace(key,true).second)o.push_back(x); } return Value(std::make_shared<std::vector<Value>>(std::move(o))); });
    } else if (name == "queue" || name == "stack") {
        add("create", [](const auto& a,const auto&) { if(!a.empty()) throw std::runtime_error("create() takes no arguments."); return Value(std::make_shared<std::vector<Value>>()); });
        add(name=="queue"?"enqueue":"push", [arity](const auto& a,const auto&) { arity(a,2,"container.push"); if(!std::holds_alternative<ListPtr>(a[0].data)) throw std::runtime_error("container operation expects a list handle."); const auto& list=std::get<ListPtr>(a[0].data); if(!list) throw std::runtime_error("container operation received an invalid list handle."); if(list->size()>=1000000) throw std::runtime_error("Collection item limit exceeded (1,000,000 items)."); list->push_back(a[1]); return a[0]; });
        add(name=="queue"?"dequeue":"pop", [arity,name](const auto& a,const auto&) { arity(a,1,"container.pop"); if(!std::holds_alternative<ListPtr>(a[0].data)) throw std::runtime_error("container operation expects a list handle."); auto& v=*std::get<ListPtr>(a[0].data); if(v.empty()) return Value(); Value r=name=="queue"?v.front():v.back(); if(name=="queue")v.erase(v.begin());else v.pop_back(); return r; });
    } else if (name == "log") {
        add("info", [](const auto& a,const auto&) { for(size_t i=0;i<a.size();++i){if(i)std::cout<<" ";std::cout<<a[i].to_string();} std::cout<<"\n"; return Value(); });
        add("error", [](const auto& a,const auto&) { for(const auto& v:a)std::cerr<<v.to_string(); std::cerr<<"\n"; return Value(); });
    } else if (name == "hash") {
        add("fnv1a64", [arity,str](const auto& a,const auto&) { arity(a,1,"hash.fnv1a64"); uint64_t h=14695981039346656037ULL; for(unsigned char c:str(a[0],"hash.fnv1a64")){h^=c;h*=1099511628211ULL;} std::ostringstream o;o<<std::hex<<std::setw(16)<<std::setfill('0')<<h;return Value(o.str()); });
    } else if (name == "url") {
        add("encode", [arity,str](const auto& a,const auto&) { arity(a,1,"url.encode"); std::ostringstream o;o<<std::uppercase<<std::hex;for(unsigned char c:str(a[0],"url.encode")){if(std::isalnum(c)||c=='-'||c=='_'||c=='.'||c=='~')o<<c;else o<<'%'<<std::setw(2)<<std::setfill('0')<<int(c);}return Value(o.str()); });
    } else if (name == "regex") {
        add("is_match", [arity,str](const auto& a,const auto&) {
            arity(a,2,"regex.is_match");
            const auto& input = str(a[0], "regex.is_match");
            const auto& pattern = str(a[1], "regex.is_match");
            constexpr size_t max_input = 64U * 1024U;
            constexpr size_t max_pattern = 256U;
            if (input.size() > max_input || pattern.size() > max_pattern)
                throw std::runtime_error("regex.is_match() input is limited to 64 KiB and patterns to 256 bytes.");

            // std::regex uses a backtracking engine. Keep its accepted grammar
            // bounded: alternation can multiply paths, and multiple quantifiers
            // can cause combinatorial retries on a failing input.
            size_t quantifiers = 0;
            bool escaped = false, in_class = false;
            for (size_t i = 0; i < pattern.size(); ++i) {
                const char c = pattern[i];
                if (escaped) {
                    if (c >= '1' && c <= '9')
                        throw std::runtime_error("regex.is_match() does not support numeric backreferences.");
                    escaped = false;
                    continue;
                }
                if (c == '\\') { escaped = true; continue; }
                if (c == '[') { in_class = true; continue; }
                if (c == ']' && in_class) { in_class = false; continue; }
                if (in_class) continue;
                if (c == '|')
                    throw std::runtime_error("regex.is_match() does not support alternation, which can cause excessive backtracking.");
                if (c == '*' || c == '+' || c == '?') {
                    if (++quantifiers > 1)
                        throw std::runtime_error("regex.is_match() supports at most one quantifier to bound backtracking.");
                } else if (c == '{' && i + 1 < pattern.size() &&
                           (std::isdigit(static_cast<unsigned char>(pattern[i + 1])) || pattern[i + 1] == ',')) {
                    if (++quantifiers > 1)
                        throw std::runtime_error("regex.is_match() supports at most one quantifier to bound backtracking.");
                }
            }
            return Value(std::regex_search(input, std::regex(pattern)));
        });
    } else if (name == "csv") {
        add("parse_row", [arity,str](const auto& a,const auto&) {
            arity(a,1,"csv.parse_row");
            std::vector<Value> out;
            std::string cell;
            bool quoted = false, closed_quote = false;
            const auto& s = str(a[0],"csv.parse_row");
            for (size_t i=0; i<s.size(); ++i) {
                const char c=s[i];
                if (quoted) {
                    if (c=='"' && i+1<s.size() && s[i+1]=='"') { cell+='"'; ++i; }
                    else if (c=='"') { quoted=false; closed_quote=true; }
                    else cell+=c;
                } else if (c==',') {
                    out.emplace_back(cell); cell.clear(); closed_quote=false;
                } else if (c=='"') {
                    if (!cell.empty() || closed_quote) throw std::runtime_error("csv.parse_row() found a quote inside an unquoted field.");
                    quoted=true;
                } else {
                    if (closed_quote) throw std::runtime_error("csv.parse_row() found text after a closing quote.");
                    cell+=c;
                }
            }
            if (quoted) throw std::runtime_error("csv.parse_row() has an unterminated quoted field.");
            out.emplace_back(cell);
            return Value(std::make_shared<std::vector<Value>>(std::move(out)));
        });
    } else if (name == "buffer") {
        add("byte_length", [arity,str](const auto& a,const auto&) { arity(a,1,"buffer.byte_length"); return Value(static_cast<int64_t>(str(a[0],"buffer.byte_length").size())); });
    } else if (name == "data") {
        add("batches", [arity](const auto& a,const auto&) { arity(a,2,"data.batches"); if(!std::holds_alternative<ListPtr>(a[0].data)||!a[1].is_int()||std::get<int64_t>(a[1].data)<1)throw std::runtime_error("data.batches() expects (list, positive batch size)."); auto src=*std::get<ListPtr>(a[0].data);std::vector<Value> out;size_t n=static_cast<size_t>(std::get<int64_t>(a[1].data));for(size_t i=0;i<src.size();i+=n){auto end=std::min(src.size(),i+n);out.emplace_back(std::make_shared<std::vector<Value>>(src.begin()+i,src.begin()+end));}return Value(std::make_shared<std::vector<Value>>(std::move(out))); });
    } else if (name == "json") {
        add("stringify", [arity](const auto& a,const auto&) { arity(a,1,"json.stringify"); const Value& v=a[0]; if(v.is_none())return Value("null"); if(v.is_bool()||v.is_int())return Value(v.to_string()); if(v.is_float()){const double n=std::get<double>(v.data);if(!std::isfinite(n))throw std::runtime_error("json.stringify() cannot encode a non-finite number.");return Value(v.to_string());} if(!v.is_string())throw std::runtime_error("json.stringify() currently supports strings and primitive values only."); const auto& s=std::get<std::string>(v.data); std::string o="\"";for(unsigned char c:s){switch(c){case '"':o+="\\\"";break;case '\\':o+="\\\\";break;case '\n':o+="\\n";break;case '\r':o+="\\r";break;case '\t':o+="\\t";break;default:if(c<0x20){std::ostringstream esc;esc<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<int(c);o+=esc.str();}else o+=static_cast<char>(c);}}o+='"';return Value(o); });
    } else if (name == "base64") {
        add("encode", [arity,str](const auto& a,const auto&) { arity(a,1,"base64.encode"); static const char*t="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";const auto&s=str(a[0],"base64.encode");std::string o;for(size_t i=0;i<s.size();i+=3){unsigned x=(unsigned char)s[i]<<16; if(i+1<s.size())x|=(unsigned char)s[i+1]<<8;if(i+2<s.size())x|=(unsigned char)s[i+2];o+=t[(x>>18)&63];o+=t[(x>>12)&63];o+=i+1<s.size()?t[(x>>6)&63]:'=';o+=i+2<s.size()?t[x&63]:'=';}return Value(o); });
    } else if (name == "uuid") {
        add("v4", [](const auto& a,const auto&) { if(!a.empty())throw std::runtime_error("uuid.v4() takes no arguments.");static thread_local std::mt19937 g(std::random_device{}());uint8_t b[16];for(auto&x:b)x=static_cast<uint8_t>(g());b[6]=(b[6]&15)|64;b[8]=(b[8]&63)|128;char out[37];std::snprintf(out,sizeof(out),"%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);return Value(std::string(out)); });
    } else if (name == "compress") {
        add("rle_encode", [arity,str](const auto& a,const auto&) { arity(a,1,"compress.rle_encode");const auto&s=str(a[0],"compress.rle_encode");std::string o;for(size_t i=0;i<s.size();){size_t j=i+1;while(j<s.size()&&s[j]==s[i]&&j-i<255)++j;o+=std::to_string(j-i)+":"+s[i];i=j;}return Value(o); });
    }
    return m;
}

} // namespace

bool register_builtin_module(const std::string& module_path,
                             std::shared_ptr<Environment> env,
                             const SourceLocation&) {
    if (module_path == "memory") {
        env->define("memory", Value(create_memory_module()), false);
        return true;
    }
    if (module_path == "str") {
        env->define("str", Value(create_str_module()), false);
        return true;
    }
    if (module_path == "random") {
        env->define("random", Value(create_random_module()), false);
        return true;
    }
    if (module_path == "stats") {
        env->define("stats", Value(create_stats_module()), false);
        return true;
    }
    if (module_path == "math") {
        env->define("math", Value(create_math_module()), false);
        return true;
    }
    if (module_path == "machine") {
        env->define("machine", Value(create_machine_module()), false);
        return true;
    }
    if (module_path == "tensor") {
        env->define("tensor", Value(create_tensor_module()), false);
        return true;
    }
    if (module_path == "color") {
        env->define("color", Value(create_color_module()), false);
        return true;
    }
    if (module_path == "image") {
        env->define("image", Value(create_image_module()), false);
        return true;
    }
    if (module_path == "color") {
        env->define("color", Value(create_color_module()), false);
        return true;
    }
    if (module_path == "image") {
        env->define("image", Value(create_image_module()), false);
        return true;
    }
    if (module_path == "fs") {
        env->define("fs", Value(create_fs_module()), false);
        return true;
    }
    if (module_path == "web" || module_path == "net.http") {
        env->define("web", Value(create_web_module()), false);
        return true;
    }
    static const char* extras[] = {"json","csv","time","uuid","base64","url","hash","regex","path","env","log","validate","text","data","collections","set","queue","stack","buffer","compress"};
    for (const char* name : extras) if (module_path == name) { env->define(name, Value(create_extra_module(name)), false); return true; }
    return false;
}

} // namespace pnh

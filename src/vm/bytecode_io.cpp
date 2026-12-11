#include "bytecode_io.hpp"
#include <bit>
#include <fstream>
#include <limits>
#include <type_traits>

namespace pnh {

namespace {

constexpr char MAGIC[4] = {'P', 'N', 'H', 'C'};
constexpr uint32_t FORMAT_VERSION = 2;
constexpr uint32_t MIN_READABLE_VERSION = 1;
constexpr uint64_t MAX_BYTECODE_FILE_SIZE = 64ULL * 1024ULL * 1024ULL;
constexpr uint32_t MAX_STRING_SIZE = 16U * 1024U * 1024U;
constexpr uint32_t MAX_CODE_SIZE = 16U * 1024U * 1024U;
constexpr uint32_t MAX_CONSTANTS_PER_FUNCTION = 100000U;
constexpr unsigned int MAX_FUNCTION_NESTING = 128;

template<typename T>
void write_pod(std::ostream& out, const T& val) {
    if constexpr (std::is_integral_v<T>) {
        using U = std::make_unsigned_t<T>;
        U bits;
        if constexpr (std::is_signed_v<T>) bits = std::bit_cast<U>(val);
        else bits = val;
        for (size_t i = 0; i < sizeof(T); ++i) {
            out.put(static_cast<char>((bits >> (i * 8)) & U{0xFF}));
        }
    } else if constexpr (std::is_same_v<T, double>) {
        static_assert(sizeof(double) == sizeof(uint64_t) && std::numeric_limits<double>::is_iec559,
                      "PNH bytecode requires IEEE-754 64-bit doubles.");
        write_pod(out, std::bit_cast<uint64_t>(val));
    } else {
        static_assert(std::is_integral_v<T> || std::is_same_v<T, double>,
                      "Unsupported bytecode scalar type.");
    }
}

template<typename T>
bool read_pod(std::istream& in, T& val) {
    if constexpr (std::is_integral_v<T>) {
        using U = std::make_unsigned_t<T>;
        U bits = 0;
        for (size_t i = 0; i < sizeof(T); ++i) {
            const int byte = in.get();
            if (byte == std::char_traits<char>::eof()) return false;
            bits |= static_cast<U>(static_cast<unsigned char>(byte)) << (i * 8);
        }
        if constexpr (std::is_signed_v<T>) val = std::bit_cast<T>(bits);
        else val = bits;
        return true;
    } else if constexpr (std::is_same_v<T, double>) {
        uint64_t bits = 0;
        if (!read_pod(in, bits)) return false;
        static_assert(sizeof(double) == sizeof(uint64_t) && std::numeric_limits<double>::is_iec559,
                      "PNH bytecode requires IEEE-754 64-bit doubles.");
        val = std::bit_cast<double>(bits);
        return true;
    } else {
        static_assert(std::is_integral_v<T> || std::is_same_v<T, double>,
                      "Unsupported bytecode scalar type.");
        return false;
    }
}

void write_str(std::ostream& out, const std::string& s) {
    uint32_t len = static_cast<uint32_t>(s.size());
    write_pod(out, len);
    if (len > 0) out.write(s.data(), len);
}

bool read_str(std::istream& in, std::string& s) {
    uint32_t len = 0;
    if (!read_pod(in, len)) return false;
    if (len > MAX_STRING_SIZE) return false;
    s.resize(len);
    if (len > 0 && !in.read(s.data(), len)) return false;
    return true;
}

bool valid_proto_for_write(const FunctionProto& proto, unsigned int depth = 0) {
    if (depth >= MAX_FUNCTION_NESTING || !proto.chunk || proto.arity < 0 || proto.arity > 255 ||
        proto.name.size() > MAX_STRING_SIZE || proto.chunk->code.size() > MAX_CODE_SIZE ||
        proto.chunk->constants.size() > MAX_CONSTANTS_PER_FUNCTION) return false;
    for (const auto& constant : proto.chunk->constants) {
        if (const auto* text = std::get_if<std::string>(&constant)) {
            if (text->size() > MAX_STRING_SIZE) return false;
        } else if (const auto* function = std::get_if<FunctionProto>(&constant)) {
            if (!valid_proto_for_write(*function, depth + 1)) return false;
        }
    }
    return true;
}

void write_proto(std::ostream& out, const FunctionProto& proto) {
    write_str(out, proto.name);
    int32_t arity = proto.arity;
    write_pod(out, arity);

    uint32_t code_sz = static_cast<uint32_t>(proto.chunk->code.size());
    write_pod(out, code_sz);
    if (code_sz > 0) {
        out.write(reinterpret_cast<const char*>(proto.chunk->code.data()), code_sz);
    }

    uint32_t const_sz = static_cast<uint32_t>(proto.chunk->constants.size());
    write_pod(out, const_sz);
    for (const auto& c : proto.chunk->constants) {
        if (std::holds_alternative<std::monostate>(c)) {
            uint8_t tag = 0; write_pod(out, tag);
        } else if (std::holds_alternative<bool>(c)) {
            uint8_t tag = 1; write_pod(out, tag);
            uint8_t b = std::get<bool>(c) ? 1 : 0; write_pod(out, b);
        } else if (std::holds_alternative<int64_t>(c)) {
            uint8_t tag = 2; write_pod(out, tag);
            write_pod(out, std::get<int64_t>(c));
        } else if (std::holds_alternative<double>(c)) {
            uint8_t tag = 3; write_pod(out, tag);
            write_pod(out, std::get<double>(c));
        } else if (std::holds_alternative<std::string>(c)) {
            uint8_t tag = 4; write_pod(out, tag);
            write_str(out, std::get<std::string>(c));
        } else if (std::holds_alternative<FunctionProto>(c)) {
            uint8_t tag = 5; write_pod(out, tag);
            write_proto(out, std::get<FunctionProto>(c));
        }
    }
}

bool read_proto(std::istream& in, FunctionProto& proto, unsigned int depth = 0) {
    if (depth >= MAX_FUNCTION_NESTING) return false;
    if (!read_str(in, proto.name)) return false;
    int32_t arity = 0;
    if (!read_pod(in, arity)) return false;
    if (arity < 0 || arity > 255) return false;
    proto.arity = arity;
    proto.chunk = std::make_shared<Chunk>();

    uint32_t code_sz = 0;
    if (!read_pod(in, code_sz)) return false;
    if (code_sz > MAX_CODE_SIZE) return false;
    proto.chunk->code.resize(code_sz);
    proto.chunk->lines.assign(code_sz, 0);
    if (code_sz > 0 && !in.read(reinterpret_cast<char*>(proto.chunk->code.data()), code_sz)) return false;

    uint32_t const_sz = 0;
    if (!read_pod(in, const_sz)) return false;
    if (const_sz > MAX_CONSTANTS_PER_FUNCTION) return false;
    proto.chunk->constants.reserve(const_sz);
    for (uint32_t i = 0; i < const_sz; ++i) {
        uint8_t tag = 0;
        if (!read_pod(in, tag)) return false;
        switch (tag) {
            case 0: proto.chunk->constants.emplace_back(std::monostate{}); break;
            case 1: {
                uint8_t b = 0; if (!read_pod(in, b)) return false;
                proto.chunk->constants.emplace_back(b != 0);
                break;
            }
            case 2: {
                int64_t v = 0; if (!read_pod(in, v)) return false;
                proto.chunk->constants.emplace_back(v);
                break;
            }
            case 3: {
                double v = 0; if (!read_pod(in, v)) return false;
                proto.chunk->constants.emplace_back(v);
                break;
            }
            case 4: {
                std::string s; if (!read_str(in, s)) return false;
                proto.chunk->constants.emplace_back(std::move(s));
                break;
            }
            case 5: {
                FunctionProto fn; if (!read_proto(in, fn, depth + 1)) return false;
                proto.chunk->constants.emplace_back(std::move(fn));
                break;
            }
            default: return false;
        }
    }
    return true;
}

} // namespace

bool save_bytecode(const std::string& path, const FunctionProto& main_fn) {
    if (!valid_proto_for_write(main_fn)) return false;
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out.write(MAGIC, 4);
    write_pod(out, FORMAT_VERSION);
    write_proto(out, main_fn);
    return static_cast<bool>(out);
}

bool load_bytecode(const std::string& path, FunctionProto& out_main) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    const std::streamoff file_size = in.tellg();
    if (file_size < 8 || static_cast<uint64_t>(file_size) > MAX_BYTECODE_FILE_SIZE) return false;
    in.seekg(0, std::ios::beg);
    if (!in) return false;
    char magic[4]{};
    if (!in.read(magic, 4)) return false;
    if (magic[0] != MAGIC[0] || magic[1] != MAGIC[1] ||
        magic[2] != MAGIC[2] || magic[3] != MAGIC[3]) {
        return false;
    }
    uint32_t ver = 0;
    if (!read_pod(in, ver) || ver < MIN_READABLE_VERSION || ver > FORMAT_VERSION) return false;
    if (!read_proto(in, out_main)) return false;
    return in.peek() == std::char_traits<char>::eof();
}

} // namespace pnh

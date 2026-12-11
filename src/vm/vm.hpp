#pragma once

#include "bytecode.hpp"
#include "../common/diagnostic.hpp"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <stdexcept>
#include <unordered_map>
#include <variant>
#include <vector>

namespace pnh {

struct VMLimits {
    uint64_t instruction_budget = 10'000'000;
    size_t max_stack_values = 1'000'000;
    size_t max_call_depth = 1024;
    size_t max_collection_items = 1'000'000;
};

struct VMValue;
struct VMRangeVal {
    int64_t start = 0;
    int64_t end = 0;
};
using VMListPtr = std::shared_ptr<std::vector<VMValue>>;
using VMMapPtr = std::shared_ptr<std::unordered_map<std::string, VMValue>>;
using VMNativeFn = std::function<VMValue(const std::vector<VMValue>&)>;

struct VMValue {
    using Variant = std::variant<
        std::monostate,
        bool,
        int64_t,
        double,
        std::string,
        VMRangeVal,
        VMListPtr,
        VMMapPtr,
        FunctionProto,
        VMNativeFn
    >;

    Variant data;

    VMValue() : data(std::monostate{}) {}
    VMValue(std::monostate) : data(std::monostate{}) {}
    VMValue(bool b) : data(b) {}
    VMValue(int64_t i) : data(i) {}
    VMValue(double d) : data(d) {}
    VMValue(std::string s) : data(std::move(s)) {}
    VMValue(VMRangeVal r) : data(r) {}
    VMValue(VMListPtr l) : data(std::move(l)) {}
    VMValue(VMMapPtr m) : data(std::move(m)) {}
    VMValue(FunctionProto f) : data(std::move(f)) {}
    VMValue(VMNativeFn nf) : data(std::move(nf)) {}

    bool is_none() const { return std::holds_alternative<std::monostate>(data); }
    bool is_bool() const { return std::holds_alternative<bool>(data); }
    bool is_int() const { return std::holds_alternative<int64_t>(data); }
    bool is_float() const { return std::holds_alternative<double>(data); }
    bool is_string() const { return std::holds_alternative<std::string>(data); }
    bool is_truthy() const;
    std::string to_string() const;
};

class VirtualMachine {
public:
    explicit VirtualMachine(DiagnosticEngine& diag, VMLimits limits = {});
    bool run(const FunctionProto& main_fn);

private:
    struct CallFrame {
        FunctionProto fn;
        size_t ip = 0;
        size_t slot_base = 0;
        const std::vector<uint8_t>* instruction_boundaries = nullptr;
    };

    DiagnosticEngine& diag_;
    VMLimits limits_;
    std::vector<VMValue> stack_;
    std::vector<CallFrame> frames_;
    std::unordered_map<std::string, VMValue> globals_;

    void register_builtins();
    void push(VMValue v) {
        if (stack_.size() >= limits_.max_stack_values)
            throw std::runtime_error("Execution limit exceeded: operand stack value limit reached.");
        stack_.push_back(std::move(v));
    }
    VMValue pop() {
        if (stack_.empty()) throw std::runtime_error("Malformed bytecode: operand stack underflow.");
        VMValue v = std::move(stack_.back());
        stack_.pop_back();
        return v;
    }
    const VMValue& peek(size_t dist = 0) const {
        if (dist >= stack_.size()) throw std::runtime_error("Malformed bytecode: operand stack underflow.");
        return stack_[stack_.size() - 1 - dist];
    }
    int current_line(const CallFrame& frame) const {
        if (!frame.fn.chunk || frame.ip == 0 || frame.ip - 1 >= frame.fn.chunk->lines.size()) return 0;
        return frame.fn.chunk->lines[frame.ip - 1];
    }
    uint16_t read_u16(CallFrame& frame) {
        const auto& code = frame.fn.chunk->code;
        if (frame.ip > code.size() || code.size() - frame.ip < 2)
            throw std::runtime_error("Malformed bytecode: truncated 16-bit operand.");
        uint16_t lo = code[frame.ip++];
        uint16_t hi = code[frame.ip++];
        return static_cast<uint16_t>(lo | (hi << 8));
    }
};

} // namespace pnh

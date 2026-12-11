#include "vm.hpp"
#include "../common/checked_int.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <deque>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace pnh {

namespace {

using InstructionStarts = std::unordered_map<const Chunk*, std::vector<uint8_t>>;

bool verify_stack_effects(const FunctionProto& fn, const std::vector<uint8_t>& boundaries,
                          std::string& error) {
    const auto& code = fn.chunk->code;
    if (code.empty()) return true;

    // -1 means the instruction has not yet been reached by control-flow analysis.
    std::vector<int32_t> heights(code.size() + 1, -1);
    std::deque<size_t> pending;
    const int32_t initial_height = static_cast<int32_t>(fn.arity) + 1; // callee/frame slot + arguments
    heights[0] = initial_height;
    pending.push_back(0);

    auto merge = [&](size_t target, int32_t height) -> bool {
        if (target == code.size()) return true; // falling off the final instruction ends the frame
        if (target >= boundaries.size() || !boundaries[target]) {
            error = "control flow does not target an instruction boundary";
            return false;
        }
        if (heights[target] == -1) {
            heights[target] = height;
            pending.push_back(target);
            return true;
        }
        if (heights[target] != height) {
            error = "inconsistent operand stack height at control-flow merge";
            return false;
        }
        return true;
    };

    while (!pending.empty()) {
        const size_t offset = pending.front();
        pending.pop_front();
        size_t ip = offset;
        const OpCode op = static_cast<OpCode>(code[ip++]);
        uint16_t operand = 0;
        if (op == OpCode::Const || op == OpCode::GetLocal || op == OpCode::SetLocal ||
            op == OpCode::GetGlobal || op == OpCode::DefineGlobal || op == OpCode::SetGlobal ||
            op == OpCode::Jump || op == OpCode::JumpIfFalse || op == OpCode::JumpIfTrue ||
            op == OpCode::Loop || op == OpCode::BuildList || op == OpCode::BuildMap) {
            operand = static_cast<uint16_t>(code[ip]) |
                static_cast<uint16_t>(static_cast<uint16_t>(code[ip + 1]) << 8);
            ip += 2;
        } else if (op == OpCode::Call) {
            operand = code[ip++];
        }

        const int32_t height = heights[offset];
        int32_t required = 0;
        int32_t delta = 0;
        bool terminates = false;
        switch (op) {
            case OpCode::Const: case OpCode::None: case OpCode::True: case OpCode::False:
            case OpCode::GetGlobal:
                delta = 1; break;
            case OpCode::DefineGlobal: case OpCode::Pop:
                required = 1; delta = -1; break;
            case OpCode::GetLocal:
                if (operand >= height) {
                    error = "local slot is outside the current frame";
                    return false;
                }
                delta = 1;
                break;
            case OpCode::SetGlobal: case OpCode::SetLocal:
                required = 1;
                if (op == OpCode::SetLocal && operand >= height) {
                    error = "local slot is outside the current frame";
                    return false;
                }
                break;
            case OpCode::Add: case OpCode::Sub: case OpCode::Mul: case OpCode::Div:
            case OpCode::Mod: case OpCode::Eq: case OpCode::Neq: case OpCode::Lt:
            case OpCode::Le: case OpCode::Gt: case OpCode::Ge:
                required = 2; delta = -1; break;
            case OpCode::Neg: case OpCode::Not: case OpCode::ToStr:
                required = 1; break;
            case OpCode::JumpIfFalse: case OpCode::JumpIfTrue:
                required = 1; break;
            case OpCode::Call:
                required = static_cast<int32_t>(operand) + 1;
                delta = -static_cast<int32_t>(operand); break;
            case OpCode::Return:
                required = 1; terminates = true; break;
            case OpCode::BuildList:
                required = operand; delta = 1 - static_cast<int32_t>(operand); break;
            case OpCode::BuildMap:
                required = static_cast<int32_t>(operand) * 2;
                delta = 1 - static_cast<int32_t>(operand) * 2; break;
            case OpCode::IndexGet:
                required = 2; delta = -1; break;
            case OpCode::IndexSet:
                required = 3; delta = -2; break;
            case OpCode::Jump: case OpCode::Loop:
                break;
            case OpCode::BuildRange:
                error = "unsupported opcode in this VM";
                return false;
        }
        if (height < required) {
            error = "operand stack underflow in bytecode";
            return false;
        }
        const int64_t next_height_wide = static_cast<int64_t>(height) + delta;
        if (next_height_wide < 0 || next_height_wide > INT32_MAX) {
            error = "operand stack height is out of range";
            return false;
        }
        const int32_t next_height = static_cast<int32_t>(next_height_wide);
        if (terminates) continue;

        if (op == OpCode::Jump || op == OpCode::Loop ||
            op == OpCode::JumpIfFalse || op == OpCode::JumpIfTrue) {
            const size_t target = op == OpCode::Loop ? ip - operand : ip + operand;
            if (!merge(target, next_height)) return false;
            if (op == OpCode::Jump || op == OpCode::Loop) continue;
        }
        if (ip < code.size() && !merge(ip, next_height)) return false;
    }
    return true;
}

bool inspect_bytecode(const FunctionProto& fn, InstructionStarts& starts,
                      std::string& error, unsigned int depth = 0) {
    constexpr unsigned int kMaxFunctionDepth = 64;
    if (!fn.chunk) {
        error = "function has no code chunk";
        return false;
    }
    if (depth > kMaxFunctionDepth) {
        error = "function constant nesting is too deep";
        return false;
    }
    const Chunk* chunk = fn.chunk.get();
    if (starts.find(chunk) != starts.end()) return true;

    const auto& code = chunk->code;
    std::vector<uint8_t> boundaries(code.size() + 1, 0);
    std::vector<size_t> jump_targets;
    size_t ip = 0;
    while (ip < code.size()) {
        const size_t instruction = ip;
        boundaries[instruction] = 1;
        const uint8_t raw = code[ip++];
        if (raw > static_cast<uint8_t>(OpCode::BuildMap)) {
            error = "unknown opcode";
            return false;
        }
        const OpCode op = static_cast<OpCode>(raw);
        const bool has_u16 = op == OpCode::Const || op == OpCode::GetLocal ||
            op == OpCode::SetLocal || op == OpCode::GetGlobal ||
            op == OpCode::DefineGlobal || op == OpCode::SetGlobal ||
            op == OpCode::Jump || op == OpCode::JumpIfFalse ||
            op == OpCode::JumpIfTrue || op == OpCode::Loop ||
            op == OpCode::BuildList || op == OpCode::BuildMap;
        if (has_u16) {
            if (ip > code.size() || code.size() - ip < 2) {
                error = "truncated 16-bit operand";
                return false;
            }
            const uint16_t operand = static_cast<uint16_t>(code[ip]) |
                static_cast<uint16_t>(static_cast<uint16_t>(code[ip + 1]) << 8);
            ip += 2;

            if (op == OpCode::Const || op == OpCode::GetGlobal ||
                op == OpCode::DefineGlobal || op == OpCode::SetGlobal) {
                if (operand >= chunk->constants.size()) {
                    error = "constant index is out of range";
                    return false;
                }
                if (op != OpCode::Const &&
                    !std::holds_alternative<std::string>(chunk->constants[operand])) {
                    error = "global name constant is not a string";
                    return false;
                }
            }
            if (op == OpCode::Jump || op == OpCode::JumpIfFalse || op == OpCode::JumpIfTrue) {
                if (operand > code.size() - ip) {
                    error = "jump target is out of range";
                    return false;
                }
                jump_targets.push_back(ip + operand);
            } else if (op == OpCode::Loop) {
                if (operand > ip) {
                    error = "loop target is out of range";
                    return false;
                }
                jump_targets.push_back(ip - operand);
            }
        } else if (op == OpCode::Call) {
            if (ip >= code.size()) {
                error = "truncated call operand";
                return false;
            }
            ++ip;
        }
    }
    boundaries[code.size()] = 1;
    for (size_t target : jump_targets) {
        if (target >= boundaries.size() || !boundaries[target]) {
            error = "jump target is not an instruction boundary";
            return false;
        }
    }
    if (!verify_stack_effects(fn, boundaries, error)) return false;

    // Insert before descending so shared or cyclic chunk references cannot recurse forever.
    auto inserted = starts.emplace(chunk, std::move(boundaries)).first;
    for (const auto& constant : chunk->constants) {
        if (const auto* nested = std::get_if<FunctionProto>(&constant)) {
            if (!inspect_bytecode(*nested, starts, error, depth + 1)) {
                starts.erase(inserted);
                return false;
            }
        }
    }
    return true;
}

} // namespace

bool VMValue::is_truthy() const {
    if (is_none()) return false;
    if (is_bool()) return std::get<bool>(data);
    if (is_int()) return std::get<int64_t>(data) != 0;
    if (is_float()) return std::get<double>(data) != 0.0;
    if (is_string()) return !std::get<std::string>(data).empty();
    if (std::holds_alternative<VMListPtr>(data)) {
        const auto& list = std::get<VMListPtr>(data);
        return list && !list->empty();
    }
    if (std::holds_alternative<VMMapPtr>(data)) {
        const auto& map = std::get<VMMapPtr>(data);
        return map && !map->empty();
    }
    return true;
}

namespace {

std::string stringify_vm_value(const VMValue& value, std::unordered_set<const void*>& active,
                               size_t depth) {
    constexpr size_t kMaxDisplayDepth = 128;
    if (value.is_none()) return "none";
    if (value.is_bool()) return std::get<bool>(value.data) ? "true" : "false";
    if (value.is_int()) return std::to_string(std::get<int64_t>(value.data));
    if (value.is_float()) {
        std::ostringstream oss;
        oss << std::get<double>(value.data);
        return oss.str();
    }
    if (value.is_string()) return std::get<std::string>(value.data);
    if (const auto* range = std::get_if<VMRangeVal>(&value.data))
        return std::to_string(range->start) + ".." + std::to_string(range->end);
    if (const auto* list_ptr = std::get_if<VMListPtr>(&value.data)) {
        if (!*list_ptr) return "[]";
        if (depth >= kMaxDisplayDepth) return "[...]";
        const void* identity = list_ptr->get();
        if (!active.insert(identity).second) return "[...]";
        std::string result = "[";
        for (size_t i = 0; i < (*list_ptr)->size(); ++i) {
            if (i) result += ", ";
            result += stringify_vm_value((**list_ptr)[i], active, depth + 1);
        }
        active.erase(identity);
        return result + "]";
    }
    if (const auto* map_ptr = std::get_if<VMMapPtr>(&value.data)) {
        if (!*map_ptr) return "{}";
        if (depth >= kMaxDisplayDepth) return "{...}";
        const void* identity = map_ptr->get();
        if (!active.insert(identity).second) return "{...}";
        const auto& map = **map_ptr;
        std::vector<std::string> keys;
        keys.reserve(map.size());
        for (const auto& entry : map) keys.push_back(entry.first);
        std::sort(keys.begin(), keys.end());
        std::string result = "{";
        for (size_t i = 0; i < keys.size(); ++i) {
            if (i) result += ", ";
            result += keys[i] + ": " + stringify_vm_value(map.at(keys[i]), active, depth + 1);
        }
        active.erase(identity);
        return result + "}";
    }
    return "<func>";
}

} // namespace

std::string VMValue::to_string() const {
    std::unordered_set<const void*> active;
    return stringify_vm_value(*this, active, 0);
}

VirtualMachine::VirtualMachine(DiagnosticEngine& diag, VMLimits limits)
    : diag_(diag), limits_(limits) {
    if (limits_.max_stack_values == 0) limits_.max_stack_values = 1;
    if (limits_.max_call_depth == 0) limits_.max_call_depth = 1;
    stack_.reserve(4096);
    register_builtins();
}

void VirtualMachine::register_builtins() {
    globals_["print"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) std::cout << " ";
            std::cout << args[i].to_string();
        }
        std::cout << "\n";
        return VMValue();
    }));

    globals_["assert"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.empty() || args.size() > 2)
            throw std::runtime_error("assert() expects a condition and an optional string message.");
        if (args.size() == 2 && !args[1].is_string())
            throw std::runtime_error("assert() message must be a string.");
        if (!args[0].is_truthy()) {
            const std::string message = args.size() == 2 ? std::get<std::string>(args[1].data) : "condition was false";
            throw std::runtime_error("Assertion failed: " + message);
        }
        return VMValue();
    }));

    globals_["len"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 1) throw std::runtime_error("len() expects exactly 1 argument.");
        if (args[0].is_string()) return VMValue(static_cast<int64_t>(std::get<std::string>(args[0].data).size()));
        if (std::holds_alternative<VMListPtr>(args[0].data)) {
            const auto& list = std::get<VMListPtr>(args[0].data);
            if (!list) throw std::runtime_error("len() received an invalid list.");
            return VMValue(static_cast<int64_t>(list->size()));
        }
        if (std::holds_alternative<VMMapPtr>(args[0].data)) {
            const auto& map = std::get<VMMapPtr>(args[0].data);
            if (!map) throw std::runtime_error("len() received an invalid map.");
            return VMValue(static_cast<int64_t>(map->size()));
        }
        throw std::runtime_error("len() is not supported for this value type.");
    }));

    globals_["str"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 1) throw std::runtime_error("str() expects exactly 1 argument.");
        return VMValue(args[0].to_string());
    }));

    globals_["type"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 1) throw std::runtime_error("type() expects exactly 1 argument.");
        const auto& value = args[0];
        if (value.is_none()) return VMValue(std::string("none"));
        if (value.is_bool()) return VMValue(std::string("bool"));
        if (value.is_int()) return VMValue(std::string("int"));
        if (value.is_float()) return VMValue(std::string("float"));
        if (value.is_string()) return VMValue(std::string("str"));
        if (std::holds_alternative<VMRangeVal>(value.data)) return VMValue(std::string("range"));
        if (std::holds_alternative<VMListPtr>(value.data)) return VMValue(std::string("list"));
        if (std::holds_alternative<VMMapPtr>(value.data)) return VMValue(std::string("map"));
        return VMValue(std::string("func"));
    }));

    globals_["range"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() == 1 && args[0].is_int()) return VMValue(VMRangeVal{0, std::get<int64_t>(args[0].data)});
        if (args.size() == 2 && args[0].is_int() && args[1].is_int())
            return VMValue(VMRangeVal{std::get<int64_t>(args[0].data), std::get<int64_t>(args[1].data)});
        throw std::runtime_error("range() expects 1 or 2 integer arguments.");
    }));

    globals_["int"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 1) throw std::runtime_error("int() expects exactly 1 argument.");
        if (args[0].is_int()) return args[0];
        if (args[0].is_float()) {
            int64_t converted = 0;
            if (!checked_double_to_int64(std::get<double>(args[0].data), converted))
                throw std::runtime_error("Float is outside the supported int64 range.");
            return VMValue(converted);
        }
        if (args[0].is_bool()) return VMValue(static_cast<int64_t>(std::get<bool>(args[0].data) ? 1 : 0));
        if (args[0].is_string()) {
            const auto& text = std::get<std::string>(args[0].data);
            size_t parsed = 0;
            const int64_t value = std::stoll(text, &parsed);
            if (parsed != text.size()) throw std::runtime_error("Cannot convert string to int: trailing characters.");
            return VMValue(value);
        }
        throw std::runtime_error("Cannot convert this value type to int.");
    }));

    globals_["float"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 1) throw std::runtime_error("float() expects exactly 1 argument.");
        if (args[0].is_float()) return args[0];
        if (args[0].is_int()) return VMValue(static_cast<double>(std::get<int64_t>(args[0].data)));
        if (args[0].is_string()) {
            const auto& text = std::get<std::string>(args[0].data);
            size_t parsed = 0;
            const double value = std::stod(text, &parsed);
            if (parsed != text.size()) throw std::runtime_error("Cannot convert string to float: trailing characters.");
            return VMValue(value);
        }
        throw std::runtime_error("Cannot convert this value type to float.");
    }));

    globals_["abs"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 1) throw std::runtime_error("abs() expects exactly 1 argument.");
        if (args[0].is_int()) {
            int64_t result = 0;
            if (!checked_abs_int64(std::get<int64_t>(args[0].data), result))
                throw std::runtime_error("Integer overflow in abs().");
            return VMValue(result);
        }
        if (args[0].is_float()) return VMValue(std::abs(std::get<double>(args[0].data)));
        throw std::runtime_error("abs() expects a numeric value.");
    }));

    const auto numeric_extreme = [](const std::vector<VMValue>& args, bool want_min) -> VMValue {
        if (args.empty()) throw std::runtime_error("min()/max() expects at least one number.");
        std::vector<VMValue> values;
        if (args.size() == 1 && std::holds_alternative<VMListPtr>(args[0].data)) {
            const auto& list = std::get<VMListPtr>(args[0].data);
            if (!list || list->empty()) throw std::runtime_error("min()/max() does not accept an empty list.");
            values = *list;
        } else values = args;
        const VMValue* best = nullptr;
        double best_number = 0.0;
        for (const auto& value : values) {
            if (!value.is_int() && !value.is_float()) throw std::runtime_error("min()/max() expects only numbers.");
            const double number = value.is_int() ? static_cast<double>(std::get<int64_t>(value.data)) : std::get<double>(value.data);
            if (std::isnan(number)) throw std::runtime_error("min()/max() does not accept NaN.");
            if (!best || (want_min ? number < best_number : number > best_number)) { best = &value; best_number = number; }
        }
        return *best;
    };
    globals_["min"] = VMValue(VMNativeFn([numeric_extreme](const std::vector<VMValue>& args) { return numeric_extreme(args, true); }));
    globals_["max"] = VMValue(VMNativeFn([numeric_extreme](const std::vector<VMValue>& args) { return numeric_extreme(args, false); }));

    globals_["push"] = VMValue(VMNativeFn([this](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() != 2 || !std::holds_alternative<VMListPtr>(args[0].data))
            throw std::runtime_error("push(list, value) expects a list and a value.");
        const auto& list = std::get<VMListPtr>(args[0].data);
        if (!list) throw std::runtime_error("push() received an invalid list.");
        if (list->size() >= limits_.max_collection_items)
            throw std::runtime_error("Execution limit exceeded: collection item limit reached.");
        list->push_back(args[1]);
        return VMValue();
    }));

    globals_["input"] = VMValue(VMNativeFn([](const std::vector<VMValue>& args) -> VMValue {
        if (args.size() > 1) throw std::runtime_error("input() accepts at most one prompt.");
        if (!args.empty()) std::cout << args[0].to_string();
        std::string line;
        if (!std::getline(std::cin, line) && !std::cin.eof())
            throw std::runtime_error("input() failed while reading standard input.");
        return VMValue(std::move(line));
    }));

    globals_["clock_ms"] = VMValue(VMNativeFn([](const std::vector<VMValue>&) -> VMValue {
        auto now = std::chrono::steady_clock::now().time_since_epoch();
        double ms = std::chrono::duration<double, std::milli>(now).count();
        return VMValue(ms);
    }));
}

bool VirtualMachine::run(const FunctionProto& main_fn) {
    stack_.clear();
    frames_.clear();

    InstructionStarts instruction_starts;
    std::string validation_error;
    if (!inspect_bytecode(main_fn, instruction_starts, validation_error)) {
        diag_.report("PNH-E420", {"<vm>", 0, 1}, "Invalid bytecode: " + validation_error + ".");
        return false;
    }

    if (!main_fn.chunk) {
        diag_.report("PNH-E420", {"<vm>", 0, 1}, "Invalid bytecode: function has no code chunk.");
        return false;
    }

    stack_.reserve(std::min({limits_.max_stack_values, main_fn.chunk->code.size() + size_t{1}, size_t{4096}}));
    frames_.reserve(std::min(limits_.max_call_depth, size_t{64}));
    push(VMValue(main_fn));
    frames_.push_back({main_fn, 0, 0, &instruction_starts.at(main_fn.chunk.get())});
    uint64_t remaining_instructions = limits_.instruction_budget;

    try {
    while (!frames_.empty()) {
        CallFrame& frame = frames_.back();
        if (!frame.fn.chunk) throw std::runtime_error("Malformed bytecode: function has no code chunk.");
        const auto& code = frame.fn.chunk->code;
        if (frame.ip >= code.size()) {
            frames_.pop_back();
            continue;
        }
        if (remaining_instructions == 0) {
            diag_.report("PNH-E422", {"<vm>", current_line(frame), 1},
                         "Execution limit exceeded: instruction budget exhausted.");
            return false;
        }
        --remaining_instructions;
        if (!frame.instruction_boundaries || frame.ip >= frame.instruction_boundaries->size() ||
            !(*frame.instruction_boundaries)[frame.ip])
            throw std::runtime_error("Malformed bytecode: instruction pointer is not at an instruction boundary.");

        OpCode op = static_cast<OpCode>(code[frame.ip++]);
        switch (op) {
            case OpCode::Const: {
                uint16_t idx = read_u16(frame);
                const auto& c = frame.fn.chunk->constants.at(idx);
                std::visit([this](const auto& v) { push(VMValue(v)); }, c);
                break;
            }
            case OpCode::None: push(VMValue()); break;
            case OpCode::True: push(VMValue(true)); break;
            case OpCode::False: push(VMValue(false)); break;
            case OpCode::Pop: pop(); break;

            case OpCode::GetLocal: {
                uint16_t slot = read_u16(frame);
                if (frame.slot_base > stack_.size() || slot >= stack_.size() - frame.slot_base)
                    throw std::runtime_error("Malformed bytecode: local slot is out of range.");
                push(stack_[frame.slot_base + slot]);
                break;
            }
            case OpCode::SetLocal: {
                uint16_t slot = read_u16(frame);
                if (frame.slot_base > stack_.size() || slot >= stack_.size() - frame.slot_base)
                    throw std::runtime_error("Malformed bytecode: local slot is out of range.");
                stack_[frame.slot_base + slot] = peek();
                break;
            }
            case OpCode::GetGlobal: {
                uint16_t idx = read_u16(frame);
                const auto& name = std::get<std::string>(frame.fn.chunk->constants.at(idx));
                auto it = globals_.find(name);
                if (it == globals_.end()) {
                    diag_.report("PNH-E410", {"<vm>", current_line(frame), 1},
                                 "Undefined global '" + name + "'.");
                    return false;
                }
                push(it->second);
                break;
            }
            case OpCode::DefineGlobal: {
                uint16_t idx = read_u16(frame);
                const auto& name = std::get<std::string>(frame.fn.chunk->constants.at(idx));
                globals_[name] = pop();
                break;
            }
            case OpCode::SetGlobal: {
                uint16_t idx = read_u16(frame);
                const auto& name = std::get<std::string>(frame.fn.chunk->constants.at(idx));
                globals_[name] = peek();
                break;
            }
            case OpCode::ToStr: {
                VMValue v = pop();
                push(VMValue(v.to_string()));
                break;
            }
            case OpCode::Add: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) {
                    int64_t result = 0;
                    if (!checked_add_int64(std::get<int64_t>(a.data), std::get<int64_t>(b.data), result))
                        throw std::runtime_error("Integer overflow in addition.");
                    push(VMValue(result));
                } else if (a.is_string() && b.is_string()) {
                    push(VMValue(std::get<std::string>(a.data) + std::get<std::string>(b.data)));
                } else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da + db));
                }
                break;
            }
            case OpCode::Sub: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) {
                    int64_t result = 0;
                    if (!checked_sub_int64(std::get<int64_t>(a.data), std::get<int64_t>(b.data), result))
                        throw std::runtime_error("Integer overflow in subtraction.");
                    push(VMValue(result));
                } else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da - db));
                }
                break;
            }
            case OpCode::Mul: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) {
                    int64_t result = 0;
                    if (!checked_mul_int64(std::get<int64_t>(a.data), std::get<int64_t>(b.data), result))
                        throw std::runtime_error("Integer overflow in multiplication.");
                    push(VMValue(result));
                } else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da * db));
                }
                break;
            }
            case OpCode::Div: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) {
                    int64_t ib = std::get<int64_t>(b.data);
                    if (ib == 0) {
                        diag_.report("PNH-E411", {"<vm>", 0, 1}, "Division by zero.");
                        return false;
                    }
                    int64_t result = 0;
                    if (!checked_div_int64(std::get<int64_t>(a.data), ib, result))
                        throw std::runtime_error("Integer overflow in division.");
                    push(VMValue(result));
                } else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    if (db == 0.0) throw std::runtime_error("Division by zero.");
                    push(VMValue(da / db));
                }
                break;
            }
            case OpCode::Mod: {
                VMValue b = pop();
                VMValue a = pop();
                int64_t result = 0;
                if (!checked_mod_int64(std::get<int64_t>(a.data), std::get<int64_t>(b.data), result))
                    throw std::runtime_error("Invalid modulo operation.");
                push(VMValue(result));
                break;
            }
            case OpCode::Neg: {
                VMValue a = pop();
                if (a.is_int()) {
                    int64_t result = 0;
                    if (!checked_neg_int64(std::get<int64_t>(a.data), result))
                        throw std::runtime_error("Integer overflow in unary negation.");
                    push(VMValue(result));
                }
                else push(VMValue(-std::get<double>(a.data)));
                break;
            }
            case OpCode::Not: {
                push(VMValue(!pop().is_truthy()));
                break;
            }
            case OpCode::Eq: {
                VMValue b = pop();
                VMValue a = pop();
                bool eq = false;
                if (a.is_int() && b.is_int()) eq = std::get<int64_t>(a.data) == std::get<int64_t>(b.data);
                else if ((a.is_int() || a.is_float()) && (b.is_int() || b.is_float())) {
                    const double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    const double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    eq = da == db;
                }
                else if (a.is_bool() && b.is_bool()) eq = std::get<bool>(a.data) == std::get<bool>(b.data);
                else if (a.is_string() && b.is_string()) eq = std::get<std::string>(a.data) == std::get<std::string>(b.data);
                push(VMValue(eq));
                break;
            }
            case OpCode::Neq: {
                VMValue b = pop();
                VMValue a = pop();
                bool eq = false;
                if (a.is_int() && b.is_int()) eq = std::get<int64_t>(a.data) == std::get<int64_t>(b.data);
                else if ((a.is_int() || a.is_float()) && (b.is_int() || b.is_float())) {
                    const double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    const double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    eq = da == db;
                }
                else if (a.is_bool() && b.is_bool()) eq = std::get<bool>(a.data) == std::get<bool>(b.data);
                else if (a.is_string() && b.is_string()) eq = std::get<std::string>(a.data) == std::get<std::string>(b.data);
                push(VMValue(!eq));
                break;
            }
            case OpCode::Lt: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) push(VMValue(std::get<int64_t>(a.data) < std::get<int64_t>(b.data)));
                else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da < db));
                }
                break;
            }
            case OpCode::Le: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) push(VMValue(std::get<int64_t>(a.data) <= std::get<int64_t>(b.data)));
                else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da <= db));
                }
                break;
            }
            case OpCode::Gt: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) push(VMValue(std::get<int64_t>(a.data) > std::get<int64_t>(b.data)));
                else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da > db));
                }
                break;
            }
            case OpCode::Ge: {
                VMValue b = pop();
                VMValue a = pop();
                if (a.is_int() && b.is_int()) push(VMValue(std::get<int64_t>(a.data) >= std::get<int64_t>(b.data)));
                else {
                    double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
                    double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
                    push(VMValue(da >= db));
                }
                break;
            }
            case OpCode::Jump: {
                uint16_t offset = read_u16(frame);
                if (offset > code.size() - frame.ip) throw std::runtime_error("Malformed bytecode: jump target is out of range.");
                frame.ip += offset;
                break;
            }
            case OpCode::JumpIfFalse: {
                uint16_t offset = read_u16(frame);
                if (!peek().is_truthy()) {
                    if (offset > code.size() - frame.ip) throw std::runtime_error("Malformed bytecode: jump target is out of range.");
                    frame.ip += offset;
                }
                break;
            }
            case OpCode::JumpIfTrue: {
                uint16_t offset = read_u16(frame);
                if (peek().is_truthy()) {
                    if (offset > code.size() - frame.ip) throw std::runtime_error("Malformed bytecode: jump target is out of range.");
                    frame.ip += offset;
                }
                break;
            }
            case OpCode::Loop: {
                uint16_t offset = read_u16(frame);
                if (offset > frame.ip) throw std::runtime_error("Malformed bytecode: loop target is out of range.");
                frame.ip -= offset;
                break;
            }
            case OpCode::Call: {
                if (frame.ip >= code.size()) throw std::runtime_error("Malformed bytecode: truncated call instruction.");
                uint8_t arg_count = code[frame.ip++];
                if (stack_.size() <= arg_count) throw std::runtime_error("Malformed bytecode: call stack underflow.");
                size_t callee_idx = stack_.size() - 1 - arg_count;
                VMValue callee = stack_[callee_idx];
                if (std::holds_alternative<VMNativeFn>(callee.data)) {
                    std::vector<VMValue> args;
                    args.reserve(arg_count);
                    for (size_t i = callee_idx + 1; i < stack_.size(); ++i) {
                        args.push_back(std::move(stack_[i]));
                    }
                    stack_.resize(callee_idx);
                    try {
                        push(std::get<VMNativeFn>(callee.data)(args));
                    } catch (const std::exception& err) {
                        diag_.report("PNH-E321", {"<vm>", current_line(frame), 1},
                                     std::string("Runtime error in built-in function: ") + err.what());
                        return false;
                    }
                } else if (std::holds_alternative<FunctionProto>(callee.data)) {
                    const auto& fn = std::get<FunctionProto>(callee.data);
                    if (fn.arity != static_cast<int>(arg_count))
                        throw std::runtime_error("Function '" + fn.name + "' called with the wrong number of arguments.");
                    if (frames_.size() >= limits_.max_call_depth)
                        throw std::runtime_error("Execution limit exceeded: maximum call depth reached.");
                    auto boundary_it = instruction_starts.find(fn.chunk.get());
                    if (boundary_it == instruction_starts.end())
                        throw std::runtime_error("Malformed bytecode: function chunk was not validated.");
                    frames_.push_back({fn, 0, callee_idx, &boundary_it->second});
                } else {
                    diag_.report("PNH-E412", {"<vm>", 0, 1}, "Attempted to call a non-callable value.");
                    return false;
                }
                break;
            }
            case OpCode::Return: {
                VMValue ret = pop();
                size_t base = frame.slot_base;
                frames_.pop_back();
                if (frames_.empty()) {
                    return true;
                }
                stack_.resize(base);
                push(std::move(ret));
                break;
            }
            case OpCode::BuildList: {
                uint16_t count = read_u16(frame);
                if (count > limits_.max_collection_items)
                    throw std::runtime_error("Execution limit exceeded: collection item limit reached.");
                auto vec = std::make_shared<std::vector<VMValue>>(count);
                for (int i = static_cast<int>(count) - 1; i >= 0; --i) {
                    (*vec)[static_cast<size_t>(i)] = pop();
                }
                push(VMValue(std::move(vec)));
                break;
            }
            case OpCode::BuildMap: {
                uint16_t count = read_u16(frame);
                if (count > limits_.max_collection_items)
                    throw std::runtime_error("Execution limit exceeded: collection item limit reached.");
                auto map = std::make_shared<std::unordered_map<std::string, VMValue>>();
                std::vector<std::pair<VMValue, VMValue>> entries(count);
                for (size_t i = count; i > 0; --i) {
                    entries[i - 1].second = pop();
                    entries[i - 1].first = pop();
                }
                for (const auto& entry : entries) (*map)[entry.first.to_string()] = entry.second;
                push(VMValue(std::move(map)));
                break;
            }
            case OpCode::IndexGet: {
                VMValue idx = pop();
                VMValue target = pop();
                if (std::holds_alternative<VMListPtr>(target.data) && idx.is_int()) {
                    const auto& vec = *std::get<VMListPtr>(target.data);
                    int64_t index = std::get<int64_t>(idx.data);
                    if (index < 0 || static_cast<uint64_t>(index) >= vec.size()) {
                        diag_.report("PNH-E310", {"<vm>", current_line(frame), 1}, "List index is out of bounds.");
                        return false;
                    }
                    push(vec[static_cast<size_t>(index)]);
                } else if (std::holds_alternative<VMMapPtr>(target.data)) {
                    const auto& map = *std::get<VMMapPtr>(target.data);
                    auto it = map.find(idx.to_string());
                    if (it == map.end()) {
                        diag_.report("PNH-E312", {"<vm>", current_line(frame), 1}, "Map key was not found.");
                        return false;
                    }
                    push(it->second);
                } else if (target.is_string() && idx.is_int()) {
                    const auto& str = std::get<std::string>(target.data);
                    int64_t index = std::get<int64_t>(idx.data);
                    if (index < 0 || static_cast<uint64_t>(index) >= str.size()) {
                        diag_.report("PNH-E310", {"<vm>", current_line(frame), 1}, "String index is out of bounds.");
                        return false;
                    }
                    push(VMValue(std::string(1, str[static_cast<size_t>(index)])));
                } else {
                    diag_.report("PNH-E313", {"<vm>", current_line(frame), 1}, "Value cannot be indexed with this key.");
                    return false;
                }
                break;
            }
            case OpCode::IndexSet: {
                VMValue idx = pop();
                VMValue target = pop();
                VMValue value = pop();
                if (std::holds_alternative<VMListPtr>(target.data) && idx.is_int()) {
                    auto& vec = *std::get<VMListPtr>(target.data);
                    int64_t index = std::get<int64_t>(idx.data);
                    if (index < 0 || static_cast<uint64_t>(index) >= vec.size()) {
                        diag_.report("PNH-E310", {"<vm>", current_line(frame), 1}, "List index is out of bounds.");
                        return false;
                    }
                    vec[static_cast<size_t>(index)] = value;
                } else if (std::holds_alternative<VMMapPtr>(target.data)) {
                    auto& map = *std::get<VMMapPtr>(target.data);
                    const std::string key = idx.to_string();
                    if (!map.contains(key) && map.size() >= limits_.max_collection_items)
                        throw std::runtime_error("Execution limit exceeded: collection item limit reached.");
                    map[key] = value;
                } else {
                    diag_.report("PNH-E313", {"<vm>", current_line(frame), 1}, "Value does not support indexed assignment.");
                    return false;
                }
                push(std::move(value));
                break;
            }
            default:
                throw std::runtime_error("Malformed bytecode: unknown opcode.");
        }
    }
    } catch (const std::exception& err) {
        const std::string_view message(err.what());
        if (message.starts_with("Execution limit exceeded:"))
            diag_.report("PNH-E422", {"<vm>", 0, 1}, std::string(message));
        else
            diag_.report("PNH-E420", {"<vm>", 0, 1}, std::string("Invalid or failed bytecode execution: ") + err.what());
        return false;
    } catch (...) {
        diag_.report("PNH-E420", {"<vm>", 0, 1}, "Invalid bytecode caused an unknown runtime failure.");
        return false;
    }
    return true;
}

} // namespace pnh

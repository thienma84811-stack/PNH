#include "interpreter.hpp"
#include "../runtime/modules.hpp"
#include "../common/checked_int.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace pnh {

namespace {

struct ReturnSignal {
    Value value;
};
struct BreakSignal {};
struct ContinueSignal {};

struct PnhRuntimeError : public std::runtime_error {
    std::string code;
    SourceLocation loc;
    std::string fix;
    PnhRuntimeError(std::string c, SourceLocation l, std::string msg, std::string f = "")
        : std::runtime_error(std::move(msg)), code(std::move(c)), loc(std::move(l)), fix(std::move(f)) {}
};

bool values_equal(const Value& a, const Value& b) {
    if (a.is_none() && b.is_none()) return true;
    if (a.is_bool() && b.is_bool()) return std::get<bool>(a.data) == std::get<bool>(b.data);
    if (a.is_int() && b.is_int()) return std::get<int64_t>(a.data) == std::get<int64_t>(b.data);
    if ((a.is_int() || a.is_float()) && (b.is_int() || b.is_float())) {
        double da = a.is_int() ? static_cast<double>(std::get<int64_t>(a.data)) : std::get<double>(a.data);
        double db = b.is_int() ? static_cast<double>(std::get<int64_t>(b.data)) : std::get<double>(b.data);
        return da == db;
    }
    if (a.is_string() && b.is_string()) return std::get<std::string>(a.data) == std::get<std::string>(b.data);
    return false;
}

double as_double(const Value& v, const SourceLocation& loc) {
    if (v.is_int()) return static_cast<double>(std::get<int64_t>(v.data));
    if (v.is_float()) return std::get<double>(v.data);
    throw PnhRuntimeError("PNH-E301", loc,
                          "Expected a number, got '" + v.type_name() + "'.",
                          "Use int(...) or float(...) to convert.");
}

} // namespace

bool Value::is_truthy() const {
    if (is_none()) return false;
    if (is_bool()) return std::get<bool>(data);
    if (is_int()) return std::get<int64_t>(data) != 0;
    if (is_float()) return std::get<double>(data) != 0.0;
    if (is_string()) return !std::get<std::string>(data).empty();
    if (std::holds_alternative<ListPtr>(data)) {
        const auto& list = std::get<ListPtr>(data);
        return list && !list->empty();
    }
    if (std::holds_alternative<MapPtr>(data)) {
        const auto& map = std::get<MapPtr>(data);
        return map && !map->empty();
    }
    return true;
}

std::string Value::type_name() const {
    if (is_none()) return "none";
    if (is_bool()) return "bool";
    if (is_int()) return "int";
    if (is_float()) return "float";
    if (is_string()) return "str";
    if (std::holds_alternative<ListPtr>(data)) return "list";
    if (std::holds_alternative<MapPtr>(data)) return "map";
    if (std::holds_alternative<TensorPtr>(data)) return "tensor";
    if (std::holds_alternative<ImagePtr>(data)) return "image";
    if (std::holds_alternative<std::shared_ptr<PointerVal>>(data)) return "pointer";
    if (std::holds_alternative<RangeVal>(data)) return "range";
    if (std::holds_alternative<FunctionVal>(data) || std::holds_alternative<NativeFn>(data)) return "func";
    if (std::holds_alternative<StructTypeVal>(data)) return "type";
    if (std::holds_alternative<std::shared_ptr<StructInstanceVal>>(data)) {
        return std::get<std::shared_ptr<StructInstanceVal>>(data)->type_name;
    }
    return "unknown";
}

namespace {

std::string stringify_value(const Value& value, std::unordered_set<const void*>& active,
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
    if (const auto* list_ptr = std::get_if<ListPtr>(&value.data)) {
        if (!*list_ptr) return "[]";
        if (depth >= kMaxDisplayDepth) return "[...]";
        const void* identity = list_ptr->get();
        if (!active.insert(identity).second) return "[...]";
        std::string result = "[";
        for (size_t i = 0; i < (*list_ptr)->size(); ++i) {
            if (i) result += ", ";
            result += stringify_value((**list_ptr)[i], active, depth + 1);
        }
        active.erase(identity);
        return result + "]";
    }
    if (const auto* map_ptr = std::get_if<MapPtr>(&value.data)) {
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
            result += keys[i] + ": " + stringify_value(map.at(keys[i]), active, depth + 1);
        }
        active.erase(identity);
        return result + "}";
    }
    if (const auto* tensor_ptr = std::get_if<TensorPtr>(&value.data)) {
        if (!*tensor_ptr) return "Tensor(0x0)[]";
        const auto& tensor = **tensor_ptr;
        std::ostringstream oss;
        oss << "Tensor(" << tensor.rows << "x" << tensor.cols << ")[";
        for (int64_t r = 0; r < tensor.rows; ++r) {
            if (r) oss << ", ";
            oss << "[";
            for (int64_t c = 0; c < tensor.cols; ++c) {
                if (c) oss << ", ";
                oss << tensor.data[static_cast<size_t>(r * tensor.cols + c)];
            }
            oss << "]";
        }
        oss << "]";
        return oss.str();
    }
    if (const auto* image_ptr = std::get_if<ImagePtr>(&value.data)) {
        if (!*image_ptr) return "Image(0x0)";
        return "Image(" + std::to_string((*image_ptr)->width) + "x" + std::to_string((*image_ptr)->height) + ")";
    }
    if (std::holds_alternative<std::shared_ptr<PointerVal>>(value.data)) return "<pointer>";
    if (std::holds_alternative<RangeVal>(value.data)) {
        const auto range = std::get<RangeVal>(value.data);
        return std::to_string(range.start) + ".." + std::to_string(range.end);
    }
    if (const auto* instance_ptr = std::get_if<std::shared_ptr<StructInstanceVal>>(&value.data)) {
        if (!*instance_ptr) return "<instance>";
        if (depth >= kMaxDisplayDepth) return (*instance_ptr)->type_name + "(...)";
        const void* identity = instance_ptr->get();
        if (!active.insert(identity).second) return (*instance_ptr)->type_name + "(...)";
        std::vector<std::string> names;
        names.reserve((*instance_ptr)->fields.size());
        for (const auto& field : (*instance_ptr)->fields) names.push_back(field.first);
        std::sort(names.begin(), names.end());
        std::string result = (*instance_ptr)->type_name + "(";
        bool first = true;
        for (const auto& name : names) {
            if (!first) result += ", ";
            first = false;
            result += name + ": " + stringify_value((*instance_ptr)->fields.at(name), active, depth + 1);
        }
        active.erase(identity);
        return result + ")";
    }
    return "<" + value.type_name() + ">";
}

} // namespace

std::string Value::to_string() const {
    // Avoid allocating cycle-tracking state for the primitive values used most often.
    if (is_none()) return "none";
    if (is_bool()) return std::get<bool>(data) ? "true" : "false";
    if (is_int()) return std::to_string(std::get<int64_t>(data));
    if (is_float()) {
        std::ostringstream oss;
        oss << std::get<double>(data);
        return oss.str();
    }
    if (is_string()) return std::get<std::string>(data);
    std::unordered_set<const void*> active;
    return stringify_value(*this, active, 0);
}

void Environment::define(const std::string& name, Value val, bool is_mutable) {
    values_[name] = Entry{std::move(val), is_mutable};
}

Value Environment::get(const std::string& name, const SourceLocation& loc) const {
    for (const Environment* scope = this; scope; scope = scope->parent_.get()) {
        auto it = scope->values_.find(name);
        if (it != scope->values_.end()) return it->second.value;
    }
    throw PnhRuntimeError("PNH-E302", loc,
                          "Undefined variable '" + name + "'.",
                          "Declare '" + name + "' with 'let' or 'var' before reading it.");
}

void Environment::assign(const std::string& name, Value val, const SourceLocation& loc) {
    for (Environment* scope = this; scope; scope = scope->parent_.get()) {
        auto it = scope->values_.find(name);
        if (it == scope->values_.end()) continue;
        if (!it->second.is_mutable) {
            throw PnhRuntimeError("PNH-E303", loc,
                                  "Cannot reassign constant '" + name + "'.",
                                  "Remove 'const' when declaring '" + name + "' to allow mutation.");
        }
        it->second.value = std::move(val);
        return;
    }
    // Implicit variable declaration in current scope
    define(name, std::move(val), true);
}

bool Environment::exists_in_current(const std::string& name) const {
    return values_.find(name) != values_.end();
}

Interpreter::Interpreter(DiagnosticEngine& diag) : diag_(diag) {
    globals_ = std::make_shared<Environment>();
    env_ = globals_;
    register_builtins();
}

void Interpreter::register_builtins() {
    globals_->define("print", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation&) -> Value {
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) std::cout << " ";
            std::cout << args[i].to_string();
        }
        std::cout << "\n";
        return Value();
    })), false);

    globals_->define("assert", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.empty() || args.size() > 2)
            throw PnhRuntimeError("PNH-E304", loc, "assert() expects a condition and an optional string message.");
        if (args.size() == 2 && !args[1].is_string())
            throw PnhRuntimeError("PNH-E301", loc, "assert() message must be a string.");
        if (!args[0].is_truthy()) {
            const std::string message = args.size() == 2 ? std::get<std::string>(args[1].data) : "condition was false";
            throw PnhRuntimeError("PNH-E324", loc, "Assertion failed: " + message,
                                  "Check the condition or update the expected value.");
        }
        return Value();
    })), false);

    globals_->define("len", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 1) {
            throw PnhRuntimeError("PNH-E304", loc, "len() expects exactly 1 argument.");
        }
        const Value& v = args[0];
        if (v.is_string()) return Value(static_cast<int64_t>(std::get<std::string>(v.data).size()));
        if (std::holds_alternative<ListPtr>(v.data)) return Value(static_cast<int64_t>(std::get<ListPtr>(v.data)->size()));
        if (std::holds_alternative<MapPtr>(v.data)) return Value(static_cast<int64_t>(std::get<MapPtr>(v.data)->size()));
        throw PnhRuntimeError("PNH-E305", loc, "len() is not supported for type '" + v.type_name() + "'.");
    })), false);

    globals_->define("str", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 1) throw PnhRuntimeError("PNH-E304", loc, "str() expects 1 argument.");
        return Value(args[0].to_string());
    })), false);

    globals_->define("int", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 1) throw PnhRuntimeError("PNH-E304", loc, "int() expects 1 argument.");
        const Value& v = args[0];
        if (v.is_int()) return v;
        if (v.is_float()) {
            int64_t converted = 0;
            if (!checked_double_to_int64(std::get<double>(v.data), converted))
                throw PnhRuntimeError("PNH-E306", loc, "Float is outside the supported int64 range.");
            return Value(converted);
        }
        if (v.is_bool()) return Value(static_cast<int64_t>(std::get<bool>(v.data) ? 1 : 0));
        if (v.is_string()) {
            try {
                const auto& text = std::get<std::string>(v.data);
                size_t parsed = 0;
                const int64_t value = std::stoll(text, &parsed);
                if (parsed != text.size()) throw std::invalid_argument("trailing characters");
                return Value(value);
            } catch (...) {
                throw PnhRuntimeError("PNH-E306", loc,
                                      "Cannot convert string '" + std::get<std::string>(v.data) + "' to int.");
            }
        }
        throw PnhRuntimeError("PNH-E306", loc, "Cannot convert '" + v.type_name() + "' to int.");
    })), false);

    globals_->define("float", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 1) throw PnhRuntimeError("PNH-E304", loc, "float() expects 1 argument.");
        const Value& v = args[0];
        if (v.is_float()) return v;
        if (v.is_int()) return Value(static_cast<double>(std::get<int64_t>(v.data)));
        if (v.is_string()) {
            try {
                const auto& text = std::get<std::string>(v.data);
                size_t parsed = 0;
                const double value = std::stod(text, &parsed);
                if (parsed != text.size()) throw std::invalid_argument("trailing characters");
                return Value(value);
            } catch (...) {
                throw PnhRuntimeError("PNH-E306", loc,
                                      "Cannot convert string '" + std::get<std::string>(v.data) + "' to float.");
            }
        }
        throw PnhRuntimeError("PNH-E306", loc, "Cannot convert '" + v.type_name() + "' to float.");
    })), false);

    globals_->define("type", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 1) throw PnhRuntimeError("PNH-E304", loc, "type() expects 1 argument.");
        return Value(args[0].type_name());
    })), false);

    globals_->define("range", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() == 1 && args[0].is_int()) {
            return Value(RangeVal{0, std::get<int64_t>(args[0].data)});
        }
        if (args.size() == 2 && args[0].is_int() && args[1].is_int()) {
            return Value(RangeVal{std::get<int64_t>(args[0].data), std::get<int64_t>(args[1].data)});
        }
        throw PnhRuntimeError("PNH-E304", loc, "range() expects 1 or 2 integer arguments.");
    })), false);

    globals_->define("abs", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 1) throw PnhRuntimeError("PNH-E304", loc, "abs() expects 1 argument.");
        if (args[0].is_int()) {
            int64_t result = 0;
            if (!checked_abs_int64(std::get<int64_t>(args[0].data), result))
                throw PnhRuntimeError("PNH-E317", loc, "Integer overflow in abs().");
            return Value(result);
        }
        return Value(std::abs(as_double(args[0], loc)));
    })), false);

    const auto numeric_extreme = [](const std::vector<Value>& args, bool want_min) -> Value {
        if (args.empty()) throw std::runtime_error("min()/max() expects at least one number.");
        std::vector<Value> values;
        if (args.size() == 1 && std::holds_alternative<ListPtr>(args[0].data)) {
            const auto& list = std::get<ListPtr>(args[0].data);
            if (!list || list->empty()) throw std::runtime_error("min()/max() does not accept an empty list.");
            values = *list;
        } else values = args;
        const Value* best = nullptr;
        double best_number = 0.0;
        for (const auto& value : values) {
            if (!value.is_int() && !value.is_float()) throw std::runtime_error("min()/max() expects only numbers.");
            const double number = value.is_int() ? static_cast<double>(std::get<int64_t>(value.data)) : std::get<double>(value.data);
            if (std::isnan(number)) throw std::runtime_error("min()/max() does not accept NaN.");
            if (!best || (want_min ? number < best_number : number > best_number)) { best = &value; best_number = number; }
        }
        return *best;
    };
    globals_->define("min", Value(NativeFn([numeric_extreme](const std::vector<Value>& args, const SourceLocation&) { return numeric_extreme(args, true); })), false);
    globals_->define("max", Value(NativeFn([numeric_extreme](const std::vector<Value>& args, const SourceLocation&) { return numeric_extreme(args, false); })), false);

    globals_->define("push", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() != 2 || !std::holds_alternative<ListPtr>(args[0].data)) {
            throw PnhRuntimeError("PNH-E304", loc, "push(list, value) expects a list and a value.");
        }
        auto list = std::get<ListPtr>(args[0].data);
        if (!list) throw PnhRuntimeError("PNH-E305", loc, "push() received an invalid list.");
        if (list->size() >= kCollectionItemLimit)
            throw PnhRuntimeError("PNH-E323", loc, "Collection item limit exceeded (1,000,000 items).");
        list->push_back(args[1]);
        return Value();
    })), false);

    globals_->define("input", Value(NativeFn([](const std::vector<Value>& args, const SourceLocation& loc) -> Value {
        if (args.size() > 1) throw PnhRuntimeError("PNH-E304", loc, "input() accepts at most one prompt.");
        if (!args.empty()) std::cout << args[0].to_string();
        std::string line;
        std::getline(std::cin, line);
        return Value(line);
    })), false);

    globals_->define("clock_ms", Value(NativeFn([](const std::vector<Value>&, const SourceLocation&) -> Value {
        auto now = std::chrono::steady_clock::now().time_since_epoch();
        double ms = std::chrono::duration<double, std::milli>(now).count();
        return Value(ms);
    })), false);
}

bool Interpreter::execute(const Program& program) {
    executed_steps_ = 0;
    try {
        for (const auto& stmt : program.statements) {
            exec_stmt(stmt);
        }
        return true;
    } catch (const PnhRuntimeError& err) {
        diag_.report(err.code, err.loc, err.what(), err.fix);
        return false;
    }
}

void Interpreter::consume_step(const SourceLocation& loc) {
    if (++executed_steps_ > kStepLimit) {
        throw PnhRuntimeError("PNH-E322", loc,
            "Interpreter instruction limit exceeded (10,000,000 steps).",
            "Reduce the work or split it across separate runs.");
    }
}

Value Interpreter::eval_repl_stmt(const StmtPtr& stmt) {
    executed_steps_ = 0;
    try {
        if (auto es = std::dynamic_pointer_cast<ExprStmt>(stmt)) {
            return eval_expr(es->expr);
        }
        exec_stmt(stmt);
        return Value();
    } catch (const PnhRuntimeError& err) {
        diag_.report(err.code, err.loc, err.what(), err.fix);
        return Value();
    }
}

void Interpreter::exec_block(const std::shared_ptr<BlockStmt>& block, std::shared_ptr<Environment> block_env) {
    if (!block) return;
    auto prev = env_;
    env_ = std::move(block_env);
    try {
        for (const auto& s : block->statements) {
            exec_stmt(s);
        }
    } catch (...) {
        env_ = prev;
        throw;
    }
    env_ = prev;
}

void Interpreter::exec_stmt(const StmtPtr& stmt) {
    if (!stmt) return;
    consume_step(stmt->loc);

    if (auto ls = std::dynamic_pointer_cast<LetStmt>(stmt)) {
        Value val = eval_expr(ls->initializer);
        env_->define(ls->name, std::move(val), ls->is_mutable);
        return;
    }

    if (auto es = std::dynamic_pointer_cast<ExprStmt>(stmt)) {
        eval_expr(es->expr);
        return;
    }

    if (auto fn = std::dynamic_pointer_cast<FuncDeclStmt>(stmt)) {
        FunctionVal fv{fn, env_, nullptr};
        env_->define(fn->name, Value(std::move(fv)), false);
        return;
    }

    if (auto st = std::dynamic_pointer_cast<StructDeclStmt>(stmt)) {
        StructTypeVal stv;
        stv.name = st->name;
        stv.fields = st->fields;
        stv.is_class = st->is_class;
        for (const auto& method : st->methods) stv.methods[method->name] = method;
        env_->define(st->name, Value(std::move(stv)), false);
        return;
    }

    if (auto ifs = std::dynamic_pointer_cast<IfStmt>(stmt)) {
        for (const auto& br : ifs->branches) {
            if (eval_expr(br.condition).is_truthy()) {
                exec_block(br.body, std::make_shared<Environment>(env_));
                return;
            }
        }
        if (ifs->else_body) {
            exec_block(ifs->else_body, std::make_shared<Environment>(env_));
        }
        return;
    }

    if (auto ws = std::dynamic_pointer_cast<WhileStmt>(stmt)) {
        while (eval_expr(ws->condition).is_truthy()) {
            try {
                exec_block(ws->body, std::make_shared<Environment>(env_));
            } catch (const ContinueSignal&) {
                continue;
            } catch (const BreakSignal&) {
                break;
            }
        }
        return;
    }

    if (auto fs = std::dynamic_pointer_cast<ForStmt>(stmt)) {
        Value iterable = eval_expr(fs->iterable);
        if (std::holds_alternative<RangeVal>(iterable.data)) {
            auto r = std::get<RangeVal>(iterable.data);
            for (int64_t i = r.start; i < r.end; ++i) {
                consume_step(fs->loc);
                auto loop_env = std::make_shared<Environment>(env_);
                loop_env->define(fs->var_name, Value(i), false);
                try {
                    exec_block(fs->body, loop_env);
                } catch (const ContinueSignal&) {
                    continue;
                } catch (const BreakSignal&) {
                    break;
                }
            }
            return;
        }
        if (std::holds_alternative<ListPtr>(iterable.data)) {
            auto vec = *std::get<ListPtr>(iterable.data);
            for (const auto& item : vec) {
                auto loop_env = std::make_shared<Environment>(env_);
                loop_env->define(fs->var_name, item, false);
                try {
                    exec_block(fs->body, loop_env);
                } catch (const ContinueSignal&) {
                    continue;
                } catch (const BreakSignal&) {
                    break;
                }
            }
            return;
        }
        throw PnhRuntimeError("PNH-E307", fs->loc,
                              "Type '" + iterable.type_name() + "' is not iterable.",
                              "Iterate over a range (0..10) or a list.");
    }

    if (auto rs = std::dynamic_pointer_cast<ReturnStmt>(stmt)) {
        Value v = rs->value ? eval_expr(rs->value) : Value();
        throw ReturnSignal{std::move(v)};
    }

    if (std::dynamic_pointer_cast<BreakStmt>(stmt)) {
        throw BreakSignal{};
    }

    if (std::dynamic_pointer_cast<ContinueStmt>(stmt)) {
        throw ContinueSignal{};
    }

    if (auto tc = std::dynamic_pointer_cast<TryCatchStmt>(stmt)) {
        try {
            exec_block(tc->try_body, std::make_shared<Environment>(env_));
        } catch (const PnhRuntimeError& err) {
            auto catch_env = std::make_shared<Environment>(env_);
            catch_env->define(tc->catch_var, Value(std::string(err.what())), false);
            exec_block(tc->catch_body, catch_env);
        } catch (const std::runtime_error& err) {
            auto catch_env = std::make_shared<Environment>(env_);
            catch_env->define(tc->catch_var, Value(std::string(err.what())), false);
            exec_block(tc->catch_body, catch_env);
        }
        return;
    }

    if (auto us = std::dynamic_pointer_cast<UseStmt>(stmt)) {
        if (!register_builtin_module(us->module_path, globals_, us->loc)) {
            throw PnhRuntimeError("PNH-E320", us->loc,
                                  "Unknown module '" + us->module_path + "'.",
                                  "Available builtin modules include machine, tensor, color, image, web, fs, memory, math, stats, text, and collections.");
        }
        return;
    }

    if (auto reg = std::dynamic_pointer_cast<RegionStmt>(stmt)) {
        exec_block(reg->body, std::make_shared<Environment>(env_));
        return;
    }
}

Value Interpreter::eval_expr(const ExprPtr& expr) {
    if (!expr) return Value();
    consume_step(expr->loc);

    if (auto e = std::dynamic_pointer_cast<IntLitExpr>(expr)) return Value(e->value);
    if (auto e = std::dynamic_pointer_cast<FloatLitExpr>(expr)) return Value(e->value);
    if (auto e = std::dynamic_pointer_cast<BoolLitExpr>(expr)) return Value(e->value);
    if (auto e = std::dynamic_pointer_cast<StringLitExpr>(expr)) return Value(e->value);
    if (std::dynamic_pointer_cast<NoneLitExpr>(expr)) return Value();
    if (auto e = std::dynamic_pointer_cast<VarExpr>(expr)) return env_->get(e->name, e->loc);

    if (auto e = std::dynamic_pointer_cast<InterpStringExpr>(expr)) {
        std::string out = e->parts[0];
        for (size_t i = 0; i < e->exprs.size(); ++i) {
            out += eval_expr(e->exprs[i]).to_string();
            out += e->parts[i + 1];
        }
        return Value(std::move(out));
    }

    if (auto e = std::dynamic_pointer_cast<ListExpr>(expr)) {
        if (e->elements.size() > kCollectionItemLimit)
            throw PnhRuntimeError("PNH-E323", e->loc, "Collection item limit exceeded (1,000,000 items).");
        auto vec = std::make_shared<std::vector<Value>>();
        vec->reserve(e->elements.size());
        for (const auto& el : e->elements) vec->push_back(eval_expr(el));
        return Value(std::move(vec));
    }

    if (auto e = std::dynamic_pointer_cast<MapExpr>(expr)) {
        if (e->entries.size() > kCollectionItemLimit)
            throw PnhRuntimeError("PNH-E323", e->loc, "Collection item limit exceeded (1,000,000 items).");
        auto mp = std::make_shared<std::unordered_map<std::string, Value>>();
        mp->reserve(e->entries.size());
        for (const auto& [k, v] : e->entries) {
            (*mp)[eval_expr(k).to_string()] = eval_expr(v);
        }
        return Value(std::move(mp));
    }

    if (auto e = std::dynamic_pointer_cast<RangeExpr>(expr)) {
        Value s = eval_expr(e->start);
        Value en = eval_expr(e->end);
        if (!s.is_int() || !en.is_int()) {
            throw PnhRuntimeError("PNH-E308", e->loc, "Range bounds must be integers.");
        }
        return Value(RangeVal{std::get<int64_t>(s.data), std::get<int64_t>(en.data)});
    }

    if (auto e = std::dynamic_pointer_cast<UnaryExpr>(expr)) {
        Value v = eval_expr(e->operand);
        if (e->op == "not") return Value(!v.is_truthy());
        if (e->op == "-") {
        if (v.is_int()) {
            int64_t result = 0;
            if (!checked_neg_int64(std::get<int64_t>(v.data), result))
                throw PnhRuntimeError("PNH-E317", e->loc, "Integer overflow in unary negation.");
            return Value(result);
        }
            return Value(-as_double(v, e->loc));
        }
        throw PnhRuntimeError("PNH-E309", e->loc, "Unknown unary operator '" + e->op + "'.");
    }

    if (auto e = std::dynamic_pointer_cast<BinaryExpr>(expr)) {
        if (e->op == "and") {
            Value l = eval_expr(e->left);
            return l.is_truthy() ? Value(eval_expr(e->right).is_truthy()) : Value(false);
        }
        if (e->op == "or") {
            Value l = eval_expr(e->left);
            return l.is_truthy() ? Value(true) : Value(eval_expr(e->right).is_truthy());
        }
        Value l = eval_expr(e->left);
        Value r = eval_expr(e->right);
        return apply_binary(e->op, l, r, e->loc);
    }

    if (auto e = std::dynamic_pointer_cast<AssignExpr>(expr)) {
        Value val = eval_expr(e->value);
        if (auto v = std::dynamic_pointer_cast<VarExpr>(e->target)) {
            env_->assign(v->name, val, e->loc);
            return val;
        }
        if (auto idx = std::dynamic_pointer_cast<IndexExpr>(e->target)) {
            Value container = eval_expr(idx->target);
            Value key = eval_expr(idx->index);
            if (std::holds_alternative<ListPtr>(container.data) && key.is_int()) {
                auto& vec = *std::get<ListPtr>(container.data);
                int64_t i = std::get<int64_t>(key.data);
                if (i < 0 || static_cast<size_t>(i) >= vec.size()) {
                    throw PnhRuntimeError("PNH-E310", e->loc, "List index out of bounds.");
                }
                vec[static_cast<size_t>(i)] = val;
                return val;
            }
            if (std::holds_alternative<MapPtr>(container.data)) {
                auto& map = *std::get<MapPtr>(container.data);
                const std::string map_key = key.to_string();
                if (!map.contains(map_key) && map.size() >= kCollectionItemLimit)
                    throw PnhRuntimeError("PNH-E323", e->loc, "Collection item limit exceeded (1,000,000 items).");
                map[map_key] = val;
                return val;
            }
        }
        if (auto mem = std::dynamic_pointer_cast<MemberExpr>(e->target)) {
            Value obj = eval_expr(mem->target);
            if (std::holds_alternative<std::shared_ptr<StructInstanceVal>>(obj.data)) {
                std::get<std::shared_ptr<StructInstanceVal>>(obj.data)->fields[mem->member] = val;
                return val;
            }
        }
        throw PnhRuntimeError("PNH-E311", e->loc, "Invalid assignment target.");
    }

    if (auto e = std::dynamic_pointer_cast<CompoundAssignExpr>(expr)) {
        std::string bin_op = e->op.substr(0, 1);
        if (auto v = std::dynamic_pointer_cast<VarExpr>(e->target)) {
            Value cur = env_->get(v->name, e->loc);
            Value rhs = eval_expr(e->value);
            Value res = apply_binary(bin_op, cur, rhs, e->loc);
            env_->assign(v->name, res, e->loc);
            return res;
        }
        if (auto mem = std::dynamic_pointer_cast<MemberExpr>(e->target)) {
            Value obj = eval_expr(mem->target);
            if (std::holds_alternative<std::shared_ptr<StructInstanceVal>>(obj.data)) {
                auto inst = std::get<std::shared_ptr<StructInstanceVal>>(obj.data);
                auto field = inst->fields.find(mem->member);
                if (field != inst->fields.end()) {
                    Value res = apply_binary(bin_op, field->second, eval_expr(e->value), e->loc);
                    field->second = res;
                    return res;
                }
            }
        }
        throw PnhRuntimeError("PNH-E311", e->loc, "Compound assignment requires a variable or object field.");
    }

    if (auto e = std::dynamic_pointer_cast<CallExpr>(expr)) {
        Value callee = eval_expr(e->callee);
        std::vector<Value> args;
        args.reserve(e->args.size());
        for (const auto& a : e->args) args.push_back(eval_expr(a));
        return call_value(callee, args, e->loc);
    }

    if (auto e = std::dynamic_pointer_cast<IndexExpr>(expr)) {
        Value target = eval_expr(e->target);
        Value key = eval_expr(e->index);
        if (std::holds_alternative<ListPtr>(target.data) && key.is_int()) {
            const auto& vec = *std::get<ListPtr>(target.data);
            int64_t i = std::get<int64_t>(key.data);
            if (i < 0 || static_cast<size_t>(i) >= vec.size()) {
                throw PnhRuntimeError("PNH-E310", e->loc, "List index out of bounds.");
            }
            return vec[static_cast<size_t>(i)];
        }
        if (std::holds_alternative<MapPtr>(target.data)) {
            const auto& mp = *std::get<MapPtr>(target.data);
            auto it = mp.find(key.to_string());
            if (it == mp.end()) throw PnhRuntimeError("PNH-E312", e->loc, "Key not found in map.");
            return it->second;
        }
        if (target.is_string() && key.is_int()) {
            const auto& s = std::get<std::string>(target.data);
            int64_t i = std::get<int64_t>(key.data);
            if (i < 0 || static_cast<size_t>(i) >= s.size()) {
                throw PnhRuntimeError("PNH-E310", e->loc, "String index out of bounds.");
            }
            return Value(std::string(1, s[static_cast<size_t>(i)]));
        }
        throw PnhRuntimeError("PNH-E313", e->loc, "Indexing is not supported on '" + target.type_name() + "'.");
    }

    if (auto e = std::dynamic_pointer_cast<MemberExpr>(expr)) {
        Value target = eval_expr(e->target);
        if (std::holds_alternative<std::shared_ptr<StructInstanceVal>>(target.data)) {
            auto inst = std::get<std::shared_ptr<StructInstanceVal>>(target.data);
            auto field = inst->fields.find(e->member);
            if (field != inst->fields.end()) return field->second;
            auto method = inst->methods.find(e->member);
            if (method != inst->methods.end()) return Value(FunctionVal{method->second, globals_, inst});
            throw PnhRuntimeError("PNH-E314", e->loc,
                                  "Type '" + inst->type_name + "' has no field or method '" + e->member + "'.");
        }
        if (std::holds_alternative<MapPtr>(target.data)) {
            const auto& mp = *std::get<MapPtr>(target.data);
            auto it = mp.find(e->member);
            if (it != mp.end()) return it->second;
            throw PnhRuntimeError("PNH-E314", e->loc,
                                  "Module/Map has no member '" + e->member + "'.");
        }
        throw PnhRuntimeError("PNH-E314", e->loc,
                              "Cannot access member '" + e->member + "' on '" + target.type_name() + "'.");
    }

    return Value();
}

Value Interpreter::call_value(const Value& callee, const std::vector<Value>& args, const SourceLocation& loc) {
    if (std::holds_alternative<NativeFn>(callee.data)) {
        try {
            return std::get<NativeFn>(callee.data)(args, loc);
        } catch (const PnhRuntimeError&) {
            throw;
        } catch (const std::exception& err) {
            throw PnhRuntimeError("PNH-E321", loc, err.what());
        }
    }
    if (std::holds_alternative<FunctionVal>(callee.data)) {
        const auto& fn = std::get<FunctionVal>(callee.data);
        std::vector<Value> actual_args = args;
        if (fn.bound_self) actual_args.insert(actual_args.begin(), Value(fn.bound_self));
        if (actual_args.size() != fn.decl->params.size()) {
            throw PnhRuntimeError("PNH-E315", loc,
                                  "Function '" + fn.decl->name + "' expects " +
                                  std::to_string(fn.decl->params.size()) + " argument(s), got " +
                                  std::to_string(actual_args.size()) + ".");
        }
        auto fn_env = std::make_shared<Environment>(fn.closure);
        for (size_t i = 0; i < actual_args.size(); ++i) {
            fn_env->define(fn.decl->params[i].name, actual_args[i], false);
        }
        try {
            exec_block(fn.decl->body, fn_env);
        } catch (const ReturnSignal& ret) {
            return ret.value;
        }
        return Value();
    }
    if (std::holds_alternative<StructTypeVal>(callee.data)) {
        const auto& st = std::get<StructTypeVal>(callee.data);
        if (args.size() != st.fields.size()) {
            throw PnhRuntimeError("PNH-E315", loc,
                                  (st.is_class ? "Class '" : "Struct '") + st.name + "' expects " +
                                  std::to_string(st.fields.size()) + " field value(s), got " +
                                  std::to_string(args.size()) + ".");
        }
        auto inst = std::make_shared<StructInstanceVal>();
        inst->type_name = st.name;
        inst->methods = st.methods;
        inst->is_class = st.is_class;
        for (size_t i = 0; i < st.fields.size(); ++i) {
            inst->fields[st.fields[i].name] = args[i];
        }
        return Value(std::move(inst));
    }
    throw PnhRuntimeError("PNH-E316", loc, "Value of type '" + callee.type_name() + "' is not callable.");
}
Value Interpreter::apply_binary(const std::string& op, const Value& l, const Value& r, const SourceLocation& loc) {
    if (op == "==") return Value(values_equal(l, r));
    if (op == "!=") return Value(!values_equal(l, r));

    if (op == "+" && l.is_string() && r.is_string()) {
        return Value(std::get<std::string>(l.data) + std::get<std::string>(r.data));
    }

    if (std::holds_alternative<TensorPtr>(l.data) && std::holds_alternative<TensorPtr>(r.data)) {
        const auto& a = *std::get<TensorPtr>(l.data);
        const auto& b = *std::get<TensorPtr>(r.data);
        if (op == "@") {
            if (a.cols != b.rows) {
                throw PnhRuntimeError("PNH-E319", loc,
                                      "Tensor matmul shape mismatch: (" + std::to_string(a.rows) + "x" +
                                      std::to_string(a.cols) + ") @ (" + std::to_string(b.rows) + "x" +
                                      std::to_string(b.cols) + ").");
            }
            auto out = std::make_shared<TensorVal>();
            out->rows = a.rows;
            out->cols = b.cols;
            out->data.assign(static_cast<size_t>(out->rows * out->cols), 0.0);
            for (int64_t i = 0; i < a.rows; ++i) {
                for (int64_t k = 0; k < a.cols; ++k) {
                    double aik = a.data[static_cast<size_t>(i * a.cols + k)];
                    for (int64_t j = 0; j < b.cols; ++j) {
                        out->data[static_cast<size_t>(i * b.cols + j)] +=
                            aik * b.data[static_cast<size_t>(k * b.cols + j)];
                    }
                }
            }
            return Value(std::move(out));
        }
        if (op == "+" && ((a.rows == b.rows && a.cols == b.cols) ||
                           (b.rows == 1 && b.cols == a.cols))) {
            auto out = std::make_shared<TensorVal>(a);
            const bool broadcast_row = b.rows == 1 && b.cols == a.cols && a.rows != 1;
            for (size_t i = 0; i < out->data.size(); ++i)
                out->data[i] += b.data[broadcast_row ? i % static_cast<size_t>(a.cols) : i];
            return Value(std::move(out));
        }
    }

    if (op == "+" && std::holds_alternative<TensorPtr>(l.data) && (r.is_int() || r.is_float())) {
        const auto& a = *std::get<TensorPtr>(l.data);
        double s = as_double(r, loc);
        auto out = std::make_shared<TensorVal>(a);
        for (double& x : out->data) x += s;
        return Value(std::move(out));
    }

    if (l.is_int() && r.is_int()) {
        int64_t a = std::get<int64_t>(l.data);
        int64_t b = std::get<int64_t>(r.data);
        int64_t result = 0;
        if (op == "+") {
            if (!checked_add_int64(a, b, result)) throw PnhRuntimeError("PNH-E317", loc, "Integer overflow in addition.");
            return Value(result);
        }
        if (op == "-") {
            if (!checked_sub_int64(a, b, result)) throw PnhRuntimeError("PNH-E317", loc, "Integer overflow in subtraction.");
            return Value(result);
        }
        if (op == "*") {
            if (!checked_mul_int64(a, b, result)) throw PnhRuntimeError("PNH-E317", loc, "Integer overflow in multiplication.");
            return Value(result);
        }
        if (op == "/") {
            if (b == 0) throw PnhRuntimeError("PNH-E317", loc, "Division by zero.");
            if (!checked_div_int64(a, b, result)) throw PnhRuntimeError("PNH-E317", loc, "Integer overflow in division.");
            return Value(result);
        }
        if (op == "%") {
            if (b == 0) throw PnhRuntimeError("PNH-E317", loc, "Modulo by zero.");
            if (!checked_mod_int64(a, b, result)) throw PnhRuntimeError("PNH-E317", loc, "Integer overflow in modulo.");
            return Value(result);
        }
        if (op == "<") return Value(a < b);
        if (op == "<=") return Value(a <= b);
        if (op == ">") return Value(a > b);
        if (op == ">=") return Value(a >= b);
    }

    if ((l.is_int() || l.is_float()) && (r.is_int() || r.is_float())) {
        double a = as_double(l, loc);
        double b = as_double(r, loc);
        if (op == "+") return Value(a + b);
        if (op == "-") return Value(a - b);
        if (op == "*") return Value(a * b);
        if (op == "/") {
            if (b == 0.0) throw PnhRuntimeError("PNH-E317", loc, "Division by zero.");
            return Value(a / b);
        }
        if (op == "<") return Value(a < b);
        if (op == "<=") return Value(a <= b);
        if (op == ">") return Value(a > b);
        if (op == ">=") return Value(a >= b);
    }

    if (l.is_string() && r.is_string()) {
        const auto& a = std::get<std::string>(l.data);
        const auto& b = std::get<std::string>(r.data);
        if (op == "<") return Value(a < b);
        if (op == "<=") return Value(a <= b);
        if (op == ">") return Value(a > b);
        if (op == ">=") return Value(a >= b);
    }

    throw PnhRuntimeError("PNH-E318", loc,
                          "Operator '" + op + "' is not supported between '" +
                          l.type_name() + "' and '" + r.type_name() + "'.");
}

} // namespace pnh

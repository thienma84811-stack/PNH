#pragma once

#include "../parser/ast.hpp"
#include "../common/diagnostic.hpp"
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace pnh {

struct Value;
struct Environment;

struct RangeVal {
    int64_t start = 0;
    int64_t end = 0;
};

struct StructInstanceVal;

struct FunctionVal {
    std::shared_ptr<FuncDeclStmt> decl;
    std::shared_ptr<Environment> closure;
    std::shared_ptr<StructInstanceVal> bound_self;
};

struct StructTypeVal {
    std::string name;
    std::vector<StructField> fields;
    std::unordered_map<std::string, std::shared_ptr<FuncDeclStmt>> methods;
    bool is_class = false;
};

struct StructInstanceVal {
    std::string type_name;
    std::unordered_map<std::string, Value> fields;
    std::unordered_map<std::string, std::shared_ptr<FuncDeclStmt>> methods;
    bool is_class = false;
};

struct PointerVal {
    std::shared_ptr<Value> value;
};
struct TensorVal {
    int64_t rows = 0;
    int64_t cols = 0;
    std::vector<double> data;
};
struct ImageVal {
    int64_t width = 0;
    int64_t height = 0;
    std::vector<std::array<uint8_t, 3>> pixels;
};

using ListPtr = std::shared_ptr<std::vector<Value>>;
using MapPtr = std::shared_ptr<std::unordered_map<std::string, Value>>;
using TensorPtr = std::shared_ptr<TensorVal>;
using ImagePtr = std::shared_ptr<ImageVal>;
using NativeFn = std::function<Value(const std::vector<Value>&, const SourceLocation&)>;

struct Value {
    using Variant = std::variant<
        std::monostate,
        bool,
        int64_t,
        double,
        std::string,
        ListPtr,
        MapPtr,
        TensorPtr,
        ImagePtr,
        RangeVal,
        FunctionVal,
        StructTypeVal,
        std::shared_ptr<StructInstanceVal>,
        std::shared_ptr<PointerVal>,
        NativeFn
    >;

    Variant data;

    Value() : data(std::monostate{}) {}
    Value(bool b) : data(b) {}
    Value(int64_t i) : data(i) {}
    Value(double d) : data(d) {}
    Value(std::string s) : data(std::move(s)) {}
    Value(ListPtr l) : data(std::move(l)) {}
    Value(MapPtr m) : data(std::move(m)) {}
    Value(TensorPtr t) : data(std::move(t)) {}
    Value(ImagePtr i) : data(std::move(i)) {}
    Value(RangeVal r) : data(r) {}
    Value(FunctionVal f) : data(std::move(f)) {}
    Value(StructTypeVal st) : data(std::move(st)) {}
    Value(std::shared_ptr<StructInstanceVal> si) : data(std::move(si)) {}
    Value(std::shared_ptr<PointerVal> p) : data(std::move(p)) {}
    Value(NativeFn nf) : data(std::move(nf)) {}

    bool is_none() const { return std::holds_alternative<std::monostate>(data); }
    bool is_bool() const { return std::holds_alternative<bool>(data); }
    bool is_int() const { return std::holds_alternative<int64_t>(data); }
    bool is_float() const { return std::holds_alternative<double>(data); }
    bool is_string() const { return std::holds_alternative<std::string>(data); }

    bool is_truthy() const;
    std::string type_name() const;
    std::string to_string() const;
};

class Environment : public std::enable_shared_from_this<Environment> {
public:
    explicit Environment(std::shared_ptr<Environment> parent = nullptr)
        : parent_(std::move(parent)) {}

    void define(const std::string& name, Value val, bool is_mutable);
    Value get(const std::string& name, const SourceLocation& loc) const;
    void assign(const std::string& name, Value val, const SourceLocation& loc);
    bool exists_in_current(const std::string& name) const;

private:
    struct Entry {
        Value value;
        bool is_mutable = false;
    };
    std::shared_ptr<Environment> parent_;
    std::unordered_map<std::string, Entry> values_;
};

class Interpreter {
public:
    explicit Interpreter(DiagnosticEngine& diag);
    bool execute(const Program& program);
    Value eval_repl_stmt(const StmtPtr& stmt);
    std::shared_ptr<Environment> global_env() const { return globals_; }

private:
    DiagnosticEngine& diag_;
    std::shared_ptr<Environment> globals_;
    std::shared_ptr<Environment> env_;
    uint64_t executed_steps_ = 0;
    static constexpr uint64_t kStepLimit = 10000000;
    static constexpr size_t kCollectionItemLimit = 1000000;
    void consume_step(const SourceLocation& loc);

    void register_builtins();
    void exec_stmt(const StmtPtr& stmt);
    void exec_block(const std::shared_ptr<BlockStmt>& block, std::shared_ptr<Environment> block_env);
    Value eval_expr(const ExprPtr& expr);
    Value call_value(const Value& callee, const std::vector<Value>& args, const SourceLocation& loc);
    Value apply_binary(const std::string& op, const Value& l, const Value& r, const SourceLocation& loc);
};

} // namespace pnh

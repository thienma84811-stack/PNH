#pragma once

#include "../common/diagnostic.hpp"
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pnh {

struct Expr {
    SourceLocation loc;
    virtual ~Expr() = default;
};

struct Stmt {
    SourceLocation loc;
    virtual ~Stmt() = default;
};

using ExprPtr = std::shared_ptr<Expr>;
using StmtPtr = std::shared_ptr<Stmt>;

struct IntLitExpr : Expr {
    int64_t value;
    IntLitExpr(SourceLocation l, int64_t v) : value(v) { loc = std::move(l); }
};

struct FloatLitExpr : Expr {
    double value;
    FloatLitExpr(SourceLocation l, double v) : value(v) { loc = std::move(l); }
};

struct BoolLitExpr : Expr {
    bool value;
    BoolLitExpr(SourceLocation l, bool v) : value(v) { loc = std::move(l); }
};

struct StringLitExpr : Expr {
    std::string value;
    StringLitExpr(SourceLocation l, std::string v) : value(std::move(v)) { loc = std::move(l); }
};

struct NoneLitExpr : Expr {
    explicit NoneLitExpr(SourceLocation l) { loc = std::move(l); }
};

struct VarExpr : Expr {
    std::string name;
    VarExpr(SourceLocation l, std::string n) : name(std::move(n)) { loc = std::move(l); }
};

struct InterpStringExpr : Expr {
    std::vector<std::string> parts; // size = exprs.size() + 1
    std::vector<ExprPtr> exprs;
    InterpStringExpr(SourceLocation l, std::vector<std::string> p, std::vector<ExprPtr> e)
        : parts(std::move(p)), exprs(std::move(e)) { loc = std::move(l); }
};

struct ListExpr : Expr {
    std::vector<ExprPtr> elements;
    ListExpr(SourceLocation l, std::vector<ExprPtr> el) : elements(std::move(el)) { loc = std::move(l); }
};

struct MapExpr : Expr {
    std::vector<std::pair<ExprPtr, ExprPtr>> entries;
    MapExpr(SourceLocation l, std::vector<std::pair<ExprPtr, ExprPtr>> e)
        : entries(std::move(e)) { loc = std::move(l); }
};

struct RangeExpr : Expr {
    ExprPtr start;
    ExprPtr end;
    RangeExpr(SourceLocation l, ExprPtr s, ExprPtr e)
        : start(std::move(s)), end(std::move(e)) { loc = std::move(l); }
};

struct UnaryExpr : Expr {
    std::string op;
    ExprPtr operand;
    UnaryExpr(SourceLocation l, std::string o, ExprPtr e)
        : op(std::move(o)), operand(std::move(e)) { loc = std::move(l); }
};

struct BinaryExpr : Expr {
    std::string op;
    ExprPtr left;
    ExprPtr right;
    BinaryExpr(SourceLocation l, std::string o, ExprPtr lhs, ExprPtr rhs)
        : op(std::move(o)), left(std::move(lhs)), right(std::move(rhs)) { loc = std::move(l); }
};

struct CallExpr : Expr {
    ExprPtr callee;
    std::vector<ExprPtr> args;
    CallExpr(SourceLocation l, ExprPtr c, std::vector<ExprPtr> a)
        : callee(std::move(c)), args(std::move(a)) { loc = std::move(l); }
};

struct IndexExpr : Expr {
    ExprPtr target;
    ExprPtr index;
    IndexExpr(SourceLocation l, ExprPtr t, ExprPtr idx)
        : target(std::move(t)), index(std::move(idx)) { loc = std::move(l); }
};

struct MemberExpr : Expr {
    ExprPtr target;
    std::string member;
    MemberExpr(SourceLocation l, ExprPtr t, std::string m)
        : target(std::move(t)), member(std::move(m)) { loc = std::move(l); }
};

struct AssignExpr : Expr {
    ExprPtr target;
    ExprPtr value;
    AssignExpr(SourceLocation l, ExprPtr t, ExprPtr v)
        : target(std::move(t)), value(std::move(v)) { loc = std::move(l); }
};

struct CompoundAssignExpr : Expr {
    std::string op; // "+=", "-=", "*=", "/="
    ExprPtr target;
    ExprPtr value;
    CompoundAssignExpr(SourceLocation l, std::string o, ExprPtr t, ExprPtr v)
        : op(std::move(o)), target(std::move(t)), value(std::move(v)) { loc = std::move(l); }
};

// Statements
struct ExprStmt : Stmt {
    ExprPtr expr;
    ExprStmt(SourceLocation l, ExprPtr e) : expr(std::move(e)) { loc = std::move(l); }
};

struct LetStmt : Stmt {
    bool is_mutable = false;
    std::string name;
    std::optional<std::string> type_annotation;
    ExprPtr initializer;
    LetStmt(SourceLocation l, bool mut, std::string n,
            std::optional<std::string> ty, ExprPtr init)
        : is_mutable(mut), name(std::move(n)),
          type_annotation(std::move(ty)), initializer(std::move(init)) {
        loc = std::move(l);
    }
};

struct BlockStmt : Stmt {
    std::vector<StmtPtr> statements;
    BlockStmt(SourceLocation l, std::vector<StmtPtr> stmts)
        : statements(std::move(stmts)) { loc = std::move(l); }
};

struct IfBranch {
    ExprPtr condition;
    std::shared_ptr<BlockStmt> body;
};

struct IfStmt : Stmt {
    std::vector<IfBranch> branches;
    std::shared_ptr<BlockStmt> else_body;
    IfStmt(SourceLocation l, std::vector<IfBranch> b, std::shared_ptr<BlockStmt> e)
        : branches(std::move(b)), else_body(std::move(e)) { loc = std::move(l); }
};

struct WhileStmt : Stmt {
    ExprPtr condition;
    std::shared_ptr<BlockStmt> body;
    WhileStmt(SourceLocation l, ExprPtr c, std::shared_ptr<BlockStmt> b)
        : condition(std::move(c)), body(std::move(b)) { loc = std::move(l); }
};

struct ForStmt : Stmt {
    std::string var_name;
    ExprPtr iterable;
    std::shared_ptr<BlockStmt> body;
    ForStmt(SourceLocation l, std::string v, ExprPtr it, std::shared_ptr<BlockStmt> b)
        : var_name(std::move(v)), iterable(std::move(it)), body(std::move(b)) { loc = std::move(l); }
};

struct ReturnStmt : Stmt {
    ExprPtr value; // nullptr for bare return
    ReturnStmt(SourceLocation l, ExprPtr v) : value(std::move(v)) { loc = std::move(l); }
};

struct BreakStmt : Stmt {
    explicit BreakStmt(SourceLocation l) { loc = std::move(l); }
};

struct ContinueStmt : Stmt {
    explicit ContinueStmt(SourceLocation l) { loc = std::move(l); }
};

struct Param {
    std::string name;
    std::optional<std::string> type_name;
};

struct FuncDeclStmt : Stmt {
    std::string name;
    std::vector<Param> params;
    std::optional<std::string> return_type;
    std::shared_ptr<BlockStmt> body;
    bool is_async = false;
    bool is_fast = false;
    FuncDeclStmt(SourceLocation l, std::string n, std::vector<Param> p,
                 std::optional<std::string> ret, std::shared_ptr<BlockStmt> b,
                 bool async_fn, bool fast_fn = false)
        : name(std::move(n)), params(std::move(p)), return_type(std::move(ret)),
          body(std::move(b)), is_async(async_fn), is_fast(fast_fn) { loc = std::move(l); }
};

struct UseStmt : Stmt {
    std::string module_path;
    UseStmt(SourceLocation l, std::string path) : module_path(std::move(path)) { loc = std::move(l); }
};

struct RegionStmt : Stmt {
    std::string name;
    std::shared_ptr<BlockStmt> body;
    RegionStmt(SourceLocation l, std::string n, std::shared_ptr<BlockStmt> b)
        : name(std::move(n)), body(std::move(b)) { loc = std::move(l); }
};

struct StructField {
    std::string name;
    std::string type_name;
};

struct StructDeclStmt : Stmt {
    std::string name;
    std::vector<StructField> fields;
    std::vector<std::shared_ptr<FuncDeclStmt>> methods;
    bool is_class = false;
    StructDeclStmt(SourceLocation l, std::string n, std::vector<StructField> f,
                   std::vector<std::shared_ptr<FuncDeclStmt>> m = {}, bool cls = false)
        : name(std::move(n)), fields(std::move(f)), methods(std::move(m)), is_class(cls) {
        loc = std::move(l);
    }
};

struct TryCatchStmt : Stmt {
    std::shared_ptr<BlockStmt> try_body;
    std::string catch_var;
    std::shared_ptr<BlockStmt> catch_body;
    TryCatchStmt(SourceLocation l, std::shared_ptr<BlockStmt> tb,
                 std::string cv, std::shared_ptr<BlockStmt> cb)
        : try_body(std::move(tb)), catch_var(std::move(cv)), catch_body(std::move(cb)) {
        loc = std::move(l);
    }
};

struct Program {
    std::vector<StmtPtr> statements;
};

} // namespace pnh

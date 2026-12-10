#pragma once

#include "../parser/ast.hpp"
#include "../common/diagnostic.hpp"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace pnh {

struct SymbolInfo {
    std::string type_name;
    bool is_mutable = false;
    bool is_function = false;
    std::vector<std::string> param_types;
    std::string return_type;
    bool has_signature = false;
};

class TypeChecker {
public:
    explicit TypeChecker(DiagnosticEngine& diag);
    void check(const Program& program);

private:
    DiagnosticEngine& diag_;
    std::vector<std::unordered_map<std::string, SymbolInfo>> scopes_;
    std::unordered_map<std::string, std::vector<StructField>> structs_;
    std::optional<std::string> current_return_type_;
    int loop_depth_ = 0;
    bool checking_class_method_ = false;

    void push_scope();
    void pop_scope();
    void define(const std::string& name, SymbolInfo info);
    SymbolInfo* lookup(const std::string& name);

    void check_stmt(const StmtPtr& stmt);
    void check_block(const std::shared_ptr<BlockStmt>& block, bool new_scope = true);
    std::string infer_expr(const ExprPtr& expr);
    bool types_compatible(const std::string& expected, const std::string& actual) const;
    bool is_numeric(const std::string& t) const;
};

} // namespace pnh

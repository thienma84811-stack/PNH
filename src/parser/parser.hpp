#pragma once

#include "ast.hpp"
#include "../lexer/token.hpp"
#include "../common/diagnostic.hpp"
#include <vector>

namespace pnh {

class Parser {
public:
    Parser(std::vector<Token> tokens, DiagnosticEngine& diag);
    Program parse();

private:
    std::vector<Token> tokens_;
    DiagnosticEngine& diag_;
    size_t pos_ = 0;
    size_t expression_depth_ = 0;

    const Token& peek(size_t offset = 0) const;
    const Token& previous() const;
    bool is_at_end() const;
    bool check(TokenType type) const;
    bool match(TokenType type);
    const Token& advance();
    bool expect(TokenType type, const std::string& code,
                const std::string& cause, const std::string& fix);
    void skip_newlines();
    void synchronize();

    StmtPtr parse_statement();
    StmtPtr parse_const_stmt();
    StmtPtr parse_binding_stmt(bool is_mutable);
    StmtPtr parse_typed_var_stmt();
    StmtPtr parse_func_decl(bool is_async, bool is_fast = false);
    StmtPtr parse_use_stmt();
    StmtPtr parse_region_stmt();
    StmtPtr parse_struct_decl(bool is_class = false);
    StmtPtr parse_if_stmt();
    StmtPtr parse_while_stmt();
    StmtPtr parse_for_stmt();
    StmtPtr parse_return_stmt();
    StmtPtr parse_try_catch_stmt();
    std::shared_ptr<BlockStmt> parse_block();
    std::string parse_type_name();

    ExprPtr parse_expression();
    ExprPtr parse_assignment();
    ExprPtr parse_or();
    ExprPtr parse_and();
    ExprPtr parse_not();
    ExprPtr parse_comparison();
    ExprPtr parse_range();
    ExprPtr parse_term();
    ExprPtr parse_factor();
    ExprPtr parse_unary();
    ExprPtr parse_postfix();
    ExprPtr parse_primary();
    ExprPtr parse_fstring();
};

} // namespace pnh

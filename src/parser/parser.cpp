#include "parser.hpp"
#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>

namespace pnh {

Parser::Parser(std::vector<Token> tokens, DiagnosticEngine& diag)
    : tokens_(std::move(tokens)), diag_(diag) {}

const Token& Parser::peek(size_t offset) const {
    if (pos_ + offset >= tokens_.size()) return tokens_.back();
    return tokens_[pos_ + offset];
}

const Token& Parser::previous() const {
    if (pos_ == 0) return tokens_.front();
    return tokens_[pos_ - 1];
}

bool Parser::is_at_end() const {
    return peek().type == TokenType::Eof;
}

bool Parser::check(TokenType type) const {
    if (is_at_end()) return type == TokenType::Eof;
    return peek().type == type;
}

bool Parser::match(TokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::advance() {
    if (!is_at_end()) ++pos_;
    return previous();
}

bool Parser::expect(TokenType type, const std::string& code,
                    const std::string& cause, const std::string& fix) {
    if (check(type)) {
        advance();
        return true;
    }
    diag_.report(code, peek().loc, cause + " (found '" + peek().lexeme + "')", fix);
    return false;
}

void Parser::skip_newlines() {
    while (match(TokenType::Newline)) {}
}

void Parser::synchronize() {
    while (!is_at_end()) {
        if (previous().type == TokenType::Newline) return;
        switch (peek().type) {
            case TokenType::KwDef:
            case TokenType::KwConst:
            case TokenType::KwLet:
            case TokenType::KwVar:
            case TokenType::KwIf:
            case TokenType::KwFor:
            case TokenType::KwWhile:
            case TokenType::KwReturn:
            case TokenType::KwStruct:
            case TokenType::KwClass:
            case TokenType::KwTry:
            case TokenType::Dedent:
                return;
            default:
                advance();
        }
    }
}

Program Parser::parse() {
    Program prog;
    skip_newlines();
    while (!is_at_end()) {
        size_t before = pos_;
        StmtPtr stmt = parse_statement();
        if (stmt) {
            prog.statements.push_back(std::move(stmt));
        } else if (pos_ == before) {
            advance();
        }
        skip_newlines();
    }
    return prog;
}

StmtPtr Parser::parse_statement() {
    if (match(TokenType::KwConst)) return parse_const_stmt();
    if (match(TokenType::KwLet)) return parse_binding_stmt(false);
    if (match(TokenType::KwVar)) return parse_binding_stmt(true);
    if (check(TokenType::Identifier) && peek(1).type == TokenType::Colon) {
        return parse_typed_var_stmt();
    }
    if (match(TokenType::KwUse)) return parse_use_stmt();
    if (match(TokenType::KwRegion)) return parse_region_stmt();
    if (match(TokenType::KwFast)) {
        if (match(TokenType::KwDef)) return parse_func_decl(false, true);
        diag_.report("PNH-E010", peek().loc, "Expected 'def' after 'fast'.",
                     "Write 'fast def name(...):'.");
        synchronize();
        return nullptr;
    }
    if (match(TokenType::KwAsync)) {
        if (match(TokenType::KwDef)) return parse_func_decl(true, false);
        diag_.report("PNH-E010", peek().loc, "Expected 'def' after 'async'.",
                     "Write 'async def name(...):'.");
        synchronize();
        return nullptr;
    }
    if (match(TokenType::KwDef)) return parse_func_decl(false, false);
    if (match(TokenType::KwClass)) return parse_struct_decl(true);
    if (match(TokenType::KwStruct)) return parse_struct_decl(false);
    if (match(TokenType::KwIf)) return parse_if_stmt();
    if (match(TokenType::KwWhile)) return parse_while_stmt();
    if (match(TokenType::KwFor)) return parse_for_stmt();
    if (match(TokenType::KwReturn)) return parse_return_stmt();
    if (match(TokenType::KwBreak)) {
        SourceLocation loc = previous().loc;
        match(TokenType::Newline);
        return std::make_shared<BreakStmt>(loc);
    }
    if (match(TokenType::KwContinue)) {
        SourceLocation loc = previous().loc;
        match(TokenType::Newline);
        return std::make_shared<ContinueStmt>(loc);
    }
    if (match(TokenType::KwTry)) return parse_try_catch_stmt();

    SourceLocation loc = peek().loc;
    ExprPtr expr = parse_expression();
    if (!expr) {
        synchronize();
        return nullptr;
    }
    if (!check(TokenType::Newline) && !check(TokenType::Eof) && !check(TokenType::Dedent)) {
        diag_.report("PNH-E011", peek().loc,
                     "Expected end of line after statement.",
                     "Place each statement on its own line.");
        synchronize();
    } else {
        match(TokenType::Newline);
    }
    return std::make_shared<ExprStmt>(loc, std::move(expr));
}

std::string Parser::parse_type_name() {
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E012", peek().loc, "Expected type name.",
                     "Provide a type such as 'int', 'float', 'str', or 'bool'.");
        return "any";
    }
    std::string name = advance().lexeme;
    if (match(TokenType::Less)) {
        name += "<";
        name += parse_type_name();
        while (match(TokenType::Comma)) {
            name += ", ";
            name += parse_type_name();
        }
        expect(TokenType::Greater, "PNH-E013", "Expected '>' to close generic type.", "Add '>'.");
        name += ">";
    }
    return name;
}

StmtPtr Parser::parse_const_stmt() {
    SourceLocation loc = previous().loc;
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E014", peek().loc, "Expected constant name.",
                     "Write 'const NAME = value'.");
        synchronize();
        return nullptr;
    }
    std::string name = advance().lexeme;

    std::optional<std::string> type_ann;
    if (match(TokenType::Colon)) {
        type_ann = parse_type_name();
    }

    if (!expect(TokenType::Equal, "PNH-E015",
                "Expected '=' in constant declaration.",
                "Initialize the constant with '= value'.")) {
        synchronize();
        return nullptr;
    }

    ExprPtr init = parse_expression();
    match(TokenType::Newline);
    return std::make_shared<LetStmt>(loc, false, std::move(name),
                                     std::move(type_ann), std::move(init));
}

StmtPtr Parser::parse_binding_stmt(bool is_mutable) {
    SourceLocation loc = previous().loc;
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E014", peek().loc,
                     "Expected a variable name after declaration keyword.",
                     is_mutable ? "Write 'var name = value'." : "Write 'let name = value'.");
        synchronize();
        return nullptr;
    }
    std::string name = advance().lexeme;
    std::optional<std::string> type_ann;
    if (match(TokenType::Colon)) type_ann = parse_type_name();
    if (!expect(TokenType::Equal, "PNH-E015",
                "Expected '=' in variable declaration.",
                "Initialize the variable with '= value'.")) {
        synchronize();
        return nullptr;
    }
    ExprPtr init = parse_expression();
    match(TokenType::Newline);
    return std::make_shared<LetStmt>(loc, is_mutable, std::move(name),
                                     std::move(type_ann), std::move(init));
}

StmtPtr Parser::parse_typed_var_stmt() {
    SourceLocation loc = peek().loc;
    std::string name = advance().lexeme;
    advance(); // consume ':'
    std::string type_ann = parse_type_name();

    if (!expect(TokenType::Equal, "PNH-E015",
                "Expected '=' in typed variable declaration.",
                "Initialize the variable with '= value'.")) {
        synchronize();
        return nullptr;
    }

    ExprPtr init = parse_expression();
    match(TokenType::Newline);
    return std::make_shared<LetStmt>(loc, true, std::move(name),
                                     std::make_optional(std::move(type_ann)), std::move(init));
}

StmtPtr Parser::parse_use_stmt() {
    SourceLocation loc = previous().loc;
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E046", peek().loc, "Expected module name after 'use'.",
                     "Write 'use machine', 'use tensor', or 'use web'.");
        synchronize();
        return nullptr;
    }
    std::string path = advance().lexeme;
    while (match(TokenType::Dot)) {
        if (!check(TokenType::Identifier)) break;
        path += "." + advance().lexeme;
    }
    match(TokenType::Newline);
    return std::make_shared<UseStmt>(loc, std::move(path));
}

StmtPtr Parser::parse_region_stmt() {
    SourceLocation loc = previous().loc;
    std::string name = "arena";
    if (check(TokenType::Identifier)) name = advance().lexeme;
    expect(TokenType::Colon, "PNH-E047", "Expected ':' after region name.", "Write 'region fast_mem:'.");
    auto body = parse_block();
    return std::make_shared<RegionStmt>(loc, std::move(name), std::move(body));
}

StmtPtr Parser::parse_func_decl(bool is_async, bool is_fast) {
    SourceLocation loc = previous().loc;
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E016", peek().loc, "Expected function name.",
                     "Write 'def my_func(...):'.");
        synchronize();
        return nullptr;
    }
    std::string name = advance().lexeme;

    if (!expect(TokenType::LParen, "PNH-E017", "Expected '(' after function name.", "Add '('.")) {
        synchronize();
        return nullptr;
    }

    std::vector<Param> params;
    if (!check(TokenType::RParen)) {
        do {
            if (!check(TokenType::Identifier)) {
                diag_.report("PNH-E018", peek().loc, "Expected parameter name.",
                             "Provide a parameter identifier.");
                break;
            }
            Param p;
            p.name = advance().lexeme;
            if (match(TokenType::Colon)) {
                p.type_name = parse_type_name();
            }
            params.push_back(std::move(p));
        } while (match(TokenType::Comma));
    }
    expect(TokenType::RParen, "PNH-E019", "Expected ')' after parameters.", "Add ')'.");

    std::optional<std::string> ret_type;
    if (match(TokenType::KwAs)) {
        ret_type = parse_type_name();
    }

    std::shared_ptr<BlockStmt> body;
    if (match(TokenType::FatArrow)) {
        SourceLocation expr_loc = peek().loc;
        ExprPtr expr = parse_expression();
        match(TokenType::Newline);
        std::vector<StmtPtr> stmts;
        stmts.push_back(std::make_shared<ReturnStmt>(expr_loc, std::move(expr)));
        body = std::make_shared<BlockStmt>(expr_loc, std::move(stmts));
    } else {
        expect(TokenType::Colon, "PNH-E020", "Expected ':' before function body.",
               "Add ':' at the end of the function header.");
        body = parse_block();
    }

    return std::make_shared<FuncDeclStmt>(loc, std::move(name), std::move(params),
                                          std::move(ret_type), std::move(body), is_async, is_fast);
}

StmtPtr Parser::parse_struct_decl(bool is_class) {
    SourceLocation loc = previous().loc;
    const std::string kind = is_class ? "class" : "struct";
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E021", peek().loc, "Expected " + kind + " name.", "Write '" + kind + " Name:'.");
        synchronize();
        return nullptr;
    }
    std::string name = advance().lexeme;
    expect(TokenType::Colon, "PNH-E022", "Expected ':' after " + kind + " name.", "Add ':'.");
    expect(TokenType::Newline, "PNH-E023", "Expected newline after ':'.", "Start members on an indented line.");
    expect(TokenType::Indent, "PNH-E024", "Expected indented " + kind + " body.", "Indent members by 4 spaces.");

    std::vector<StructField> fields;
    std::vector<std::shared_ptr<FuncDeclStmt>> methods;
    while (!check(TokenType::Dedent) && !is_at_end()) {
        skip_newlines();
        if (check(TokenType::Dedent) || is_at_end()) break;
        if (match(TokenType::KwDef)) {
            auto method = std::dynamic_pointer_cast<FuncDeclStmt>(parse_func_decl(false));
            if (method) {
                if (method->params.empty() || method->params.front().name != "self") {
                    diag_.report("PNH-E025", method->loc, "An instance method must declare self as its first parameter.", "Start the parameter list with self.");
                }
                methods.push_back(std::move(method));
            }
            continue;
        }
        if (!check(TokenType::Identifier)) {
            diag_.report("PNH-E025", peek().loc, "Expected a field or method in " + kind + ".",
                         "Declare fields as 'field: type' or methods with 'def name(self):'.");
            synchronize();
            continue;
        }
        StructField f;
        f.name = advance().lexeme;
        expect(TokenType::Colon, "PNH-E026", "Expected ':' after field name.", "Specify field type after ':'.");
        f.type_name = parse_type_name();
        fields.push_back(std::move(f));
        match(TokenType::Newline);
    }
    match(TokenType::Dedent);
    return std::make_shared<StructDeclStmt>(loc, std::move(name), std::move(fields), std::move(methods), is_class);
}
std::shared_ptr<BlockStmt> Parser::parse_block() {
    SourceLocation loc = peek().loc;
    expect(TokenType::Newline, "PNH-E027", "Expected newline before block.",
           "Put the block body on the next line.");
    expect(TokenType::Indent, "PNH-E028", "Expected indented block.",
           "Indent the block body with 4 spaces.");

    std::vector<StmtPtr> stmts;
    while (!check(TokenType::Dedent) && !is_at_end()) {
        skip_newlines();
        if (check(TokenType::Dedent) || is_at_end()) break;
        size_t before = pos_;
        StmtPtr s = parse_statement();
        if (s) {
            stmts.push_back(std::move(s));
        } else if (pos_ == before) {
            advance();
        }
    }
    match(TokenType::Dedent);
    return std::make_shared<BlockStmt>(loc, std::move(stmts));
}

StmtPtr Parser::parse_if_stmt() {
    SourceLocation loc = previous().loc;
    std::vector<IfBranch> branches;

    ExprPtr cond = parse_expression();
    expect(TokenType::Colon, "PNH-E029", "Expected ':' after if condition.", "Add ':'.");
    branches.push_back({std::move(cond), parse_block()});

    while (match(TokenType::KwElif)) {
        ExprPtr elif_cond = parse_expression();
        expect(TokenType::Colon, "PNH-E029", "Expected ':' after elif condition.", "Add ':'.");
        branches.push_back({std::move(elif_cond), parse_block()});
    }

    std::shared_ptr<BlockStmt> else_body;
    if (match(TokenType::KwElse)) {
        expect(TokenType::Colon, "PNH-E029", "Expected ':' after else.", "Add ':'.");
        else_body = parse_block();
    }

    return std::make_shared<IfStmt>(loc, std::move(branches), std::move(else_body));
}

StmtPtr Parser::parse_while_stmt() {
    SourceLocation loc = previous().loc;
    ExprPtr cond = parse_expression();
    expect(TokenType::Colon, "PNH-E030", "Expected ':' after while condition.", "Add ':'.");
    auto body = parse_block();
    return std::make_shared<WhileStmt>(loc, std::move(cond), std::move(body));
}

StmtPtr Parser::parse_for_stmt() {
    SourceLocation loc = previous().loc;
    if (!check(TokenType::Identifier)) {
        diag_.report("PNH-E031", peek().loc, "Expected loop variable name.",
                     "Write 'for item in collection:'.");
        synchronize();
        return nullptr;
    }
    std::string var_name = advance().lexeme;
    expect(TokenType::KwIn, "PNH-E032", "Expected 'in' in for loop.", "Write 'for x in items:'.");
    ExprPtr iterable = parse_expression();
    expect(TokenType::Colon, "PNH-E033", "Expected ':' after for header.", "Add ':'.");
    auto body = parse_block();
    return std::make_shared<ForStmt>(loc, std::move(var_name), std::move(iterable), std::move(body));
}

StmtPtr Parser::parse_return_stmt() {
    SourceLocation loc = previous().loc;
    ExprPtr val = nullptr;
    if (!check(TokenType::Newline) && !check(TokenType::Eof) && !check(TokenType::Dedent)) {
        val = parse_expression();
    }
    match(TokenType::Newline);
    return std::make_shared<ReturnStmt>(loc, std::move(val));
}

StmtPtr Parser::parse_try_catch_stmt() {
    SourceLocation loc = previous().loc;
    expect(TokenType::Colon, "PNH-E034", "Expected ':' after 'try'.", "Add ':'.");
    auto try_body = parse_block();

    expect(TokenType::KwCatch, "PNH-E035", "Expected 'catch' after try block.",
           "Add 'catch err:' to handle errors.");
    std::string catch_var = "err";
    if (check(TokenType::Identifier)) {
        catch_var = advance().lexeme;
    }
    expect(TokenType::Colon, "PNH-E036", "Expected ':' after catch clause.", "Add ':'.");
    auto catch_body = parse_block();

    return std::make_shared<TryCatchStmt>(loc, std::move(try_body),
                                          std::move(catch_var), std::move(catch_body));
}

ExprPtr Parser::parse_expression() {
    if (++expression_depth_ > 512) {
        --expression_depth_;
        diag_.report("PNH-E050", peek().loc,
                     "Expression nesting exceeds the supported limit of 256.",
                     "Reduce the nesting depth.");
        return nullptr;
    }
    struct DepthGuard {
        size_t& depth;
        ~DepthGuard() { --depth; }
    } guard{expression_depth_};
    return parse_assignment();
}

ExprPtr Parser::parse_assignment() {
    if (++expression_depth_ > 512) {
        --expression_depth_;
        diag_.report("PNH-E050", peek().loc,
                     "Expression nesting exceeds the supported limit of 256.",
                     "Reduce the nesting depth.");
        return nullptr;
    }
    struct AssignmentDepthGuard {
        size_t& depth;
        ~AssignmentDepthGuard() { --depth; }
    } guard{expression_depth_};
    ExprPtr expr = parse_or();
    if (!expr) return nullptr;

    if (match(TokenType::Equal)) {
        SourceLocation loc = previous().loc;
        ExprPtr val = parse_assignment();
        return std::make_shared<AssignExpr>(loc, std::move(expr), std::move(val));
    }

    if (match(TokenType::PlusEq) || match(TokenType::MinusEq) ||
        match(TokenType::StarEq) || match(TokenType::SlashEq)) {
        Token op = previous();
        ExprPtr val = parse_assignment();
        return std::make_shared<CompoundAssignExpr>(op.loc, op.lexeme, std::move(expr), std::move(val));
    }

    return expr;
}

ExprPtr Parser::parse_or() {
    ExprPtr expr = parse_and();
    while (match(TokenType::KwOr)) {
        Token op = previous();
        ExprPtr right = parse_and();
        expr = std::make_shared<BinaryExpr>(op.loc, "or", std::move(expr), std::move(right));
    }
    return expr;
}

ExprPtr Parser::parse_and() {
    ExprPtr expr = parse_not();
    while (match(TokenType::KwAnd)) {
        Token op = previous();
        ExprPtr right = parse_not();
        expr = std::make_shared<BinaryExpr>(op.loc, "and", std::move(expr), std::move(right));
    }
    return expr;
}

ExprPtr Parser::parse_not() {
    if (match(TokenType::KwNot)) {
        Token op = previous();
        return std::make_shared<UnaryExpr>(op.loc, "not", parse_not());
    }
    return parse_comparison();
}

ExprPtr Parser::parse_comparison() {
    ExprPtr expr = parse_range();
    while (match(TokenType::EqualEqual) || match(TokenType::BangEqual) ||
           match(TokenType::Less) || match(TokenType::LessEq) ||
           match(TokenType::Greater) || match(TokenType::GreaterEq)) {
        Token op = previous();
        ExprPtr right = parse_range();
        expr = std::make_shared<BinaryExpr>(op.loc, op.lexeme, std::move(expr), std::move(right));
    }
    return expr;
}

ExprPtr Parser::parse_range() {
    ExprPtr expr = parse_term();
    if (match(TokenType::DotDot)) {
        SourceLocation loc = previous().loc;
        ExprPtr end = parse_term();
        return std::make_shared<RangeExpr>(loc, std::move(expr), std::move(end));
    }
    return expr;
}

ExprPtr Parser::parse_term() {
    ExprPtr expr = parse_factor();
    while (match(TokenType::Plus) || match(TokenType::Minus)) {
        Token op = previous();
        ExprPtr right = parse_factor();
        expr = std::make_shared<BinaryExpr>(op.loc, op.lexeme, std::move(expr), std::move(right));
    }
    return expr;
}

ExprPtr Parser::parse_factor() {
    ExprPtr expr = parse_unary();
    while (match(TokenType::Star) || match(TokenType::Slash) ||
           match(TokenType::Percent) || match(TokenType::At)) {
        Token op = previous();
        ExprPtr right = parse_unary();
        expr = std::make_shared<BinaryExpr>(op.loc, op.lexeme, std::move(expr), std::move(right));
    }
    return expr;
}

ExprPtr Parser::parse_unary() {
    if (match(TokenType::Minus)) {
        Token op = previous();
        if (check(TokenType::IntLit)) {
            std::string digits;
            for (char c : peek().lexeme) if (c != '_') digits.push_back(c);
            if (digits == "9223372036854775808") {
                advance();
                return std::make_shared<IntLitExpr>(op.loc, std::numeric_limits<int64_t>::min());
            }
        }
        return std::make_shared<UnaryExpr>(op.loc, "-", parse_unary());
    }
    return parse_postfix();
}

ExprPtr Parser::parse_postfix() {
    ExprPtr expr = parse_primary();
    if (!expr) return nullptr;

    while (true) {
        if (match(TokenType::LParen)) {
            SourceLocation loc = previous().loc;
            std::vector<ExprPtr> args;
            if (!check(TokenType::RParen)) {
                do {
                    args.push_back(parse_expression());
                } while (match(TokenType::Comma));
            }
            expect(TokenType::RParen, "PNH-E037", "Expected ')' after arguments.", "Add ')'.");
            expr = std::make_shared<CallExpr>(loc, std::move(expr), std::move(args));
        } else if (match(TokenType::LBracket)) {
            SourceLocation loc = previous().loc;
            ExprPtr idx = parse_expression();
            expect(TokenType::RBracket, "PNH-E038", "Expected ']' after index.", "Add ']'.");
            expr = std::make_shared<IndexExpr>(loc, std::move(expr), std::move(idx));
        } else if (match(TokenType::Dot)) {
            SourceLocation loc = previous().loc;
            if (!check(TokenType::Identifier)) {
                diag_.report("PNH-E039", peek().loc, "Expected member name after '.'.",
                             "Provide a valid field or method name.");
                break;
            }
            std::string member = advance().lexeme;
            expr = std::make_shared<MemberExpr>(loc, std::move(expr), std::move(member));
        } else {
            break;
        }
    }
    return expr;
}

ExprPtr Parser::parse_primary() {
    const Token& tok = peek();
    if (match(TokenType::IntLit)) {
        try {
            size_t parsed = 0;
            const int64_t value = std::stoll(tok.lexeme, &parsed);
            if (parsed != tok.lexeme.size()) throw std::out_of_range("integer literal");
            return std::make_shared<IntLitExpr>(tok.loc, value);
        } catch (const std::exception&) {
            diag_.report("PNH-E048", tok.loc, "Integer literal is outside the supported int64 range.",
                         "Use a value between -9223372036854775808 and 9223372036854775807.");
            return std::make_shared<IntLitExpr>(tok.loc, int64_t{0});
        }
    }
    if (match(TokenType::FloatLit)) {
        try {
            size_t parsed = 0;
            const double value = std::stod(tok.lexeme, &parsed);
            if (parsed != tok.lexeme.size() || !std::isfinite(value)) throw std::out_of_range("float literal");
            return std::make_shared<FloatLitExpr>(tok.loc, value);
        } catch (const std::exception&) {
            diag_.report("PNH-E049", tok.loc, "Floating-point literal is outside the supported finite range.",
                         "Use a finite decimal number within the supported range.");
            return std::make_shared<FloatLitExpr>(tok.loc, 0.0);
        }
    }
    if (match(TokenType::StringLit)) {
        return std::make_shared<StringLitExpr>(tok.loc, tok.lexeme);
    }
    if (check(TokenType::FStringStart)) {
        return parse_fstring();
    }
    if (match(TokenType::KwTrue)) {
        return std::make_shared<BoolLitExpr>(tok.loc, true);
    }
    if (match(TokenType::KwFalse)) {
        return std::make_shared<BoolLitExpr>(tok.loc, false);
    }
    if (match(TokenType::KwNone)) {
        return std::make_shared<NoneLitExpr>(tok.loc);
    }
    if (match(TokenType::Identifier)) {
        return std::make_shared<VarExpr>(tok.loc, tok.lexeme);
    }
    if (match(TokenType::LParen)) {
        ExprPtr inner = parse_expression();
        expect(TokenType::RParen, "PNH-E040", "Expected ')' after grouped expression.", "Add ')'.");
        return inner;
    }
    if (match(TokenType::LBracket)) {
        SourceLocation loc = previous().loc;
        std::vector<ExprPtr> elems;
        if (!check(TokenType::RBracket)) {
            do {
                elems.push_back(parse_expression());
            } while (match(TokenType::Comma));
        }
        expect(TokenType::RBracket, "PNH-E041", "Expected ']' after list literal.", "Add ']'.");
        return std::make_shared<ListExpr>(loc, std::move(elems));
    }
    if (match(TokenType::LBrace)) {
        SourceLocation loc = previous().loc;
        std::vector<std::pair<ExprPtr, ExprPtr>> entries;
        if (!check(TokenType::RBrace)) {
            do {
                ExprPtr k = parse_expression();
                expect(TokenType::Colon, "PNH-E042", "Expected ':' between map key and value.", "Use 'key: value'.");
                ExprPtr v = parse_expression();
                entries.emplace_back(std::move(k), std::move(v));
            } while (match(TokenType::Comma));
        }
        expect(TokenType::RBrace, "PNH-E043", "Expected '}' after map literal.", "Add '}'.");
        return std::make_shared<MapExpr>(loc, std::move(entries));
    }

    diag_.report("PNH-E044", tok.loc,
                 "Unexpected token '" + tok.lexeme + "' in expression.",
                 "Check syntax near this token.");
    return nullptr;
}

ExprPtr Parser::parse_fstring() {
    Token start = advance(); // FStringStart
    std::vector<std::string> parts;
    std::vector<ExprPtr> exprs;
    parts.push_back(start.lexeme);

    while (true) {
        exprs.push_back(parse_expression());
        if (match(TokenType::FStringMid)) {
            parts.push_back(previous().lexeme);
            continue;
        }
        if (match(TokenType::FStringEnd)) {
            parts.push_back(previous().lexeme);
            break;
        }
        diag_.report("PNH-E045", peek().loc,
                     "Malformed interpolated string.",
                     "Check '{...}' expressions inside the string.");
        parts.emplace_back("");
        break;
    }
    return std::make_shared<InterpStringExpr>(start.loc, std::move(parts), std::move(exprs));
}

} // namespace pnh

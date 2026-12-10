#include "lexer.hpp"
#include <cctype>
#include <unordered_map>

namespace pnh {

const char* token_type_name(TokenType type) {
    switch (type) {
        case TokenType::Eof: return "EOF";
        case TokenType::Newline: return "NEWLINE";
        case TokenType::Indent: return "INDENT";
        case TokenType::Dedent: return "DEDENT";
        case TokenType::Identifier: return "IDENTIFIER";
        case TokenType::IntLit: return "INT";
        case TokenType::FloatLit: return "FLOAT";
        case TokenType::StringLit: return "STRING";
        case TokenType::FStringStart: return "FSTRING_START";
        case TokenType::FStringMid: return "FSTRING_MID";
        case TokenType::FStringEnd: return "FSTRING_END";
        case TokenType::KwConst: return "const";
        case TokenType::KwLet: return "let";
        case TokenType::KwVar: return "var";
        case TokenType::KwDef: return "def";
        case TokenType::KwAs: return "as";
        case TokenType::KwFast: return "fast";
        case TokenType::KwRegion: return "region";
        case TokenType::KwReturn: return "return";
        case TokenType::KwIf: return "if";
        case TokenType::KwElif: return "elif";
        case TokenType::KwElse: return "else";
        case TokenType::KwFor: return "for";
        case TokenType::KwIn: return "in";
        case TokenType::KwWhile: return "while";
        case TokenType::KwBreak: return "break";
        case TokenType::KwContinue: return "continue";
        case TokenType::KwClass: return "class";
        case TokenType::KwStruct: return "struct";
        case TokenType::KwTrait: return "trait";
        case TokenType::KwUse: return "use";
        case TokenType::KwTry: return "try";
        case TokenType::KwCatch: return "catch";
        case TokenType::KwAsync: return "async";
        case TokenType::KwAwait: return "await";
        case TokenType::KwSpawn: return "spawn";
        case TokenType::KwMatch: return "match";
        case TokenType::KwTrue: return "true";
        case TokenType::KwFalse: return "false";
        case TokenType::KwNone: return "none";
        case TokenType::KwAnd: return "and";
        case TokenType::KwOr: return "or";
        case TokenType::KwNot: return "not";
        case TokenType::Plus: return "+";
        case TokenType::Minus: return "-";
        case TokenType::Star: return "*";
        case TokenType::Slash: return "/";
        case TokenType::Percent: return "%";
        case TokenType::PlusEq: return "+=";
        case TokenType::MinusEq: return "-=";
        case TokenType::StarEq: return "*=";
        case TokenType::SlashEq: return "/=";
        case TokenType::Equal: return "=";
        case TokenType::EqualEqual: return "==";
        case TokenType::BangEqual: return "!=";
        case TokenType::Less: return "<";
        case TokenType::LessEq: return "<=";
        case TokenType::Greater: return ">";
        case TokenType::GreaterEq: return ">=";
        case TokenType::Arrow: return "->";
        case TokenType::FatArrow: return "=>";
        case TokenType::DotDot: return "..";
        case TokenType::Dot: return ".";
        case TokenType::At: return "@";
        case TokenType::Colon: return ":";
        case TokenType::Comma: return ",";
        case TokenType::LParen: return "(";
        case TokenType::RParen: return ")";
        case TokenType::LBracket: return "[";
        case TokenType::RBracket: return "]";
        case TokenType::LBrace: return "{";
        case TokenType::RBrace: return "}";
    }
    return "UNKNOWN";
}

static const std::unordered_map<std::string, TokenType>& keywords() {
    static const std::unordered_map<std::string, TokenType> map = {
        {"const", TokenType::KwConst},
        {"let", TokenType::KwLet},
        {"var", TokenType::KwVar},
        {"def", TokenType::KwDef},
        {"as", TokenType::KwAs},
        {"fast", TokenType::KwFast},
        {"region", TokenType::KwRegion},
        {"return", TokenType::KwReturn},
        {"if", TokenType::KwIf},
        {"elif", TokenType::KwElif},
        {"else", TokenType::KwElse},
        {"for", TokenType::KwFor},
        {"in", TokenType::KwIn},
        {"while", TokenType::KwWhile},
        {"break", TokenType::KwBreak},
        {"continue", TokenType::KwContinue},
        {"class", TokenType::KwClass},
        {"struct", TokenType::KwStruct},
        {"trait", TokenType::KwTrait},
        {"use", TokenType::KwUse},
        {"try", TokenType::KwTry},
        {"catch", TokenType::KwCatch},
        {"async", TokenType::KwAsync},
        {"await", TokenType::KwAwait},
        {"spawn", TokenType::KwSpawn},
        {"match", TokenType::KwMatch},
        {"true", TokenType::KwTrue},
        {"false", TokenType::KwFalse},
        {"none", TokenType::KwNone},
        {"and", TokenType::KwAnd},
        {"or", TokenType::KwOr},
        {"not", TokenType::KwNot},
    };
    return map;
}

Lexer::Lexer(std::string source, std::string filename, DiagnosticEngine& diag)
    : source_(std::move(source)), filename_(std::move(filename)), diag_(diag) {}

char Lexer::peek(size_t offset) const {
    if (pos_ + offset >= source_.size()) return '\0';
    return source_[pos_ + offset];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

void Lexer::handle_indentation() {
    while (!is_at_end()) {
        int indent = 0;
        size_t save_pos = pos_;
        int save_col = col_;

        while (!is_at_end() && (peek() == ' ' || peek() == '\t')) {
            if (peek() == '\t') {
                diag_.report("PNH-E001", current_loc(),
                             "Tab indentation is not allowed in PNH.",
                             "Replace tabs with 4 spaces.");
                indent += 4;
            } else {
                ++indent;
            }
            advance();
        }

        // Blank line or comment-only line: ignore indentation
        if (is_at_end() || peek() == '\n' || peek() == '\r' || peek() == '#') {
            while (!is_at_end() && peek() != '\n') {
                advance();
            }
            if (!is_at_end() && peek() == '\n') {
                advance();
                continue;
            }
            pos_ = save_pos;
            col_ = save_col;
            return;
        }

        if (bracket_depth_ > 0) {
            at_line_start_ = false;
            return;
        }

        int current_indent = indent_stack_.back();
        if (indent > current_indent) {
            indent_stack_.push_back(indent);
            tokens_.push_back({TokenType::Indent, "", current_loc()});
        } else if (indent < current_indent) {
            while (!indent_stack_.empty() && indent_stack_.back() > indent) {
                indent_stack_.pop_back();
                tokens_.push_back({TokenType::Dedent, "", current_loc()});
            }
            if (indent_stack_.empty() || indent_stack_.back() != indent) {
                diag_.report("PNH-E002", current_loc(),
                             "Inconsistent indentation level.",
                             "Align this line with an outer block (multiple of 4 spaces).");
            }
        }
        at_line_start_ = false;
        return;
    }
}

void Lexer::skip_spaces_and_comments() {
    while (!is_at_end()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r') {
            advance();
        } else if (c == '#') {
            while (!is_at_end() && peek() != '\n') {
                advance();
            }
        } else {
            break;
        }
    }
}

std::vector<Token> Lexer::tokenize() {
    while (!is_at_end()) {
        if (at_line_start_) {
            handle_indentation();
            if (is_at_end()) break;
        }

        skip_spaces_and_comments();
        if (is_at_end()) break;

        if (peek() == '\n') {
            SourceLocation loc = current_loc();
            advance();
            if (bracket_depth_ == 0 &&
                !tokens_.empty() &&
                tokens_.back().type != TokenType::Newline &&
                tokens_.back().type != TokenType::Indent &&
                tokens_.back().type != TokenType::Dedent) {
                tokens_.push_back({TokenType::Newline, "\n", loc});
            }
            at_line_start_ = true;
            continue;
        }

        scan_token();
    }

    if (!tokens_.empty() &&
        tokens_.back().type != TokenType::Newline &&
        tokens_.back().type != TokenType::Dedent) {
        tokens_.push_back({TokenType::Newline, "\n", current_loc()});
    }

    while (indent_stack_.size() > 1) {
        indent_stack_.pop_back();
        tokens_.push_back({TokenType::Dedent, "", current_loc()});
    }

    tokens_.push_back({TokenType::Eof, "", current_loc()});
    return tokens_;
}

void Lexer::scan_token() {
    SourceLocation loc = current_loc();
    char c = advance();

    if (std::isdigit(static_cast<unsigned char>(c))) {
        --pos_;
        --col_;
        scan_number();
        return;
    }

    if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
        --pos_;
        --col_;
        scan_identifier();
        return;
    }

    if (c == '"') {
        scan_string();
        return;
    }

    switch (c) {
        case '+':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::PlusEq, "+=", loc}); }
            else tokens_.push_back({TokenType::Plus, "+", loc});
            break;
        case '-':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::MinusEq, "-=", loc}); }
            else if (peek() == '>') { advance(); tokens_.push_back({TokenType::Arrow, "->", loc}); }
            else tokens_.push_back({TokenType::Minus, "-", loc});
            break;
        case '*':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::StarEq, "*=", loc}); }
            else tokens_.push_back({TokenType::Star, "*", loc});
            break;
        case '/':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::SlashEq, "/=", loc}); }
            else tokens_.push_back({TokenType::Slash, "/", loc});
            break;
        case '%':
            tokens_.push_back({TokenType::Percent, "%", loc});
            break;
        case '=':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::EqualEqual, "==", loc}); }
            else if (peek() == '>') { advance(); tokens_.push_back({TokenType::FatArrow, "=>", loc}); }
            else tokens_.push_back({TokenType::Equal, "=", loc});
            break;
        case '!':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::BangEqual, "!=", loc}); }
            else {
                diag_.report("PNH-E003", loc, "Unexpected character '!'.",
                             "Use 'not' for boolean negation or '!=' for inequality.");
            }
            break;
        case '<':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::LessEq, "<=", loc}); }
            else tokens_.push_back({TokenType::Less, "<", loc});
            break;
        case '>':
            if (peek() == '=') { advance(); tokens_.push_back({TokenType::GreaterEq, ">=", loc}); }
            else tokens_.push_back({TokenType::Greater, ">", loc});
            break;
        case '.':
            if (peek() == '.') { advance(); tokens_.push_back({TokenType::DotDot, "..", loc}); }
            else tokens_.push_back({TokenType::Dot, ".", loc});
            break;
        case '@': tokens_.push_back({TokenType::At, "@", loc}); break;
        case ':': tokens_.push_back({TokenType::Colon, ":", loc}); break;
        case ',': tokens_.push_back({TokenType::Comma, ",", loc}); break;
        case '(': ++bracket_depth_; tokens_.push_back({TokenType::LParen, "(", loc}); break;
        case ')': if (bracket_depth_ > 0) --bracket_depth_; tokens_.push_back({TokenType::RParen, ")", loc}); break;
        case '[': ++bracket_depth_; tokens_.push_back({TokenType::LBracket, "[", loc}); break;
        case ']': if (bracket_depth_ > 0) --bracket_depth_; tokens_.push_back({TokenType::RBracket, "]", loc}); break;
        case '{': ++bracket_depth_; tokens_.push_back({TokenType::LBrace, "{", loc}); break;
        case '}': if (bracket_depth_ > 0) --bracket_depth_; tokens_.push_back({TokenType::RBrace, "}", loc}); break;
        default:
            diag_.report("PNH-E004", loc,
                         std::string("Unexpected character '") + c + "'.",
                         "Remove or replace this character.");
            break;
    }
}

void Lexer::scan_number() {
    SourceLocation loc = current_loc();
    std::string num;
    std::string spelling;
    bool is_float = false;

    while (!is_at_end() && (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '_')) {
        char c = advance();
        spelling.push_back(c);
        if (c != '_') num.push_back(c);
    }

    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
        is_float = true;
        spelling.push_back(advance());
        num.push_back('.');
        while (!is_at_end() && (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '_')) {
            char c = advance();
            spelling.push_back(c);
            if (c != '_') num.push_back(c);
        }
    }

    for (size_t i = 0; i < spelling.size(); ++i) {
        if (spelling[i] == '_' &&
            (i == 0 || i + 1 == spelling.size() ||
             !std::isdigit(static_cast<unsigned char>(spelling[i - 1])) ||
             !std::isdigit(static_cast<unsigned char>(spelling[i + 1])))) {
            diag_.report("PNH-E008", loc, "Numeric separators must appear between digits.",
                         "Use forms such as 1_000 or 3.14, without leading, trailing, or repeated separators.");
            break;
        }
    }

    tokens_.push_back({is_float ? TokenType::FloatLit : TokenType::IntLit, num, loc});
}

void Lexer::scan_identifier() {
    SourceLocation loc = current_loc();
    std::string ident;
    while (!is_at_end() && (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')) {
        ident.push_back(advance());
    }

    auto it = keywords().find(ident);
    if (it != keywords().end()) {
        tokens_.push_back({it->second, ident, loc});
    } else {
        tokens_.push_back({TokenType::Identifier, ident, loc});
    }
}

void Lexer::scan_string() {
    SourceLocation loc = current_loc();
    std::string value;

    while (!is_at_end() && peek() != '"' && peek() != '\n') {
        char c = advance();
        if (c == '\\') {
            if (is_at_end()) break;
            char esc = advance();
            switch (esc) {
                case 'n': value.push_back('\n'); break;
                case 't': value.push_back('\t'); break;
                case 'r': value.push_back('\r'); break;
                case '"': value.push_back('"'); break;
                case '\\': value.push_back('\\'); break;
                case '{': value.push_back('{'); break;
                case '}': value.push_back('}'); break;
                default:
                    diag_.report("PNH-E005", current_loc(),
                                 std::string("Unknown escape sequence '\\") + esc + "'.",
                                 "Use valid escapes like \\n, \\t, \\\", \\\\.");
                    value.push_back(esc);
                    break;
            }
        } else if (c == '{') {
            scan_interpolated_string(loc, std::move(value));
            return;
        } else {
            value.push_back(c);
        }
    }

    if (is_at_end() || peek() == '\n') {
        diag_.report("PNH-E006", loc, "Unterminated string literal.",
                     "Add a closing '\"' quote.");
        return;
    }

    advance(); // consume closing '"'
    tokens_.push_back({TokenType::StringLit, value, loc});
}

void Lexer::scan_interpolated_string(const SourceLocation& start_loc, std::string first_part) {
    tokens_.push_back({TokenType::FStringStart, std::move(first_part), start_loc});

    while (true) {
        int brace_depth = 1;
        while (!is_at_end() && brace_depth > 0 && peek() != '\n') {
            skip_spaces_and_comments();
            if (is_at_end() || peek() == '\n') break;
            if (peek() == '}') {
                --brace_depth;
                if (brace_depth == 0) {
                    advance();
                    break;
                }
            }
            if (peek() == '{') ++brace_depth;
            scan_token();
        }

        if (brace_depth > 0) {
            diag_.report("PNH-E007", start_loc,
                         "Unterminated '{...}' interpolation inside string.",
                         "Add a closing '}' before the end of the string.");
            return;
        }

        // Scan remaining string text until next '{' or closing '"'
        SourceLocation seg_loc = current_loc();
        std::string seg;
        bool has_more_interp = false;
        while (!is_at_end() && peek() != '"' && peek() != '\n') {
            char c = advance();
            if (c == '\\') {
                if (is_at_end()) break;
                char esc = advance();
                switch (esc) {
                    case 'n': seg.push_back('\n'); break;
                    case 't': seg.push_back('\t'); break;
                    case '"': seg.push_back('"'); break;
                    case '\\': seg.push_back('\\'); break;
                    case '{': seg.push_back('{'); break;
                    default: seg.push_back(esc); break;
                }
            } else if (c == '{') {
                has_more_interp = true;
                break;
            } else {
                seg.push_back(c);
            }
        }

        if (has_more_interp) {
            tokens_.push_back({TokenType::FStringMid, std::move(seg), seg_loc});
            continue;
        }

        if (is_at_end() || peek() == '\n') {
            diag_.report("PNH-E006", start_loc, "Unterminated string literal.",
                         "Add a closing '\"' quote.");
            return;
        }

        advance(); // closing '"'
        tokens_.push_back({TokenType::FStringEnd, std::move(seg), seg_loc});
        return;
    }
}

} // namespace pnh

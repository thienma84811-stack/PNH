#pragma once

#include "../common/diagnostic.hpp"
#include <string>

namespace pnh {

enum class TokenType {
    // End / Structure
    Eof,
    Newline,
    Indent,
    Dedent,

    // Literals & Identifiers
    Identifier,
    IntLit,
    FloatLit,
    StringLit,
    FStringStart,   // "prefix{
    FStringMid,     // }middle{
    FStringEnd,     // }suffix"

    // Keywords
    KwConst,
    KwLet,
    KwVar,
    KwDef,
    KwAs,
    KwFast,
    KwRegion,
    KwReturn,
    KwIf,
    KwElif,
    KwElse,
    KwFor,
    KwIn,
    KwWhile,
    KwBreak,
    KwContinue,
    KwClass,
    KwStruct,
    KwTrait,
    KwUse,
    KwTry,
    KwCatch,
    KwAsync,
    KwAwait,
    KwSpawn,
    KwMatch,
    KwTrue,
    KwFalse,
    KwNone,
    KwAnd,
    KwOr,
    KwNot,

    // Operators
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    PlusEq,
    MinusEq,
    StarEq,
    SlashEq,
    Equal,
    EqualEqual,
    BangEqual,
    Less,
    LessEq,
    Greater,
    GreaterEq,
    Arrow,      // ->
    FatArrow,   // =>
    DotDot,     // ..
    Dot,        // .
    At,         // @

    // Delimiters
    Colon,
    Comma,
    LParen,
    RParen,
    LBracket,
    RBracket,
    LBrace,
    RBrace
};

struct Token {
    TokenType type = TokenType::Eof;
    std::string lexeme;
    SourceLocation loc;
};

const char* token_type_name(TokenType type);

} // namespace pnh

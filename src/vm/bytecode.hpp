#pragma once

#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace pnh {

enum class OpCode : uint8_t {
    Const,
    None,
    True,
    False,
    Pop,

    GetLocal,
    SetLocal,
    GetGlobal,
    DefineGlobal,
    SetGlobal,

    Add,
    Sub,
    Mul,
    Div,
    Mod,
    Neg,
    Not,
    ToStr,

    Eq,
    Neq,
    Lt,
    Le,
    Gt,
    Ge,

    Jump,
    JumpIfFalse,
    JumpIfTrue,
    Loop,

    Call,
    Return,

    BuildList,
    BuildRange,
    IndexGet,
    IndexSet,
    BuildMap
};

struct Chunk;

struct FunctionProto {
    std::string name;
    int arity = 0;
    std::shared_ptr<Chunk> chunk;
};

using ConstantVal = std::variant<
    std::monostate,
    bool,
    int64_t,
    double,
    std::string,
    FunctionProto
>;

struct Chunk {
    std::vector<uint8_t> code;
    std::vector<int> lines;
    std::vector<ConstantVal> constants;

    void write_u8(uint8_t byte, int line) {
        code.push_back(byte);
        lines.push_back(line);
    }

    void write_op(OpCode op, int line) {
        write_u8(static_cast<uint8_t>(op), line);
    }

    void write_u16(uint16_t val, int line) {
        write_u8(static_cast<uint8_t>(val & 0xFF), line);
        write_u8(static_cast<uint8_t>((val >> 8) & 0xFF), line);
    }

    uint16_t add_constant(ConstantVal val) {
        if (constants.size() > std::numeric_limits<uint16_t>::max())
            throw std::length_error("Bytecode function contains too many constants.");
        constants.push_back(std::move(val));
        return static_cast<uint16_t>(constants.size() - 1);
    }
};

} // namespace pnh

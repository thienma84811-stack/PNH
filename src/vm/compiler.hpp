#pragma once

#include "bytecode.hpp"
#include "../parser/ast.hpp"
#include "../common/diagnostic.hpp"
#include <string>
#include <unordered_set>
#include <vector>

namespace pnh {

class BytecodeCompiler {
public:
    explicit BytecodeCompiler(DiagnosticEngine& diag);
    bool compile(const Program& program, FunctionProto& out_main);

private:
    struct Local {
        std::string name;
        int depth = 0;
    };

    struct LoopContext {
        size_t start_offset = 0;
        int scope_depth = 0;
        std::vector<size_t> break_jumps;
    };

    struct CompilerState {
        FunctionProto proto;
        std::vector<Local> locals;
        int scope_depth = 0;
        std::vector<LoopContext> loops;
    };

    DiagnosticEngine& diag_;
    std::vector<CompilerState> states_;
    std::unordered_set<std::string> globals_defined_;

    CompilerState& cur() { return states_.back(); }
    Chunk& chunk() { return *cur().proto.chunk; }

    void begin_scope();
    void end_scope(int line);
    int resolve_local(const std::string& name) const;
    void declare_variable(const std::string& name);

    size_t emit_jump(OpCode op, int line);
    void patch_jump(size_t jump_idx);
    void emit_loop(size_t loop_start, int line);
    void emit_const(ConstantVal val, int line);

    void compile_stmt(const StmtPtr& stmt);
    void compile_block(const std::shared_ptr<BlockStmt>& block, bool new_scope = true);
    void compile_expr(const ExprPtr& expr);
};

} // namespace pnh

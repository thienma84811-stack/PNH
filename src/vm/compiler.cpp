#include "compiler.hpp"
#include <limits>

namespace pnh {

BytecodeCompiler::BytecodeCompiler(DiagnosticEngine& diag) : diag_(diag) {}

bool BytecodeCompiler::compile(const Program& program, FunctionProto& out_main) {
    states_.clear();
    globals_defined_.clear();
    CompilerState main_state;
    main_state.proto.name = "<main>";
    main_state.proto.arity = 0;
    main_state.proto.chunk = std::make_shared<Chunk>();
    main_state.locals.push_back({"", 0}); // slot 0 reserved for <main> frame base
    states_.push_back(std::move(main_state));

    try {
        for (const auto& stmt : program.statements) {
            compile_stmt(stmt);
        }
    } catch (const std::length_error& err) {
        diag_.report("PNH-E405", {"<compiler>", 0, 1}, err.what(),
                     "Split the source into smaller functions or modules.");
        states_.clear();
        return false;
    }

    chunk().write_op(OpCode::None, 0);
    chunk().write_op(OpCode::Return, 0);
    out_main = std::move(cur().proto);
    states_.pop_back();
    return !diag_.has_errors();
}

void BytecodeCompiler::begin_scope() {
    ++cur().scope_depth;
}

void BytecodeCompiler::end_scope(int line) {
    --cur().scope_depth;
    while (!cur().locals.empty() && cur().locals.back().depth > cur().scope_depth) {
        chunk().write_op(OpCode::Pop, line);
        cur().locals.pop_back();
    }
}

int BytecodeCompiler::resolve_local(const std::string& name) const {
    const auto& locals = states_.back().locals;
    for (int i = static_cast<int>(locals.size()) - 1; i >= 0; --i) {
        if (locals[static_cast<size_t>(i)].name == name) return i;
    }
    return -1;
}

void BytecodeCompiler::declare_variable(const std::string& name) {
    if (cur().scope_depth == 0) return;
    if (cur().locals.size() > std::numeric_limits<uint16_t>::max()) {
        diag_.report("PNH-E405", {"<compiler>", 0, 1}, "Function has more local slots than the bytecode format supports.");
    }
    cur().locals.push_back({name, cur().scope_depth});
}

void BytecodeCompiler::emit_const(ConstantVal val, int line) {
    uint16_t idx = chunk().add_constant(std::move(val));
    chunk().write_op(OpCode::Const, line);
    chunk().write_u16(idx, line);
}

size_t BytecodeCompiler::emit_jump(OpCode op, int line) {
    chunk().write_op(op, line);
    chunk().write_u16(0xFFFF, line);
    return chunk().code.size() - 2;
}

void BytecodeCompiler::patch_jump(size_t jump_idx) {
    size_t offset = chunk().code.size() - (jump_idx + 2);
    if (offset > std::numeric_limits<uint16_t>::max()) {
        diag_.report("PNH-E405", {"<compiler>", 0, 1}, "Jump target exceeds the bytecode offset limit.");
        offset = 0;
    }
    chunk().code[jump_idx] = static_cast<uint8_t>(offset & 0xFF);
    chunk().code[jump_idx + 1] = static_cast<uint8_t>((offset >> 8) & 0xFF);
}

void BytecodeCompiler::emit_loop(size_t loop_start, int line) {
    chunk().write_op(OpCode::Loop, line);
    size_t offset = chunk().code.size() + 2 - loop_start;
    if (offset > std::numeric_limits<uint16_t>::max()) {
        diag_.report("PNH-E405", {"<compiler>", line, 1}, "Loop body exceeds the bytecode offset limit.");
        offset = 0;
    }
    chunk().write_u16(static_cast<uint16_t>(offset), line);
}

void BytecodeCompiler::compile_block(const std::shared_ptr<BlockStmt>& block, bool new_scope) {
    if (!block) return;
    if (new_scope) begin_scope();
    for (const auto& s : block->statements) {
        compile_stmt(s);
    }
    if (new_scope) end_scope(block->loc.line);
}

void BytecodeCompiler::compile_stmt(const StmtPtr& stmt) {
    if (!stmt) return;
    int line = stmt->loc.line;

    if (auto ls = std::dynamic_pointer_cast<LetStmt>(stmt)) {
        compile_expr(ls->initializer);
        if (cur().scope_depth > 0) {
            declare_variable(ls->name);
        } else {
            globals_defined_.insert(ls->name);
            uint16_t name_idx = chunk().add_constant(ls->name);
            chunk().write_op(OpCode::DefineGlobal, line);
            chunk().write_u16(name_idx, line);
        }
        return;
    }

    if (auto es = std::dynamic_pointer_cast<ExprStmt>(stmt)) {
        compile_expr(es->expr);
        chunk().write_op(OpCode::Pop, line);
        return;
    }

    if (auto fn = std::dynamic_pointer_cast<FuncDeclStmt>(stmt)) {
        if (cur().scope_depth > 0) {
            diag_.report("PNH-E402", fn->loc,
                         "Nested function closures are not yet supported by the bytecode VM.",
                         "Run with '--interp' for nested functions.");
            return;
        }
        if (fn->params.size() > std::numeric_limits<uint8_t>::max()) {
            diag_.report("PNH-E405", fn->loc, "Function has more parameters than the bytecode format supports.");
            return;
        }
        CompilerState fn_state;
        fn_state.proto.name = fn->name;
        fn_state.proto.arity = static_cast<int>(fn->params.size());
        fn_state.proto.chunk = std::make_shared<Chunk>();
        fn_state.scope_depth = 1;
        // Slot 0 reserved for callee/frame base
        fn_state.locals.push_back({"", 1});
        for (const auto& p : fn->params) {
            fn_state.locals.push_back({p.name, 1});
        }

        states_.push_back(std::move(fn_state));
        compile_block(fn->body, false);
        chunk().write_op(OpCode::None, line);
        chunk().write_op(OpCode::Return, line);
        FunctionProto compiled = std::move(cur().proto);
        states_.pop_back();

        emit_const(std::move(compiled), line);
        if (cur().scope_depth > 0) {
            declare_variable(fn->name);
        } else {
            globals_defined_.insert(fn->name);
            uint16_t name_idx = chunk().add_constant(fn->name);
            chunk().write_op(OpCode::DefineGlobal, line);
            chunk().write_u16(name_idx, line);
        }
        return;
    }

    if (auto ifs = std::dynamic_pointer_cast<IfStmt>(stmt)) {
        std::vector<size_t> end_jumps;
        for (const auto& br : ifs->branches) {
            compile_expr(br.condition);
            size_t false_jmp = emit_jump(OpCode::JumpIfFalse, line);
            chunk().write_op(OpCode::Pop, line);
            compile_block(br.body, true);
            end_jumps.push_back(emit_jump(OpCode::Jump, line));
            patch_jump(false_jmp);
            chunk().write_op(OpCode::Pop, line);
        }
        if (ifs->else_body) {
            compile_block(ifs->else_body, true);
        }
        for (size_t jmp : end_jumps) {
            patch_jump(jmp);
        }
        return;
    }

    if (auto ws = std::dynamic_pointer_cast<WhileStmt>(stmt)) {
        size_t loop_start = chunk().code.size();
        cur().loops.push_back({loop_start, cur().scope_depth, {}});

        compile_expr(ws->condition);
        size_t exit_jmp = emit_jump(OpCode::JumpIfFalse, line);
        chunk().write_op(OpCode::Pop, line);
        compile_block(ws->body, true);
        emit_loop(loop_start, line);

        patch_jump(exit_jmp);
        chunk().write_op(OpCode::Pop, line);

        for (size_t brk : cur().loops.back().break_jumps) {
            patch_jump(brk);
        }
        cur().loops.pop_back();
        return;
    }

    if (auto fs = std::dynamic_pointer_cast<ForStmt>(stmt)) {
        // Desugar `for v in start..end:` into fast local loop when iterable is RangeExpr
        if (auto rng = std::dynamic_pointer_cast<RangeExpr>(fs->iterable)) {
            begin_scope();
            compile_expr(rng->start);
            declare_variable(fs->var_name);
            int var_slot = resolve_local(fs->var_name);

            compile_expr(rng->end);
            // A NUL byte cannot occur in a source identifier, so user locals cannot
            // collide with this compiler-generated slot.
            std::string end_hidden(1, '\0');
            declare_variable(end_hidden);
            int end_slot = resolve_local(end_hidden);

            size_t loop_start = chunk().code.size();
            cur().loops.push_back({loop_start, cur().scope_depth, {}});

            chunk().write_op(OpCode::GetLocal, line);
            chunk().write_u16(static_cast<uint16_t>(var_slot), line);
            chunk().write_op(OpCode::GetLocal, line);
            chunk().write_u16(static_cast<uint16_t>(end_slot), line);
            chunk().write_op(OpCode::Lt, line);

            size_t exit_jmp = emit_jump(OpCode::JumpIfFalse, line);
            chunk().write_op(OpCode::Pop, line);

            compile_block(fs->body, true);

            // Increment loop var
            chunk().write_op(OpCode::GetLocal, line);
            chunk().write_u16(static_cast<uint16_t>(var_slot), line);
            emit_const(int64_t{1}, line);
            chunk().write_op(OpCode::Add, line);
            chunk().write_op(OpCode::SetLocal, line);
            chunk().write_u16(static_cast<uint16_t>(var_slot), line);
            chunk().write_op(OpCode::Pop, line);

            emit_loop(loop_start, line);
            patch_jump(exit_jmp);
            chunk().write_op(OpCode::Pop, line);

            for (size_t brk : cur().loops.back().break_jumps) {
                patch_jump(brk);
            }
            cur().loops.pop_back();
            end_scope(line);
            return;
        }
        diag_.report("PNH-E401", fs->loc,
                     "Bytecode VM currently supports 'for x in start..end:' ranges.",
                     "Use 'for i in 0..len(arr):' or run with '--interp'.");
        return;
    }

    if (auto rs = std::dynamic_pointer_cast<ReturnStmt>(stmt)) {
        if (rs->value) {
            compile_expr(rs->value);
        } else {
            chunk().write_op(OpCode::None, line);
        }
        chunk().write_op(OpCode::Return, line);
        return;
    }

    if (auto bs = std::dynamic_pointer_cast<BreakStmt>(stmt)) {
        if (!cur().loops.empty()) {
            const int loop_scope = cur().loops.back().scope_depth;
            for (auto local = cur().locals.rbegin(); local != cur().locals.rend() && local->depth > loop_scope; ++local)
                chunk().write_op(OpCode::Pop, line);
            cur().loops.back().break_jumps.push_back(emit_jump(OpCode::Jump, line));
        }
        return;
    }

    if (auto cs = std::dynamic_pointer_cast<ContinueStmt>(stmt)) {
        if (!cur().loops.empty()) {
            const int loop_scope = cur().loops.back().scope_depth;
            for (auto local = cur().locals.rbegin(); local != cur().locals.rend() && local->depth > loop_scope; ++local)
                chunk().write_op(OpCode::Pop, line);
            emit_loop(cur().loops.back().start_offset, line);
        }
        return;
    }

    diag_.report("PNH-E402", stmt->loc,
                 "Statement type not yet supported in Bytecode VM.",
                 "Run with '--interp' or 'pnh build'.");
}

void BytecodeCompiler::compile_expr(const ExprPtr& expr) {
    if (!expr) {
        chunk().write_op(OpCode::None, 0);
        return;
    }
    int line = expr->loc.line;

    if (auto e = std::dynamic_pointer_cast<IntLitExpr>(expr)) {
        emit_const(e->value, line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<FloatLitExpr>(expr)) {
        emit_const(e->value, line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<BoolLitExpr>(expr)) {
        chunk().write_op(e->value ? OpCode::True : OpCode::False, line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<StringLitExpr>(expr)) {
        emit_const(e->value, line);
        return;
    }
    if (std::dynamic_pointer_cast<NoneLitExpr>(expr)) {
        chunk().write_op(OpCode::None, line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<InterpStringExpr>(expr)) {
        emit_const(e->parts[0], line);
        for (size_t i = 0; i < e->exprs.size(); ++i) {
            compile_expr(e->exprs[i]);
            chunk().write_op(OpCode::ToStr, line);
            chunk().write_op(OpCode::Add, line);
            if (!e->parts[i + 1].empty()) {
                emit_const(e->parts[i + 1], line);
                chunk().write_op(OpCode::Add, line);
            }
        }
        return;
    }
    if (auto e = std::dynamic_pointer_cast<VarExpr>(expr)) {
        int slot = resolve_local(e->name);
        if (slot != -1) {
            chunk().write_op(OpCode::GetLocal, line);
            chunk().write_u16(static_cast<uint16_t>(slot), line);
        } else {
            uint16_t idx = chunk().add_constant(e->name);
            chunk().write_op(OpCode::GetGlobal, line);
            chunk().write_u16(idx, line);
        }
        return;
    }
    if (auto e = std::dynamic_pointer_cast<UnaryExpr>(expr)) {
        compile_expr(e->operand);
        chunk().write_op(e->op == "not" ? OpCode::Not : OpCode::Neg, line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<BinaryExpr>(expr)) {
        if (e->op == "and") {
            compile_expr(e->left);
            size_t end_jmp = emit_jump(OpCode::JumpIfFalse, line);
            chunk().write_op(OpCode::Pop, line);
            compile_expr(e->right);
            patch_jump(end_jmp);
            return;
        }
        if (e->op == "or") {
            compile_expr(e->left);
            size_t end_jmp = emit_jump(OpCode::JumpIfTrue, line);
            chunk().write_op(OpCode::Pop, line);
            compile_expr(e->right);
            patch_jump(end_jmp);
            return;
        }
        compile_expr(e->left);
        compile_expr(e->right);
        if (e->op == "+") chunk().write_op(OpCode::Add, line);
        else if (e->op == "-") chunk().write_op(OpCode::Sub, line);
        else if (e->op == "*") chunk().write_op(OpCode::Mul, line);
        else if (e->op == "/") chunk().write_op(OpCode::Div, line);
        else if (e->op == "%") chunk().write_op(OpCode::Mod, line);
        else if (e->op == "==") chunk().write_op(OpCode::Eq, line);
        else if (e->op == "!=") chunk().write_op(OpCode::Neq, line);
        else if (e->op == "<") chunk().write_op(OpCode::Lt, line);
        else if (e->op == "<=") chunk().write_op(OpCode::Le, line);
        else if (e->op == ">") chunk().write_op(OpCode::Gt, line);
        else if (e->op == ">=") chunk().write_op(OpCode::Ge, line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<AssignExpr>(expr)) {
        if (auto v = std::dynamic_pointer_cast<VarExpr>(e->target)) {
            compile_expr(e->value);
            int slot = resolve_local(v->name);
            if (slot != -1) {
                chunk().write_op(OpCode::SetLocal, line);
                chunk().write_u16(static_cast<uint16_t>(slot), line);
            } else if (globals_defined_.count(v->name)) {
                uint16_t idx = chunk().add_constant(v->name);
                chunk().write_op(OpCode::SetGlobal, line);
                chunk().write_u16(idx, line);
            } else if (cur().scope_depth > 0) {
                declare_variable(v->name);
                int new_slot = resolve_local(v->name);
                chunk().write_op(OpCode::GetLocal, line);
                chunk().write_u16(static_cast<uint16_t>(new_slot), line);
            } else {
                globals_defined_.insert(v->name);
                uint16_t idx = chunk().add_constant(v->name);
                chunk().write_op(OpCode::DefineGlobal, line);
                chunk().write_u16(idx, line);
                chunk().write_op(OpCode::GetGlobal, line);
                chunk().write_u16(idx, line);
            }
        } else if (auto index = std::dynamic_pointer_cast<IndexExpr>(e->target)) {
            compile_expr(e->value);
            compile_expr(index->target);
            compile_expr(index->index);
            chunk().write_op(OpCode::IndexSet, line);
        } else {
            diag_.report("PNH-E403", e->loc, "This assignment target is not supported in the Bytecode VM.");
        }
        return;
    }
    if (auto e = std::dynamic_pointer_cast<CompoundAssignExpr>(expr)) {
        if (auto v = std::dynamic_pointer_cast<VarExpr>(e->target)) {
            int slot = resolve_local(v->name);
            if (slot != -1) {
                chunk().write_op(OpCode::GetLocal, line);
                chunk().write_u16(static_cast<uint16_t>(slot), line);
            } else {
                uint16_t idx = chunk().add_constant(v->name);
                chunk().write_op(OpCode::GetGlobal, line);
                chunk().write_u16(idx, line);
            }
            compile_expr(e->value);
            if (e->op == "+=") chunk().write_op(OpCode::Add, line);
            else if (e->op == "-=") chunk().write_op(OpCode::Sub, line);
            else if (e->op == "*=") chunk().write_op(OpCode::Mul, line);
            else if (e->op == "/=") chunk().write_op(OpCode::Div, line);

            if (slot != -1) {
                chunk().write_op(OpCode::SetLocal, line);
                chunk().write_u16(static_cast<uint16_t>(slot), line);
            } else {
                uint16_t idx = chunk().add_constant(v->name);
                chunk().write_op(OpCode::SetGlobal, line);
                chunk().write_u16(idx, line);
            }
        } else {
            diag_.report("PNH-E402", e->loc,
                         "Compound assignment to fields is not yet supported by the bytecode VM.",
                         "Run with '--interp' for this assignment form.");
        }
        return;
    }
    if (auto e = std::dynamic_pointer_cast<CallExpr>(expr)) {
        if (e->args.size() > std::numeric_limits<uint8_t>::max()) {
            diag_.report("PNH-E405", e->loc, "Call has more arguments than the bytecode format supports.");
            return;
        }
        compile_expr(e->callee);
        for (const auto& a : e->args) {
            compile_expr(a);
        }
        chunk().write_op(OpCode::Call, line);
        chunk().write_u8(static_cast<uint8_t>(e->args.size()), line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<ListExpr>(expr)) {
        if (e->elements.size() > std::numeric_limits<uint16_t>::max()) {
            diag_.report("PNH-E405", e->loc, "List literal exceeds the bytecode element limit.");
            return;
        }
        for (const auto& el : e->elements) compile_expr(el);
        chunk().write_op(OpCode::BuildList, line);
        chunk().write_u16(static_cast<uint16_t>(e->elements.size()), line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<MapExpr>(expr)) {
        if (e->entries.size() > std::numeric_limits<uint16_t>::max()) {
            diag_.report("PNH-E405", e->loc, "Map literal exceeds the bytecode entry limit.");
            return;
        }
        for (const auto& entry : e->entries) {
            compile_expr(entry.first);
            compile_expr(entry.second);
        }
        chunk().write_op(OpCode::BuildMap, line);
        chunk().write_u16(static_cast<uint16_t>(e->entries.size()), line);
        return;
    }
    if (auto e = std::dynamic_pointer_cast<IndexExpr>(expr)) {
        compile_expr(e->target);
        compile_expr(e->index);
        chunk().write_op(OpCode::IndexGet, line);
        return;
    }
    diag_.report("PNH-E402", expr->loc,
                 "This expression is not yet supported by the bytecode VM.",
                 "Run with '--interp' or use an expression supported by the VM.");
}

} // namespace pnh

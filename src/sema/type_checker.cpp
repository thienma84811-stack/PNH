#include "type_checker.hpp"
#include <cctype>

namespace pnh {
namespace {

std::optional<std::pair<std::string, std::vector<std::string>>> parse_generic_type(const std::string& type) {
    const auto open = type.find('<');
    if (open == std::string::npos || type.empty() || type.back() != '>') return std::nullopt;

    const std::string base = type.substr(0, open);
    std::vector<std::string> arguments;
    auto append_argument = [&](size_t begin, size_t end) {
        while (begin < end && std::isspace(static_cast<unsigned char>(type[begin]))) ++begin;
        while (end > begin && std::isspace(static_cast<unsigned char>(type[end - 1]))) --end;
        arguments.push_back(type.substr(begin, end - begin));
    };
    size_t start = open + 1;
    int depth = 0;
    for (size_t i = start; i < type.size() - 1; ++i) {
        if (type[i] == '<') ++depth;
        else if (type[i] == '>') --depth;
        else if (type[i] == ',' && depth == 0) {
            append_argument(start, i);
            start = i + 1;
        }
    }
    if (start >= type.size() - 1) return std::nullopt;
    append_argument(start, type.size() - 1);
    return std::make_pair(base, std::move(arguments));
}

std::string common_element_type(const std::vector<std::string>& types) {
    if (types.empty()) return "any";
    std::string common = types.front();
    for (size_t i = 1; i < types.size(); ++i) {
        if (types[i] == common) continue;
        if ((common == "int" && types[i] == "float") ||
            (common == "float" && types[i] == "int")) {
            common = "float";
        } else {
            return "any";
        }
    }
    return common;
}

} // namespace

TypeChecker::TypeChecker(DiagnosticEngine& diag) : diag_(diag) {
    push_scope();
    // Register builtins
    auto add_builtin = [&](const std::string& name, std::string ret) {
        SymbolInfo info;
        info.type_name = "func";
        info.is_function = true;
        info.return_type = std::move(ret);
        define(name, std::move(info));
    };
    add_builtin("print", "void");
    add_builtin("assert", "void");
    add_builtin("len", "int");
    add_builtin("str", "str");
    add_builtin("int", "int");
    add_builtin("float", "float");
    add_builtin("type", "str");
    add_builtin("range", "range");
    add_builtin("abs", "any");
    add_builtin("min", "any");
    add_builtin("max", "any");
    add_builtin("push", "void");
    add_builtin("input", "str");
    add_builtin("clock_ms", "float");
}

void TypeChecker::push_scope() {
    scopes_.emplace_back();
}

void TypeChecker::pop_scope() {
    if (scopes_.size() > 1) scopes_.pop_back();
}

void TypeChecker::define(const std::string& name, SymbolInfo info) {
    scopes_.back()[name] = std::move(info);
}

SymbolInfo* TypeChecker::lookup(const std::string& name) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        auto found = it->find(name);
        if (found != it->end()) return &found->second;
    }
    return nullptr;
}

bool TypeChecker::is_numeric(const std::string& t) const {
    return t == "int" || t == "float" || t == "float32" || t == "any";
}

bool TypeChecker::types_compatible(const std::string& expected, const std::string& actual) const {
    if (expected == "any" || actual == "any") return true;
    if (expected == actual) return true;
    auto expected_generic = parse_generic_type(expected);
    auto actual_generic = parse_generic_type(actual);
    if (expected_generic && actual_generic &&
        expected_generic->first == actual_generic->first &&
        expected_generic->second.size() == actual_generic->second.size()) {
        for (size_t i = 0; i < expected_generic->second.size(); ++i) {
            if (!types_compatible(expected_generic->second[i], actual_generic->second[i])) return false;
        }
        return true;
    }
    // An unparameterized collection intentionally means its element types are dynamic.
    if (expected == "list" && actual_generic && actual_generic->first == "list") return true;
    if (actual == "list" && expected_generic && expected_generic->first == "list") return true;
    if (expected == "map" && actual_generic && actual_generic->first == "map") return true;
    if (actual == "map" && expected_generic && expected_generic->first == "map") return true;
    if ((expected == "float" || expected == "float32") && actual == "int") return true;
    return false;
}

void TypeChecker::check(const Program& program) {
    // Pass 1: register top-level functions and structs
    for (const auto& stmt : program.statements) {
        if (auto fn = std::dynamic_pointer_cast<FuncDeclStmt>(stmt)) {
            SymbolInfo info;
            info.type_name = "func";
            info.is_function = true;
            info.has_signature = true;
            for (const auto& p : fn->params) {
                info.param_types.push_back(p.type_name.value_or("any"));
            }
            info.return_type = fn->return_type.value_or("any");
            define(fn->name, std::move(info));
        } else if (auto st = std::dynamic_pointer_cast<StructDeclStmt>(stmt)) {
            structs_[st->name] = st->fields;
            SymbolInfo info;
            info.type_name = st->name;
            info.is_function = true;
            info.has_signature = true;
            info.return_type = st->name;
            for (const auto& f : st->fields) {
                info.param_types.push_back(f.type_name);
            }
            define(st->name, std::move(info));
        }
    }

    // Pass 2: check all statements
    for (const auto& stmt : program.statements) {
        check_stmt(stmt);
    }
}

void TypeChecker::check_block(const std::shared_ptr<BlockStmt>& block, bool new_scope) {
    if (!block) return;
    if (new_scope) push_scope();
    for (const auto& s : block->statements) {
        check_stmt(s);
    }
    if (new_scope) pop_scope();
}

void TypeChecker::check_stmt(const StmtPtr& stmt) {
    if (!stmt) return;

    if (auto ls = std::dynamic_pointer_cast<LetStmt>(stmt)) {
        std::string init_type = infer_expr(ls->initializer);
        std::string final_type = ls->type_annotation.value_or(init_type);
        if (ls->type_annotation && !types_compatible(*ls->type_annotation, init_type)) {
            diag_.report("PNH-E202", ls->loc,
                         "Cannot assign value of type '" + init_type +
                         "' to variable '" + ls->name + "' of type '" + *ls->type_annotation + "'.",
                         "Change the type annotation or convert the value.");
        }
        define(ls->name, SymbolInfo{final_type, ls->is_mutable, false, {}, ""});
        return;
    }

    if (auto es = std::dynamic_pointer_cast<ExprStmt>(stmt)) {
        infer_expr(es->expr);
        return;
    }

    if (auto cls = std::dynamic_pointer_cast<StructDeclStmt>(stmt)) {
        bool was_checking_method = checking_class_method_;
        checking_class_method_ = true;
        for (const auto& method : cls->methods) check_stmt(method);
        checking_class_method_ = was_checking_method;
        return;
    }
    if (auto fn = std::dynamic_pointer_cast<FuncDeclStmt>(stmt)) {
        // Ensure nested functions are registered in current scope too
        if (!checking_class_method_ && !lookup(fn->name)) {
            SymbolInfo info;
            info.type_name = "func";
            info.is_function = true;
            info.has_signature = true;
            for (const auto& p : fn->params) info.param_types.push_back(p.type_name.value_or("any"));
            info.return_type = fn->return_type.value_or("any");
            define(fn->name, std::move(info));
        }
        push_scope();
        for (const auto& p : fn->params) {
            define(p.name, SymbolInfo{p.type_name.value_or("any"), false, false, {}, ""});
        }
        auto prev_ret = current_return_type_;
        current_return_type_ = fn->return_type.value_or("any");
        check_block(fn->body, false);
        current_return_type_ = prev_ret;
        pop_scope();
        return;
    }

    if (auto ifs = std::dynamic_pointer_cast<IfStmt>(stmt)) {
        for (const auto& br : ifs->branches) {
            infer_expr(br.condition);
            check_block(br.body, true);
        }
        if (ifs->else_body) check_block(ifs->else_body, true);
        return;
    }

    if (auto ws = std::dynamic_pointer_cast<WhileStmt>(stmt)) {
        infer_expr(ws->condition);
        ++loop_depth_;
        check_block(ws->body, true);
        --loop_depth_;
        return;
    }

    if (auto fs = std::dynamic_pointer_cast<ForStmt>(stmt)) {
        std::string iter_t = infer_expr(fs->iterable);
        push_scope();
        std::string elem_t = (iter_t == "range") ? "int" : "any";
        if (auto generic = parse_generic_type(iter_t);
            generic && generic->first == "list" && !generic->second.empty()) {
            elem_t = generic->second.front();
        }
        define(fs->var_name, SymbolInfo{elem_t, false, false, {}, ""});
        ++loop_depth_;
        check_block(fs->body, false);
        --loop_depth_;
        pop_scope();
        return;
    }

    if (auto rs = std::dynamic_pointer_cast<ReturnStmt>(stmt)) {
        if (!current_return_type_) {
            diag_.report("PNH-E204", rs->loc,
                         "'return' statement used outside of a function.",
                         "Move this 'return' inside a 'func' body.");
            return;
        }
        std::string actual = rs->value ? infer_expr(rs->value) : "void";
        if (!types_compatible(*current_return_type_, actual)) {
            diag_.report("PNH-E205", rs->loc,
                         "Return type mismatch: expected '" + *current_return_type_ +
                         "', got '" + actual + "'.",
                         "Return a value of type '" + *current_return_type_ + "'.");
        }
        return;
    }

    if (auto bs = std::dynamic_pointer_cast<BreakStmt>(stmt)) {
        if (loop_depth_ == 0) {
            diag_.report("PNH-E206", bs->loc, "'break' used outside of a loop.",
                         "Only use 'break' inside 'for' or 'while' loops.");
        }
        return;
    }

    if (auto cs = std::dynamic_pointer_cast<ContinueStmt>(stmt)) {
        if (loop_depth_ == 0) {
            diag_.report("PNH-E207", cs->loc, "'continue' used outside of a loop.",
                         "Only use 'continue' inside 'for' or 'while' loops.");
        }
        return;
    }

    if (auto us = std::dynamic_pointer_cast<UseStmt>(stmt)) {
        std::string short_name = us->module_path;
        auto dot = short_name.rfind('.');
        if (dot != std::string::npos) short_name = short_name.substr(dot + 1);
        if (us->module_path == "net.http") short_name = "web";
        define(short_name, SymbolInfo{"module", false, false, {}, ""});
        return;
    }

    if (auto reg = std::dynamic_pointer_cast<RegionStmt>(stmt)) {
        check_block(reg->body, true);
        return;
    }

    if (auto tc = std::dynamic_pointer_cast<TryCatchStmt>(stmt)) {
        check_block(tc->try_body, true);
        push_scope();
        define(tc->catch_var, SymbolInfo{"str", false, false, {}, ""});
        check_block(tc->catch_body, false);
        pop_scope();
        return;
    }
}

std::string TypeChecker::infer_expr(const ExprPtr& expr) {
    if (!expr) return "any";

    if (std::dynamic_pointer_cast<IntLitExpr>(expr)) return "int";
    if (std::dynamic_pointer_cast<FloatLitExpr>(expr)) return "float";
    if (std::dynamic_pointer_cast<BoolLitExpr>(expr)) return "bool";
    if (std::dynamic_pointer_cast<StringLitExpr>(expr)) return "str";
    if (std::dynamic_pointer_cast<NoneLitExpr>(expr)) return "none";

    if (auto interp = std::dynamic_pointer_cast<InterpStringExpr>(expr)) {
        for (const auto& e : interp->exprs) infer_expr(e);
        return "str";
    }

    if (auto lst = std::dynamic_pointer_cast<ListExpr>(expr)) {
        std::vector<std::string> element_types;
        element_types.reserve(lst->elements.size());
        for (const auto& el : lst->elements) element_types.push_back(infer_expr(el));
        return "list<" + common_element_type(element_types) + ">";
    }

    if (auto mp = std::dynamic_pointer_cast<MapExpr>(expr)) {
        std::vector<std::string> key_types;
        std::vector<std::string> value_types;
        key_types.reserve(mp->entries.size());
        value_types.reserve(mp->entries.size());
        for (const auto& [k, v] : mp->entries) {
            key_types.push_back(infer_expr(k));
            value_types.push_back(infer_expr(v));
        }
        return "map<" + common_element_type(key_types) + ", " + common_element_type(value_types) + ">";
    }

    if (auto rng = std::dynamic_pointer_cast<RangeExpr>(expr)) {
        std::string s = infer_expr(rng->start);
        std::string e = infer_expr(rng->end);
        if (!types_compatible("int", s) || !types_compatible("int", e)) {
            diag_.report("PNH-E208", rng->loc,
                         "Range bounds must be integers.",
                         "Use integer expressions like '0..10'.");
        }
        return "range";
    }

    if (auto v = std::dynamic_pointer_cast<VarExpr>(expr)) {
        SymbolInfo* sym = lookup(v->name);
        if (!sym) {
            diag_.report("PNH-E201", v->loc,
                         "Undefined identifier '" + v->name + "'.",
                         "Declare it with 'let " + v->name + " = ...' before using it.");
            return "any";
        }
        return sym->type_name;
    }

    if (auto u = std::dynamic_pointer_cast<UnaryExpr>(expr)) {
        std::string t = infer_expr(u->operand);
        if (u->op == "not") return "bool";
        if (u->op == "-" && t != "any" && !is_numeric(t)) {
            diag_.report("PNH-E212", u->loc,
                         "Unary '-' requires a numeric value, got '" + t + "'.",
                         "Convert the value to int or float before negating it.");
            return "any";
        }
        return t;
    }

    if (auto b = std::dynamic_pointer_cast<BinaryExpr>(expr)) {
        std::string l = infer_expr(b->left);
        std::string r = infer_expr(b->right);
        if (b->op == "==" || b->op == "!=" || b->op == "<" || b->op == "<=" ||
            b->op == ">" || b->op == ">=" || b->op == "and" || b->op == "or") {
            return "bool";
        }
        if ((b->op == "@" || b->op == "+") && l == "tensor" && r == "tensor") {
            return "tensor";
        }
        if (b->op == "+" && (l == "str" || r == "str")) {
            if (l != "any" && r != "any" && l != r) {
                diag_.report("PNH-E209", b->loc,
                             "Cannot concatenate '" + l + "' and '" + r + "'.",
                             "Use str(...) or string interpolation \"{...}\".");
            }
            return "str";
        }
        if (b->op == "+" || b->op == "-" || b->op == "*" || b->op == "/" ||
            b->op == "%") {
            // Unknown values stay dynamic, but known incompatible operands should
            // fail during checking instead of surfacing later as a runtime error.
            if ((l != "any" && !is_numeric(l)) || (r != "any" && !is_numeric(r))) {
                diag_.report("PNH-E213", b->loc,
                             "Operator '" + b->op + "' requires numeric operands, got '" + l + "' and '" + r + "'.",
                             "Use numeric values or convert the operands before applying this operator.");
                return "any";
            }
        }
        if (l == "float" || r == "float") return "float";
        if (l == "int" && r == "int") return "int";
        return "any";
    }

    if (auto a = std::dynamic_pointer_cast<AssignExpr>(expr)) {
        if (auto v = std::dynamic_pointer_cast<VarExpr>(a->target)) {
            std::string val_t = infer_expr(a->value);
            SymbolInfo* sym = lookup(v->name);
            if (!sym) {
                // Implicit mutable variable declaration (x = 10)
                define(v->name, SymbolInfo{val_t, true, false, {}, ""});
                return val_t;
            }
            if (!sym->is_mutable) {
                diag_.report("PNH-E203", a->loc,
                             "Cannot reassign immutable variable '" + v->name + "'.",
                             "Declare it with 'var " + v->name + " = ...' to allow mutation.");
            }
            if (!types_compatible(sym->type_name, val_t)) {
                diag_.report("PNH-E202", a->loc,
                             "Cannot assign '" + val_t + "' to '" + v->name + "' of type '" + sym->type_name + "'.",
                             "Ensure the assigned value matches '" + sym->type_name + "'.");
            }
            return sym->type_name;
        }
        const std::string target_type = infer_expr(a->target);
        const std::string value_type = infer_expr(a->value);
        if (target_type != "any" && !types_compatible(target_type, value_type)) {
            diag_.report("PNH-E202", a->loc,
                         "Cannot assign '" + value_type + "' to indexed value of type '" + target_type + "'.",
                         "Assign a value matching the collection's element type.");
        }
        return target_type;
    }

    if (auto ca = std::dynamic_pointer_cast<CompoundAssignExpr>(expr)) {
        if (auto v = std::dynamic_pointer_cast<VarExpr>(ca->target)) {
            SymbolInfo* sym = lookup(v->name);
            if (!sym) {
                diag_.report("PNH-E201", v->loc,
                             "Undefined variable '" + v->name + "'.",
                             "Declare it with 'var " + v->name + " = ...' first.");
                return "any";
            }
            if (!sym->is_mutable) {
                diag_.report("PNH-E203", ca->loc,
                             "Cannot mutate immutable variable '" + v->name + "'.",
                             "Change 'let " + v->name + "' to 'var " + v->name + "'.");
            }
        } else {
            infer_expr(ca->target);
        }
        std::string target_t = "any";
        if (auto v = std::dynamic_pointer_cast<VarExpr>(ca->target)) {
            if (auto* sym = lookup(v->name)) target_t = sym->type_name;
        }
        std::string value_t = infer_expr(ca->value);
        const bool numeric_pair = (target_t == "any" || is_numeric(target_t)) &&
                                  (value_t == "any" || is_numeric(value_t));
        const bool string_pair = ca->op == "+=" &&
                                 (target_t == "any" || target_t == "str") &&
                                 (value_t == "any" || value_t == "str");
        if (!numeric_pair && !string_pair) {
            diag_.report("PNH-E213", ca->loc,
                         "Compound operator '" + ca->op + "' requires compatible numeric operands, got '" + target_t + "' and '" + value_t + "'.",
                         "Use numeric values, or use '+=' with two strings to concatenate text.");
        }
        return target_t;
    }

    if (auto c = std::dynamic_pointer_cast<CallExpr>(expr)) {
        std::vector<std::string> arg_types;
        arg_types.reserve(c->args.size());
        for (const auto& arg : c->args) arg_types.push_back(infer_expr(arg));
        if (auto v = std::dynamic_pointer_cast<VarExpr>(c->callee)) {
            SymbolInfo* sym = lookup(v->name);
            if (!sym) {
                diag_.report("PNH-E201", v->loc,
                             "Undefined function '" + v->name + "'.",
                             "Define 'func " + v->name + "(...):' or check the spelling.");
                return "any";
            }
            if (sym->is_function && sym->has_signature) {
                if (arg_types.size() != sym->param_types.size()) {
                    diag_.report("PNH-E210", c->loc,
                                 "Function '" + v->name + "' expects " +
                                 std::to_string(sym->param_types.size()) + " argument(s), got " +
                                 std::to_string(arg_types.size()) + ".");
                } else {
                    for (size_t i = 0; i < arg_types.size(); ++i) {
                        if (!types_compatible(sym->param_types[i], arg_types[i])) {
                            diag_.report("PNH-E211", c->args[i]->loc,
                                         "Argument " + std::to_string(i + 1) + " of '" + v->name +
                                         "' expects '" + sym->param_types[i] + "', got '" + arg_types[i] + "'.");
                        }
                    }
                }
            }
            return sym->return_type.empty() ? "any" : sym->return_type;
        }
        infer_expr(c->callee);
        return "any";
    }

    if (auto idx = std::dynamic_pointer_cast<IndexExpr>(expr)) {
        const std::string target_type = infer_expr(idx->target);
        const std::string index_type = infer_expr(idx->index);
        if (target_type == "str") {
            if (!types_compatible("int", index_type)) {
                diag_.report("PNH-E214", idx->loc,
                             "String indexes must be integers, got '" + index_type + "'.",
                             "Use an integer index such as text[0].");
            }
            return "str";
        }
        const auto target_generic = parse_generic_type(target_type);
        if (target_type == "list" || (target_generic && target_generic->first == "list")) {
            if (!types_compatible("int", index_type)) {
                diag_.report("PNH-E214", idx->loc,
                             "List indexes must be integers, got '" + index_type + "'.",
                             "Use an integer index such as values[0].");
            }
            return target_generic ? target_generic->second.front() : "any";
        }
        if (target_type == "map" || (target_generic && target_generic->first == "map")) {
            const std::string key_type = target_generic && !target_generic->second.empty()
                ? target_generic->second[0] : "any";
            if (!types_compatible(key_type, index_type)) {
                diag_.report("PNH-E215", idx->loc,
                             "Map index expects key type '" + key_type + "', got '" + index_type + "'.",
                             "Use a key matching the map's declared key type.");
            }
            return target_generic && target_generic->second.size() > 1
                ? target_generic->second[1] : "any";
        }
        return "any";
    }

    if (auto mem = std::dynamic_pointer_cast<MemberExpr>(expr)) {
        infer_expr(mem->target);
        return "any";
    }

    return "any";
}

} // namespace pnh

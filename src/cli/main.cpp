#include "../common/diagnostic.hpp"
#include "../lexer/lexer.hpp"
#include "../parser/parser.hpp"
#include "../sema/type_checker.hpp"
#include "../interp/interpreter.hpp"
#include "../vm/compiler.hpp"
#include "../vm/vm.hpp"
#include "../vm/bytecode_io.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

void print_help() {
    std::cout << "PNH Programming Language v0.4.0-alpha (Codename: Black Panther)\n"
              << "Usage:\n"
              << "  pnh run <file.pnh|file.pnhc> [--interp]  Run (VM when supported; else interpreter)\n"
              << "                                           --interp applies to .pnh source files only\n"
              << "  pnh build <file.pnh> [-o out.pnhc]       Compile to PNH bytecode (.pnhc)\n"
              << "  pnh check <file.pnh>                     Check syntax and types\n"
              << "  pnh repl                                 Start interactive PNH shell\n"
              << "  pnh --version                            Show version information\n"
              << "  pnh --help                               Show this help message\n";
}

int usage_error(const std::string& message) {
    std::cerr << "Error: " << message << "\n"
              << "Run 'pnh --help' for usage.\n";
    return 2;
}

bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() &&
           s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    constexpr std::streamoff max_source_size = 64LL * 1024LL * 1024LL;
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0 || size > max_source_size) return false;
    in.seekg(0, std::ios::beg);
    if (!in) return false;
    out.resize(static_cast<size_t>(size));
    return size == 0 || static_cast<bool>(in.read(out.data(), size));
}

bool parse_and_check(const std::string& path, pnh::DiagnosticEngine& diag, pnh::Program& out_prog) {
    std::string source;
    if (!read_file(path, source)) {
        std::cerr << "Error [PNH-E000]: Cannot read source file '" << path
                  << "' (missing, unreadable, or larger than 64 MiB).\n";
        return false;
    }

    pnh::Lexer lexer(source, path, diag);
    auto tokens = lexer.tokenize();
    if (diag.has_errors()) { diag.print_all(); return false; }

    pnh::Parser parser(std::move(tokens), diag);
    out_prog = parser.parse();
    if (diag.has_errors()) { diag.print_all(); return false; }

    pnh::TypeChecker checker(diag);
    checker.check(out_prog);
    if (diag.has_errors()) { diag.print_all(); return false; }

    return true;
}

int run_file(const std::string& path, bool use_interp) {
    pnh::DiagnosticEngine diag;

    if (ends_with(path, ".pnhc")) {
        pnh::FunctionProto main_fn;
        if (!pnh::load_bytecode(path, main_fn)) {
            std::cerr << "Error [PNH-E420]: Invalid or corrupted PNH bytecode file '" << path << "'.\n";
            return 1;
        }
        pnh::VirtualMachine vm(diag);
        if (!vm.run(main_fn) || diag.has_errors()) {
            diag.print_all();
            return 1;
        }
        return 0;
    }

    pnh::Program program;
    if (!parse_and_check(path, diag, program)) return 1;

    if (!use_interp) {
        pnh::BytecodeCompiler compiler(diag);
        pnh::FunctionProto main_fn;
        if (compiler.compile(program, main_fn) && !diag.has_errors()) {
            pnh::VirtualMachine vm(diag);
            if (!vm.run(main_fn) || diag.has_errors()) {
                diag.print_all();
                return 1;
            }
            return 0;
        }
        diag.clear();
    }

    pnh::Interpreter interp(diag);
    if (!interp.execute(program) || diag.has_errors()) {
        diag.print_all();
        return 1;
    }
    return 0;
}

int build_bytecode(const std::string& path, const std::string& out_file) {
    pnh::DiagnosticEngine diag;
    pnh::Program program;
    if (!parse_and_check(path, diag, program)) return 1;

    pnh::BytecodeCompiler compiler(diag);
    pnh::FunctionProto main_fn;
    if (!compiler.compile(program, main_fn) || diag.has_errors()) {
        diag.print_all();
        return 1;
    }

    std::filesystem::path p(path);
    std::string target = out_file.empty() ? ("build/" + p.stem().string() + ".pnhc") : out_file;
    std::error_code path_error;
    const bool target_exists = std::filesystem::exists(target, path_error);
    if (path_error) {
        std::cerr << "Error [PNH-E421]: Cannot inspect output path '" << target << "': " << path_error.message() << "\n";
        return 1;
    }
    if (target_exists) {
        const bool same_file = std::filesystem::equivalent(path, target, path_error);
        if (path_error) {
            std::cerr << "Error [PNH-E421]: Cannot compare source and output paths: " << path_error.message() << "\n";
            return 1;
        }
        if (same_file) {
            std::cerr << "Error [PNH-E421]: Output path must not overwrite the source file.\n";
            return 1;
        }
    }
    try {
        if (std::filesystem::path(target).has_parent_path()) {
            std::filesystem::create_directories(std::filesystem::path(target).parent_path());
        }
    } catch (const std::filesystem::filesystem_error& e) {
        std::cerr << "Error [PNH-E422]: Cannot prepare output path '" << target << "': " << e.what() << "\n";
        return 1;
    }

    if (!pnh::save_bytecode(target, main_fn)) {
        std::cerr << "Error [PNH-E421]: Failed to write bytecode to '" << target << "'.\n";
        return 1;
    }
    std::cout << "Compiled PNH bytecode: " << target << "\n";
    return 0;
}

int run_repl() {
    std::cout << "PNH 0.4.0-alpha (Black Panther) REPL — type 'exit' to quit.\n";
    pnh::DiagnosticEngine diag;
    pnh::Interpreter interp(diag);

    std::string line;
    while (true) {
        std::cout << "pnh> ";
        if (!std::getline(std::cin, line)) break;
        if (line == "exit" || line == "quit") break;
        if (line.empty()) continue;

        diag.clear();
        pnh::Lexer lexer(line, "<repl>", diag);
        auto tokens = lexer.tokenize();
        if (diag.has_errors()) { diag.print_all(); continue; }

        pnh::Parser parser(std::move(tokens), diag);
        auto prog = parser.parse();
        if (diag.has_errors()) { diag.print_all(); continue; }

        for (const auto& stmt : prog.statements) {
            pnh::Value res = interp.eval_repl_stmt(stmt);
            if (diag.has_errors()) { diag.print_all(); break; }
            if (!res.is_none()) std::cout << res.to_string() << "\n";
        }
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc < 2) { print_help(); return 0; }

    std::string cmd = argv[1];
    if (cmd == "--version" || cmd == "-v") {
        if (argc != 2) return usage_error("--version does not accept extra arguments.");
        std::cout << "PNH 0.4.0-alpha (Black Panther)\n";
        return 0;
    }
    if (cmd == "--help" || cmd == "-h") {
        if (argc != 2) return usage_error("--help does not accept extra arguments.");
        print_help();
        return 0;
    }
    if (cmd == "repl") {
        if (argc != 2) return usage_error("repl does not accept extra arguments.");
        return run_repl();
    }

    if (cmd == "run") {
        if (argc < 3) return usage_error("run requires a .pnh or .pnhc file.");
        if (argc > 4 || (argc == 4 && std::string(argv[3]) != "--interp")) {
            return usage_error("run accepts only the optional --interp flag.");
        }
        if (!ends_with(argv[2], ".pnh") && !ends_with(argv[2], ".pnhc")) {
            return usage_error("run expects a .pnh source file or .pnhc bytecode file.");
        }
        bool use_interp = argc == 4;
        if (use_interp && ends_with(argv[2], ".pnhc")) {
            return usage_error("--interp applies to .pnh source files, not .pnhc bytecode.");
        }
        return run_file(argv[2], use_interp);
    }
    if (cmd == "build") {
        if (argc < 3) return usage_error("build requires a .pnh source file.");
        if (argc != 3 && (argc != 5 || std::string(argv[3]) != "-o" || std::string(argv[4]).empty())) {
            return usage_error("build accepts only the optional '-o <output.pnhc>' arguments.");
        }
        if (!ends_with(argv[2], ".pnh")) return usage_error("build expects a .pnh source file.");
        std::string out_file;
        if (argc == 5) out_file = argv[4];
        if (!out_file.empty() && !ends_with(out_file, ".pnhc")) {
            return usage_error("build output files must use the .pnhc extension.");
        }
        return build_bytecode(argv[2], out_file);
    }
    if (cmd == "check") {
        if (argc != 3) return usage_error("check requires exactly one .pnh source file.");
        if (!ends_with(argv[2], ".pnh")) return usage_error("check expects a .pnh source file.");
        pnh::DiagnosticEngine diag;
        pnh::Program prog;
        if (!parse_and_check(argv[2], diag, prog)) return 1;
        std::cout << "OK: '" << argv[2] << "' passed syntax and type checks.\n";
        return 0;
    }
    if (ends_with(cmd, ".pnh") || ends_with(cmd, ".pnhc")) {
        if (argc != 2) return usage_error("running a file directly does not accept extra arguments; use 'pnh run'.");
        return run_file(cmd, false);
    }

    std::cerr << "Unknown command '" << cmd << "'. Run 'pnh --help' for usage.\n";
    return 1;
}

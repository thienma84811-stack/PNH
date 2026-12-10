#include "common/diagnostic.hpp"
#include "lexer/lexer.hpp"
#include "parser/parser.hpp"
#include "sema/type_checker.hpp"
#include "interp/interpreter.hpp"
#include "vm/compiler.hpp"
#include "vm/vm.hpp"
#include "vm/bytecode_io.hpp"

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

int tests_run = 0;
int tests_passed = 0;

struct TestResult {
    bool ok = false;
    std::string stdout_text;
    std::vector<pnh::Diagnostic> diagnostics;
};

TestResult run_pnh_source(const std::string& src) {
    TestResult res;
    pnh::DiagnosticEngine diag;

    pnh::Lexer lexer(src, "<test>", diag);
    auto tokens = lexer.tokenize();
    if (diag.has_errors()) {
        res.diagnostics = diag.diagnostics();
        return res;
    }

    pnh::Parser parser(std::move(tokens), diag);
    auto prog = parser.parse();
    if (diag.has_errors()) {
        res.diagnostics = diag.diagnostics();
        return res;
    }

    pnh::TypeChecker checker(diag);
    checker.check(prog);
    if (diag.has_errors()) {
        res.diagnostics = diag.diagnostics();
        return res;
    }

    std::ostringstream oss;
    auto* old_buf = std::cout.rdbuf(oss.rdbuf());
    pnh::Interpreter interp(diag);
    bool exec_ok = interp.execute(prog);
    std::cout.rdbuf(old_buf);

    res.stdout_text = oss.str();
    res.diagnostics = diag.diagnostics();
    res.ok = exec_ok && !diag.has_errors();
    return res;
}

#define RUN_TEST(name, fn) do { \
    ++tests_run; \
    try { \
        fn(); \
        ++tests_passed; \
        std::cout << "[PASS] " << name << "\n"; \
    } catch (const std::exception& e) { \
        std::cout << "[FAIL] " << name << ": " << e.what() << "\n"; \
    } \
} while (0)

void expect_true(bool cond, const std::string& msg) {
    if (!cond) throw std::runtime_error(msg);
}

void test_variables_and_arithmetic() {
    auto r = run_pnh_source(
        "x = 10\n"
        "y = 20\n"
        "y += 5\n"
        "print(x + y)\n"
    );
    expect_true(r.ok, "Expected execution to succeed");
    expect_true(r.stdout_text == "35\n", "Expected '35\\n', got: " + r.stdout_text);
}

void test_const_error_code() {
    auto r = run_pnh_source(
        "const X = 10\n"
        "X = 20\n"
    );
    expect_true(!r.ok, "Expected constant reassignment to fail");
    expect_true(!r.diagnostics.empty(), "Expected diagnostic");
    expect_true(r.diagnostics[0].code == "PNH-E203", "Expected PNH-E203, got " + r.diagnostics[0].code);
    expect_true(!r.diagnostics[0].suggested_fix.empty(), "Expected suggested fix");
}

void test_type_mismatch_error() {
    auto r = run_pnh_source(
        "port: int = \"8080\"\n"
    );
    expect_true(!r.ok, "Expected type mismatch to fail");
    expect_true(r.diagnostics[0].code == "PNH-E202", "Expected PNH-E202");
}

void test_functions_and_recursion() {
    auto r = run_pnh_source(
        "def fib(n: int) as int:\n"
        "    if n <= 1:\n"
        "        return n\n"
        "    return fib(n - 1) + fib(n - 2)\n"
        "print(fib(7))\n"
    );
    expect_true(r.ok, "Expected fib(7) to succeed");
    expect_true(r.stdout_text == "13\n", "Expected '13\\n', got: " + r.stdout_text);
}

void test_one_liner_func() {
    auto r = run_pnh_source(
        "def double(x: int) as int => x * 2\n"
        "print(double(21))\n"
    );
    expect_true(r.ok, "Expected one-liner def to succeed");
    expect_true(r.stdout_text == "42\n", "Expected '42\\n'");
}

void test_for_range_and_interp() {
    auto r = run_pnh_source(
        "sum = 0\n"
        "for i in 1..5:\n"
        "    sum += i\n"
        "print(\"sum={sum}\")\n"
    );
    expect_true(r.ok, "Expected loop + fstring to succeed");
    expect_true(r.stdout_text == "sum=10\n", "Expected 'sum=10\\n', got: " + r.stdout_text);
}

void test_lists_and_structs() {
    auto r = run_pnh_source(
        "struct Point:\n"
        "    x: int\n"
        "    y: int\n"
        "p = Point(3, 4)\n"
        "arr = [p.x, p.y]\n"
        "print(len(arr))\n"
        "print(arr[0] + arr[1])\n"
    );
    expect_true(r.ok, "Expected struct & list test to succeed");
    expect_true(r.stdout_text == "2\n7\n", "Expected '2\\n7\\n', got: " + r.stdout_text);
}

void test_try_catch() {
    auto r = run_pnh_source(
        "try:\n"
        "    x = 10 / 0\n"
        "catch err:\n"
        "    print(\"caught: {err}\")\n"
    );
    expect_true(r.ok, "Expected try/catch to catch division by zero");
    expect_true(r.stdout_text.find("caught:") != std::string::npos, "Expected caught message");
}

void test_while_break_continue() {
    auto r = run_pnh_source(
        "i = 0\n"
        "acc = 0\n"
        "while i < 10:\n"
        "    i += 1\n"
        "    if i % 2 == 0:\n"
        "        continue\n"
        "    if i > 6:\n"
        "        break\n"
        "    acc += i\n"
        "print(acc)\n"
    );
    expect_true(r.ok, "Expected while/break/continue to succeed");
    expect_true(r.stdout_text == "9\n", "Expected 1+3+5 = 9, got: " + r.stdout_text);
}

void test_bytecode_vm_and_pnhc_roundtrip() {
    std::string src =
        "def fib(n: int) as int:\n"
        "    if n <= 1:\n"
        "        return n\n"
        "    return fib(n - 1) + fib(n - 2)\n"
        "sum = 0\n"
        "for i in 1..6:\n"
        "    sum += i\n"
        "print(\"fib={fib(8)},sum={sum}\")\n";

    pnh::DiagnosticEngine diag;
    pnh::Lexer lexer(src, "<vm_test>", diag);
    auto tokens = lexer.tokenize();
    expect_true(!diag.has_errors(), "Lexer failed");
    pnh::Parser parser(std::move(tokens), diag);
    auto prog = parser.parse();
    expect_true(!diag.has_errors(), "Parser failed");

    pnh::BytecodeCompiler compiler(diag);
    pnh::FunctionProto main_fn;
    expect_true(compiler.compile(prog, main_fn), "Bytecode compile failed");

    std::string pnhc_path = "build/test_roundtrip.pnhc";
    expect_true(pnh::save_bytecode(pnhc_path, main_fn), "Failed to save .pnhc");

    pnh::FunctionProto loaded_fn;
    expect_true(pnh::load_bytecode(pnhc_path, loaded_fn), "Failed to load .pnhc");

    std::ostringstream oss;
    auto* old_buf = std::cout.rdbuf(oss.rdbuf());
    pnh::VirtualMachine vm(diag);
    bool ok = vm.run(loaded_fn);
    std::cout.rdbuf(old_buf);

    std::filesystem::remove(pnhc_path);
    expect_true(ok && !diag.has_errors(), "VM execution failed");
    expect_true(oss.str() == "fib=21,sum=15\n", "Expected 'fib=21,sum=15\\n', got: " + oss.str());
}

void test_machine_and_region_and_fast_def() {
    auto r = run_pnh_source(
        "use machine\n"
        "fast def add(a: int, b: int) as int => a + b\n"
        "region mem:\n"
        "    cores = machine.cpu_cores()\n"
        "    print(cores > 0 and add(2, 3) == 5)\n"
    );
    expect_true(r.ok, "Expected machine + region + fast def to succeed");
    expect_true(r.stdout_text == "true\n", "Expected 'true\\n', got: " + r.stdout_text);
}

void test_string_standard_library() {
    auto r = run_pnh_source(
        "use str\n"
        "text = str.trim(\"  Hello PNH  \" )\n"
        "print(str.upper(text))\n"
        "print(str.lower(text))\n"
        "print(str.contains(text, \"PNH\"))\n"
        "print(str.starts_with(text, \"Hello\"))\n"
        "print(str.ends_with(text, \"PNH\"))\n"
        "print(str.replace(text, \"PNH\", \"World\"))\n"
        "parts = str.split(\"red,green,blue\", \",\")\n"
        "print(parts)\n"
        "print(str.join(parts, \" | \"))\n"
    );
    expect_true(r.ok, "Expected string standard library calls to succeed");
    expect_true(r.stdout_text == "HELLO PNH\nhello pnh\ntrue\ntrue\ntrue\nHello World\n[red, green, blue]\nred | green | blue\n",
                "Unexpected string module output: " + r.stdout_text);
    auto invalid = run_pnh_source("use str\nprint(str.split(\"abc\", \"\"))\n");
    expect_true(!invalid.ok && !invalid.diagnostics.empty(), "Expected empty split separator to fail safely");
}
void test_math_standard_library() {
    auto r = run_pnh_source(
        "use math\n"
        "print(math.sqrt(81))\n"
        "print(math.pow(2, 10))\n"
        "print(math.round(2.6))\n"
        "print(math.clamp(12, 0, 10))\n"
        "print(math.sin(math.pi / 2))\n"
        "print(math.log(math.e))\n"
    );
    expect_true(r.ok, "Expected math standard library calls to succeed");
    expect_true(r.stdout_text == "9\n1024\n3\n10\n1\n1\n", "Unexpected math module output: " + r.stdout_text);

    auto invalid = run_pnh_source("use math\nprint(math.sqrt(-1))\n");
    expect_true(!invalid.ok && !invalid.diagnostics.empty(), "Expected math.sqrt negative input to fail safely");
}
void test_cpu_vector_and_parallel_operations() {
    auto r = run_pnh_source(
        "use machine\n"
        "a = [1, 2, 3, 4, 5, 6]\n"
        "b = [10, 20, 30, 40, 50, 60]\n"
        "print(machine.vector_add(a, b))\n"
        "print(machine.vector_mul(a, b))\n"
        "print(machine.dot(a, b))\n"
        "print(machine.parallel_sum(a, 2))\n"
        "many = []\n"
        "for i in 0..1100:\n"
        "    push(many, 1)\n"
        "print(machine.parallel_sum(many, 4))\n"
        "print(machine.simd_backend())\n"
    );
    expect_true(r.ok, "Expected CPU operations to succeed");
    expect_true(r.stdout_text.find("[11, 22, 33, 44, 55, 66]\n[10, 40, 90, 160, 250, 360]\n910\n21\n") == 0,
                "Expected vector add/multiply, dot product, and parallel sum results; got: " + r.stdout_text);
    expect_true(r.stdout_text.find("1100\n") != std::string::npos, "Expected the large-input parallel fallback to sum correctly");
    expect_true(r.stdout_text.ends_with("avx2\n") || r.stdout_text.ends_with("scalar\n"),
                "Expected a recognized SIMD backend; got: " + r.stdout_text);
}

void test_bytecode_vm_maps_and_checked_indexing() {
    const std::string src =
        "record = {\"first\": 1}\n"
        "print(record[\"first\"])\n"
        "record[\"second\"] = 2\n"
        "print(record[\"second\"])\n"
        "items = [3, 4]\n"
        "def index_value():\n"
        "    print(\"value\")\n"
        "    return 9\n"
        "def index_target():\n"
        "    print(\"target\")\n"
        "    return items\n"
        "index_target()[1] = index_value()\n"
        "print(items[1])\n"
        "print(\"abc\"[1])\n";

    pnh::DiagnosticEngine diag;
    pnh::Lexer lexer(src, "<vm_map_test>", diag);
    auto tokens = lexer.tokenize();
    expect_true(!diag.has_errors(), "Map test lexer failed");
    pnh::Parser parser(std::move(tokens), diag);
    auto prog = parser.parse();
    expect_true(!diag.has_errors(), "Map test parser failed");

    pnh::BytecodeCompiler compiler(diag);
    pnh::FunctionProto main_fn;
    expect_true(compiler.compile(prog, main_fn), "Map bytecode compilation failed");

    const std::string bytecode_path = "build/test_maps_roundtrip.pnhc";
    expect_true(pnh::save_bytecode(bytecode_path, main_fn), "Failed to save map bytecode");
    pnh::FunctionProto loaded_fn;
    expect_true(pnh::load_bytecode(bytecode_path, loaded_fn), "Failed to load map bytecode");

    std::ostringstream oss;
    auto* old_buf = std::cout.rdbuf(oss.rdbuf());
    pnh::VirtualMachine vm(diag);
    bool ok = vm.run(loaded_fn);
    std::cout.rdbuf(old_buf);
    std::filesystem::remove(bytecode_path);
    expect_true(ok && !diag.has_errors(), "Map bytecode VM execution failed");
    expect_true(oss.str() == "1\n2\nvalue\ntarget\n9\nb\n", "Unexpected map/list/string VM output: " + oss.str());
}

void test_bytecode_vm_rejects_invalid_list_indices() {
    const auto run_invalid_index = [](const std::string& src) {
        pnh::DiagnosticEngine diag;
        pnh::Lexer lexer(src, "<vm_index_bounds_test>", diag);
        auto tokens = lexer.tokenize();
        expect_true(!diag.has_errors(), "Index bounds test lexer failed");
        pnh::Parser parser(std::move(tokens), diag);
        auto prog = parser.parse();
        expect_true(!diag.has_errors(), "Index bounds test parser failed");
        pnh::BytecodeCompiler compiler(diag);
        pnh::FunctionProto main_fn;
        expect_true(compiler.compile(prog, main_fn), "Index bounds bytecode compilation failed");
        pnh::VirtualMachine vm(diag);
        expect_true(!vm.run(main_fn), "Expected invalid list index to stop VM execution");
        expect_true(diag.has_errors() && diag.diagnostics().front().code == "PNH-E310",
                    "Expected PNH-E310 for invalid list index");
    };

    run_invalid_index("items = [1]\nprint(items[-1])\n");
    run_invalid_index("items = [1]\nprint(items[1])\n");
}

void test_tensor_matmul_and_relu() {
    auto r = run_pnh_source(
        "use tensor\n"
        "x = tensor.from([[1.0, 2.0], [3.0, -5.0]])\n"
        "w = tensor.ones(2, 2)\n"
        "y = tensor.relu(x @ w)\n"
        "print(tensor.sum(y))\n"
    );
    expect_true(r.ok, "Expected tensor matmul + relu to succeed");
    expect_true(r.stdout_text == "6\n", "Expected '6\\n', got: " + r.stdout_text);
}

void test_tensor_core_operations() {
    auto r = run_pnh_source(
        "use tensor\n"
        "x = tensor.from([[1.0, 2.0], [3.0, 4.0]])\n"
        "print(tensor.to_list(tensor.transpose(x)))\n"
        "print(tensor.to_list(tensor.matmul(x, tensor.from([[1.0, 0.0], [0.0, 1.0]]))))\n"
        "print(tensor.mean(x))\n"
        "print(tensor.sum(tensor.softmax(x)))\n"
        "print(tensor.to_list(tensor.sigmoid(tensor.from([[-1000.0, 0.0, 1000.0]]))))\n"
        "scores = tensor.from([[3.0, 1.0], [1.0, 3.0]])\n"
        "targets = tensor.from([[1.0, 0.0], [0.0, 1.0]])\n"
        "print(tensor.argmax(scores))\n"
        "print(tensor.cross_entropy(scores, targets))\n"
        "predicted = tensor.from([[1.0, 2.0], [3.0, 4.0]])\n"
        "actual = tensor.from([[1.0, 1.0], [2.0, 2.0]])\n"
        "print(tensor.mse_loss(predicted, actual))\n"
        "large_a = tensor.ones(128, 128)\n"
        "large_b = tensor.ones(128, 128)\n"
        "print(tensor.mean(tensor.matmul(large_a, large_b)))\n"
        "print(tensor.mae_loss(predicted, actual))\n"
    );
    expect_true(r.ok, "Expected tensor core operations to succeed");
    expect_true(r.stdout_text == "[[1, 3], [2, 4]]\n[[1, 2], [3, 4]]\n2.5\n2\n[[0, 0.5, 1]]\n[0, 1]\n0.126928\n1.5\n128\n1\n",
                "Unexpected tensor core output: " + r.stdout_text);
}
void test_fs_read_write() {
    auto r = run_pnh_source(
        "use fs\n"
        "fs.write(\"build/test_fs.txt\", \"pnh_ok\")\n"
        "print(fs.read(\"build/test_fs.txt\"))\n"
    );
    std::filesystem::remove("build/test_fs.txt");
    expect_true(r.ok, "Expected fs read/write to succeed");
    expect_true(r.stdout_text == "pnh_ok\n", "Expected 'pnh_ok\\n', got: " + r.stdout_text);
}

void test_integer_overflow_is_reported() {
    auto overflow = run_pnh_source("value = 9223372036854775807 + 1\n");
    expect_true(!overflow.ok && !overflow.diagnostics.empty(), "Expected int64 addition overflow to fail safely");
    expect_true(overflow.diagnostics.front().code == "PNH-E317", "Expected PNH-E317 for integer overflow");

    auto abs_min = run_pnh_source("value = -9223372036854775807 - 1\nprint(abs(value))\n");
    expect_true(!abs_min.ok && !abs_min.diagnostics.empty(), "Expected abs(INT64_MIN) to fail safely");
    expect_true(abs_min.diagnostics.front().code == "PNH-E317", "Expected PNH-E317 for abs(INT64_MIN)");

    auto float_range = run_pnh_source("value = int(9223372036854775808.0)\n");
    expect_true(!float_range.ok && !float_range.diagnostics.empty(), "Expected out-of-range float conversion to fail");
    expect_true(float_range.diagnostics.front().code == "PNH-E306", "Expected PNH-E306 for float conversion range");
}

void test_type_checker_checks_function_arguments() {
    auto missing = run_pnh_source(
        "def add(a: int, b: int) as int:\n"
        "    return a + b\n"
        "print(add(1))\n");
    expect_true(!missing.ok && !missing.diagnostics.empty(), "Expected type checker to reject missing function arguments");
    expect_true(missing.diagnostics.front().code == "PNH-E210", "Expected PNH-E210 for wrong argument count");

    auto wrong_type = run_pnh_source(
        "def add(a: int) as int:\n"
        "    return a\n"
        "print(add(\"text\"))\n");
    expect_true(!wrong_type.ok && !wrong_type.diagnostics.empty(), "Expected type checker to reject wrong argument types");
    expect_true(wrong_type.diagnostics.front().code == "PNH-E211", "Expected PNH-E211 for wrong argument type");
}

void test_vm_rejects_malformed_bytecode_and_checks_arithmetic() {
    {
        pnh::FunctionProto malformed;
        malformed.name = "malformed";
        malformed.chunk = std::make_shared<pnh::Chunk>();
        malformed.chunk->write_u8(255, 1);
        pnh::DiagnosticEngine diag;
        pnh::VirtualMachine vm(diag);
        expect_true(!vm.run(malformed), "Expected VM to reject unknown opcode");
        expect_true(diag.has_errors(), "Expected malformed bytecode diagnostic");
    }
    {
        pnh::FunctionProto malformed;
        malformed.name = "truncated";
        malformed.chunk = std::make_shared<pnh::Chunk>();
        malformed.chunk->write_op(pnh::OpCode::Const, 1);
        malformed.chunk->write_u8(0, 1);
        pnh::DiagnosticEngine diag;
        pnh::VirtualMachine vm(diag);
        expect_true(!vm.run(malformed), "Expected VM to reject truncated operands");
        expect_true(diag.has_errors(), "Expected truncated bytecode diagnostic");
    }
    {
        pnh::FunctionProto malformed;
        malformed.name = "oversized";
        malformed.chunk = std::make_shared<pnh::Chunk>();
        pnh::DiagnosticEngine diag;
        pnh::Lexer lexer("x = 9223372036854775807 + 1\n", "<vm_overflow>", diag);
        auto tokens = lexer.tokenize();
        pnh::Parser parser(std::move(tokens), diag);
        auto program = parser.parse();
        pnh::BytecodeCompiler compiler(diag);
        expect_true(compiler.compile(program, malformed), "Could not compile VM overflow input");
        pnh::VirtualMachine vm(diag);
        expect_true(!vm.run(malformed), "Expected VM integer overflow to fail safely");
        expect_true(diag.has_errors(), "Expected VM integer overflow diagnostic");
    }
}

void test_bytecode_reader_rejects_oversized_sections() {
    const std::string path = "build/test_oversized_bytecode.pnhc";
    std::ofstream out(path, std::ios::binary);
    const char magic[4] = {'P', 'N', 'H', 'C'};
    const uint32_t version = 2;
    const uint32_t empty_name_size = 0;
    const int32_t arity = 0;
    const uint32_t oversized_code = 16U * 1024U * 1024U + 1U;
    out.write(magic, sizeof(magic));
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));
    out.write(reinterpret_cast<const char*>(&empty_name_size), sizeof(empty_name_size));
    out.write(reinterpret_cast<const char*>(&arity), sizeof(arity));
    out.write(reinterpret_cast<const char*>(&oversized_code), sizeof(oversized_code));
    out.close();

    pnh::FunctionProto loaded;
    expect_true(!pnh::load_bytecode(path, loaded), "Expected bytecode reader to reject oversized code section");
    std::filesystem::remove(path);
}

void test_web_module_validates_inputs() {
    auto bad_port = run_pnh_source(
        "use web\n"
        "web.get(\"127.0.0.1\", 70000, \"/\")\n");
    expect_true(!bad_port.ok && !bad_port.diagnostics.empty(), "Expected web.get to reject ports outside TCP range");

    auto extra_arg = run_pnh_source(
        "use web\n"
        "web.get(\"127.0.0.1\", 80, \"/\", \"extra\")\n");
    expect_true(!extra_arg.ok && !extra_arg.diagnostics.empty(), "Expected web.get to reject extra arguments");

    auto injected_path = run_pnh_source(
        "use web\n"
        "web.get(\"127.0.0.1\", 80, \"/\\r\\nInjected: yes\")\n");
    expect_true(!injected_path.ok && !injected_path.diagnostics.empty(), "Expected web.get to reject header-injected paths");
}

} // namespace

int main() {
    std::cout << "=== PNH v0.4.0-alpha Test Suite ===\n";
    RUN_TEST("Variables & Arithmetic (x = 10)", test_variables_and_arithmetic);
    RUN_TEST("Constant Reassignment Error (PNH-E203)", test_const_error_code);
    RUN_TEST("Type Mismatch Error (PNH-E202)", test_type_mismatch_error);
    RUN_TEST("Functions & Recursion (def ... as ...)", test_functions_and_recursion);
    RUN_TEST("One-Liner Function (=>)", test_one_liner_func);
    RUN_TEST("For Range & String Interpolation", test_for_range_and_interp);
    RUN_TEST("Lists & Structs", test_lists_and_structs);
    RUN_TEST("Try/Catch Runtime Error Handling", test_try_catch);
    RUN_TEST("While / Break / Continue", test_while_break_continue);
    RUN_TEST("Bytecode VM & .pnhc Binary Roundtrip", test_bytecode_vm_and_pnhc_roundtrip);
    RUN_TEST("Machine + Region + Fast Def", test_machine_and_region_and_fast_def);
    RUN_TEST("String Standard Library", test_string_standard_library);
    RUN_TEST("Math Standard Library", test_math_standard_library);
    RUN_TEST("CPU Vector / SIMD / Parallel Operations", test_cpu_vector_and_parallel_operations);
    RUN_TEST("Bytecode VM Maps + Indexed Assignment", test_bytecode_vm_maps_and_checked_indexing);
    RUN_TEST("Bytecode VM Rejects Invalid List Indices", test_bytecode_vm_rejects_invalid_list_indices);
    RUN_TEST("Tensor MatMul (@) & ReLU", test_tensor_matmul_and_relu);
    RUN_TEST("Tensor Core Operations", test_tensor_core_operations);
    RUN_TEST("File System (fs.read / fs.write)", test_fs_read_write);
    RUN_TEST("Checked Integer Overflow", test_integer_overflow_is_reported);
    RUN_TEST("Function Call Type Checking", test_type_checker_checks_function_arguments);
    RUN_TEST("VM Malformed Bytecode + Overflow", test_vm_rejects_malformed_bytecode_and_checks_arithmetic);
    RUN_TEST("Bytecode Resource Limits", test_bytecode_reader_rejects_oversized_sections);
    RUN_TEST("Web Module Input Validation", test_web_module_validates_inputs);

    std::cout << "Summary: " << tests_passed << "/" << tests_run << " passed.\n";
    return (tests_passed == tests_run) ? 0 : 1;
}


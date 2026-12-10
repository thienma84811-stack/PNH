$ErrorActionPreference = "Stop"

New-Item -ItemType Directory -Force -Path "build" | Out-Null

$coreSources = @(
    "src/common/diagnostic.cpp",
    "src/lexer/lexer.cpp",
    "src/parser/parser.cpp",
    "src/sema/type_checker.cpp",
    "src/interp/interpreter.cpp",
    "src/runtime/modules.cpp",
    "src/vm/compiler.cpp",
    "src/vm/vm.cpp",
    "src/vm/bytecode_io.cpp"
)

$flags = @("-std=c++20", "-Wall", "-Wextra", "-O2", "-Isrc")
$libs = @("-lws2_32")

Write-Host "Building build/pnh.exe..."
& g++ @flags @coreSources "src/cli/main.cpp" @libs -o "build/pnh.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Building build/pnh_tests.exe..."
& g++ @flags @coreSources "tests/test_main.cpp" @libs -o "build/pnh_tests.exe"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Build succeeded!"

# PNH Programming Language — Architecture

**Codename:** Black Panther  
**Mascot:** Báo đen (Black Panther)  
**Project goal:** An easy-to-learn general-purpose language focused on reliable systems programming and practical data processing. Performance goals have not been established by comparative benchmarks.

---

## 1. Environment & Implementation Language Choice

- **Development environment:** The current build script targets Windows and calls `g++` with C++20 flags; it links Winsock with `-lws2_32`.
- **Core toolchain implementation:** The production lexer, parser, type checker, interpreter, bytecode compiler, VM, and host modules are implemented in **C++20**.
- **Primary executable:** `build/pnh.exe`. The current CLI supports `run`, `build`, `check`, `repl`, `--version`, and `--help`. The separate `build/pnh_tests.exe` test program is built by `build.ps1`; `pnh test`, formatting, and package commands are not currently implemented.

---

## 2. Target Layered Architecture

This diagram describes the intended architecture, not a claim that every layer is implemented. The current production compiler, interpreter, VM, and host modules are written in C++20. See `PROJECT_STATUS.md` and `ROADMAP.md` for implementation status.

```text
+-------------------------------------------------------------------+
|                         PNH CLI (pnh.exe)                         |
|         run | build | repl | test | fmt | check | pkg             |
+-------------------------------------------------------------------+
|                        Frontend Pipeline                          |
|  Source (.pnh) -> Lexer -> Parser -> AST -> Semantic & Type Check |
|  Diagnostics Engine (Error Code, File, Line, Col, Cause, Fix)     |
+-------------------------------------------------------------------+
|                    Execution & Compilation                        |
|  Phase 1: Tree-Walking / AST Interpreter (Fast iteration)         |
|  Phase 2: Bytecode Compiler + Register/Stack Virtual Machine      |
|  Phase 3+: Native/C-backend & JIT + Optimization Passes           |
+-------------------------------------------------------------------+
|                         PNH Runtime Core                          |
|  Hybrid Memory Manager (ARC + Ownership/Borrow + Arena regions)   |
|  Concurrency Scheduler (Threads, Async Event Loop / IOCP / epoll) |
|  FFI Bridge (C/C++ ABI, Python, JS/Node, Java, PHP)               |
+-------------------------------------------------------------------+
|                    Domain Engines & Stdlib                        |
|  Networking: TCP/UDP, HTTP/HTTPS, WebSocket, Async Server, TLS    |
|  Data & Numerical Computing: Tensor Ops, CPU backends            |
+-------------------------------------------------------------------+
```

---

## 3. Directory Layout

```text
PNH/
├── src/
│   ├── cli/          # CLI entrypoint & command routing
│   ├── common/       # SourceLocation, Diagnostics, Error codes
│   ├── lexer/        # Tokenizer (indentation-aware, UTF-8)
│   ├── parser/       # Recursive-descent / Pratt parser & AST
│   ├── sema/         # Type inference, symbol table, ownership checks
│   ├── interp/       # Phase 1 AST interpreter
│   ├── vm/           # Phase 2 Bytecode & Virtual Machine
│   └── runtime/      # Memory manager, stdlib builtins, FFI, networking
├── std/              # PNH Standard Library (.pnh modules)
├── tests/            # Unit & integration test suites
├── examples/         # Runnable .pnh example programs
├── docs/             # Language spec, syntax proposal, guides
├── build/            # Compiled binaries (gitignored)
├── ARCHITECTURE.md
├── ROADMAP.md
├── PROJECT_STATUS.md
├── TEST_REPORT.md
├── KNOWN_ISSUES.md
└── CHANGELOG.md
```

---

## 4. Key Architectural Decisions Log

| ID | Decision | Rationale |
|----|----------|-----------|
| ADR-001 | Implement PNH compiler/VM in C++20 (`g++ 16.2.0`) | Native performance, zero external runtime dependencies, direct C/C++/CUDA/OS socket integration. |
| ADR-002 | Unified `pnh` CLI binary | Keeps developer UX simple (`pnh run file.pnh`, `pnh test`, `pnh build`). |
| ADR-003 | Rich structured diagnostics from day one | Every error carries Error Code (`PNH-Exxx`), file, line, column, cause, and suggested fix. |
| ADR-004 | Hybrid Memory Management | Automatic Reference Counting (ARC) for ergonomics + explicit `own`/`arena` scopes for predictable memory use. |

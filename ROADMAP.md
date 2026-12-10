# PNH Roadmap (Codename: Black Panther)

## Phase 1 – PNH Foundation (Completed)
- [x] Syntax Specification (`docs/SYNTAX_PROPOSAL.md`; current draft v0.4)
- [x] Project structure, `build.ps1`, and Diagnostics Engine
- [x] Lexer (tokens, indentation, string interpolation, comments, spans)
- [x] Parser & AST (expressions, control flow, functions, structs, try/catch)
- [x] Basic Type System & Type Inference
- [x] Semantic Analysis & Error Reporting (`Code`, `File`, `Line`, `Col`, `Cause`, `Suggested Fix`)
- [x] Tree-Walking Interpreter + REPL (`pnh.exe`)
- [x] Phase 1 Unit & Integration Tests (9/9 passing)

## Phase 2 – PNH Compiler & VM
- [x] Bytecode Instruction Set Architecture (ISA)
- [x] Bytecode Compiler (AST -> Bytecode)
- [x] Virtual Machine (Stack/Register execution)
- [ ] Core Standard Library (`fs`, `machine`, `tensor`, `web`, `memory`, `color`, `image`, `math`, `str`, `random`, and `stats` exist with varying interpreter/VM support; `io`, `sys`, and `json` remain planned)

## Phase 3 – Core Engine
- [ ] Hybrid Memory Management (ARC + Ownership/Lifetime checks + Arena)
- [ ] Multithreading & Async Concurrency Runtime (a narrow `machine.parallel_sum` host API is prototyped; no general task/scheduler runtime yet)
- [ ] Optimization Passes (constant folding, dead code elimination, inline caching)
- [x] OOP foundation: `class`, typed fields, instance methods, automatic `self`, dot access (tree-walking interpreter; VM support pending)
- [ ] Traits, inheritance, closures, higher-order functions, and generics

## Phase 4 – Networking Engine
- [ ] TCP/UDP Sockets (Sync & Async)
- [ ] HTTP/HTTPS Server & Client
- [ ] WebSocket & REST API Router
- [ ] Network Security (TLS, Auth middleware, Rate limiting)

## Phase 5 – Data and Numerical Computing
- [ ] Expand tensor operations and support N-dimensional arrays
- [ ] Cross-platform image codecs and VM support (basic RGB/PPM drawing primitives currently exist in the interpreter)
- [ ] Data processing utilities and portable CPU optimization
- [ ] Evaluate optional GPU acceleration after portable backends and benchmarks are established

## Phase 6 – Ecosystem
- [ ] `pnh pkg` Package Manager
- [ ] Testing Framework (`pnh test`) & Formatter (`pnh fmt`)
- [ ] Basic Debugger & VS Code Extension

## Phase 7 – Advanced Platform
- [ ] Cloud & Container Integration
- [ ] Distributed Systems Primitives
- [ ] WebAssembly, Mobile (Android/iOS), Embedded targets

## Phase 8 – Release
- [ ] Full Documentation Website
- [ ] Verified Benchmarks & Security Review
- [ ] Regression Suite & Installer Packages
- [ ] PNH v1.0 Release Candidate

## Phase 9 – Self-hosting & Independence (Started)
- [x] PNH-written experimental bootstrap lexer (`bootstrap/lexer.pnh`; C++ host I/O still required)
- [x] PNH-written expression parser prototype with precedence, calls, indexing, and member access (`bootstrap/expression_parser.pnh`)
- [ ] Combine bootstrap lexer/parser and expand to full PNH syntax
- [ ] PNH parser and AST implementation with parity checks against the C++ frontend
- [x] Versioned PNH bytecode format v2 with v1 read compatibility
- [ ] Reproducible self-builds and stable bytecode compatibility policy
- [ ] PNH VM and host ABI for platform services
- [ ] Remove C++ bootstrap only after clean two-stage builds pass on supported platforms
- [ ] Publish comparable PNH/Python/Rust/C++ performance and memory benchmarks

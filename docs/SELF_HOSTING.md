# PNH self-hosting plan

## Goal

Make PNH build and run without requiring a C++ compiler on end-user machines, then replace C++ implementation layers with PNH implementations where performance and platform access allow. C++ remains the bootstrap host until PNH can compile and execute its own compiler reliably.

## Current boundary

The parser, type checker, tree-walking interpreter, bytecode compiler, VM, and most runtime modules are C++ today. `.pnhc` files are portable PNH bytecode, but the VM that executes them is still a C++ program. The class and managed-pointer additions also currently run through the C++ interpreter.

## Staged migration

1. **Bootstrap frontend in PNH:** implement and cross-check a PNH lexer, then parser and AST utilities in `bootstrap/`. Keep the C++ frontend as a reference until both agree on a conformance corpus.
2. **Self-hosted bytecode compiler:** emit the existing `.pnhc` format from PNH. Version the format and maintain golden fixtures before replacing the C++ compiler.
3. **Self-hosted VM/runtime:** implement the bytecode VM in PNH and validate identical outputs and errors against the C++ VM. Keep platform-specific operations behind a small, documented host ABI.
4. **Two-stage bootstrap:** release a trusted seed compiler/runtime; use it to build PNH compiler/runtime sources; rebuild and compare outputs. Only remove the C++ bootstrap after reproducible builds pass on supported platforms.
5. **Performance work:** establish a benchmark suite for PNH, Python, Rust, and C++ workloads. Optimize with profiles and publish compiler flags, hardware, correctness checks, and results. Do not claim a speed ranking without comparable measurements.

## Bootstrap lexer milestone

`bootstrap/lexer.pnh` is the first PNH-written frontend component. It scans ASCII identifiers, numbers, strings, operators, comments, newlines, and four-space indentation using PNH functions/classes and the existing `fs` host module. It is an experimental first step: string slicing and filesystem I/O still depend on the current runtime, and it is not yet the production lexer.

## Exit criteria for removing C++

- Compiler and VM sources build from a clean checkout using only the documented seed compiler.
- Rebuilding the compiler with itself produces byte-identical output or a documented deterministic comparison.
- The full conformance suite passes on Windows, Linux, and macOS.
- File, network, and machine services use a stable host ABI with documented fallbacks.
- Benchmarks and memory-safety checks meet published release gates.

## Arithmetic parser milestone

`bootstrap/expression_parser.pnh` is a separate recursive-descent parser written in PNH. It handles integer/name atoms, parentheses, unary minus and `not`, arithmetic, comparisons, and the precedence of `and` and `or`. Postfix parsing builds AST nodes for function calls, argument lists, indexing, and member access. Its AST is nested PNH lists. It remains a learning prototype: it does not parse array literals, decimals, statements, or the full PNH grammar, and it does not yet consume token objects from `bootstrap/lexer.pnh`. See `docs/BOOTSTRAP_EXPRESSION_PARSER.md` for its current grammar, limitations, and verification status.

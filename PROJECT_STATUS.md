# PNH Project Status

**Last Updated:** 2026-12-11
**Current Version:** `0.4.0-alpha` (Codename: Black Panther)  
**Current Phase:** Phase 9 bootstrap – PNH-written lexer prototype; production compiler/runtime still implemented in C++

**Verification scope:** `TEST_REPORT.md` contains historical results and the latest follow-up run. The existing suite passes 24/24 after the VM preflight verifier, stack-effect analysis, loop-scope unwinding, execution limits, and cycle-safe value formatting were added. The algorithm comparison example and self-referential list smoke case also run successfully. Dedicated tests for malformed stack merges and exact resource-limit boundaries are still missing. OOP, managed pointers, image drawing, malformed nested bytecode, and full interpreter/VM feature parity remain incompletely covered.

**Release verification:** `verify.ps1` rebuilds the CLI and test executable, runs the native suite and CLI argument/error checks, then checks and runs every `.pnh` file in `examples/`. Latest result: build succeeded, native tests 24/24, CLI checks 19/19, examples 17/17. Non-runnable proposals are kept in `drafts/`.

## Baseline capabilities recorded by the historical test report
- **PNH language syntax:** `x = 10`, `const`, `port: int = 8080`, `def ... as ...:`, `=>`, `fast def`, `region name:`, `use module`.
- **Built-in assertions:** `assert(condition)` and `assert(condition, "message")` work in the interpreter and VM; a false condition stops execution with a diagnostic.
- **`.pnhc` Bytecode & VM (`src/vm/`):** Compiles source to binary bytecode and executes it on the PNH VM; the PNH executable/runtime is still required.
- **Machine / Hardware Engine (`use machine`):** `machine.os()`, `machine.arch()`, `machine.cpu_cores()`, `machine.memory_mb()`, `machine.clock_ms()`.
- **Numerical Tensor Module (`use tensor`):** `tensor.from`, `tensor.zeros`, `tensor.ones`, `tensor.relu`, `tensor.sum`, `tensor.shape`, native `@` matrix multiplication, same-shape tensor `+`, and interpreter tensor `+` with a shared `1xN` bias row broadcast across a batch.
- **Web / Networking Engine (`use web`):** Real Winsock2 HTTP/1.1 `web.serve_once(port, body)` and `web.get(host, port, path)`.
- **File System (`use fs`):** `fs.read`, `fs.write`, `fs.exists`.
- **Standard math (`use math`):** Scalar constants and an expanded set of arithmetic, angle, rounding, distance, trigonometric, and number-checking functions are implemented for the interpreter with domain and finite-value checks; VM native-module parity remains pending.
- **Standard strings (`use str`):** Trim, ASCII case conversion, search/prefix/suffix checks, replacement, splitting, and joining run through the interpreter; Unicode-aware case conversion and VM parity are pending.
- **Random, statistics, and collections modules:** `use random` supports seeded random values, ranges, selection, shuffle, and sampling; `use stats` provides numeric-list summaries and min-max normalization; `use collections` provides list transforms, search, numeric summaries, and grouping helpers. These currently run through the interpreter only.
- **Additional standard modules:** Added `json`, `csv`, `time`, `uuid`, `base64`, `url`, `hash`, `regex`, `path`, `env`, `log`, `validate`, `text`, `data`, `set`, `queue`, `stack`, `buffer`, and `compress`. APIs are deliberately scoped and interpreter-only; see README for supported operations and missing counterparts.
- **UTF-8 text helpers:** `text` now validates UTF-8 and supports code-point counting, indexing, slicing, splitting, reversing, and conversion from Unicode scalar values. Indexes count code points, not user-perceived grapheme clusters; `examples/text_utf8.pnh` demonstrates Vietnamese text.
- **CPU numeric helpers (`use machine`):** AVX2-dispatched `vector_add`/`vector_mul`/`dot`, scalar fallback, SIMD backend query, and thresholded `parallel_sum` (sequential up to 16,384 values; larger inputs use bounded worker chunks).
- **VM collections:** map literal/lookup/indexed assignment, list indexed assignment, and checked list/string indexing; `.pnhc` v2 writer with v1/v2 reader.

## Added since the historical baseline; verification varies by feature
- **Tensor CPU execution:** `tensor.matmul` uses a cache-tiled sequential kernel for small operations and row-partitioned worker threads for large matrices; host benchmark is in `TEST_REPORT.md`.
- **Batched tensor layers:** interpreter tensor addition can broadcast a `1xN` row across an `MxN` tensor, enabling a shared bias after matrix multiplication; see `examples/batch_linear_layer.pnh`. This operator remains interpreter-only.
- **Tensor validation:** constructors reject negative, non-integer, and oversized dimensions; `tensor.from` validates rectangular numeric input.
- **Explicit bindings:** `let` declares an immutable binding and `var` a mutable binding, both with optional type annotations and required initializers. Legacy inferred assignment declarations remain supported.
- **Color and image prototype:** `color` supports RGB/hex conversion and blending. `image` supports in-memory RGB images, filled and outlined shapes, arbitrary polygons, image crop/resize/blit, lines, pixel access, filters, and PPM saving through the interpreter only; it has no PNG/JPEG codec or VM support yet. The drawing additions are not covered by the historical test report.
- **OOP foundation:** `class` declarations with typed fields, instance methods, automatic `self` binding, and dot access (interpreter).
- **Managed pointers (`use memory`):** heap-owned handles with `alloc`, `read`, and `write`; raw addresses are not exposed.
- **VM maps and CPU kernels:** the existing suite passes 24/24 after the latest VM preflight and runtime-limit changes. The bytecode reader caps file, string, code, constant, and function nesting sizes. Configurable runtime limits cap instructions, stack values, and call frames; aggregate heap use is not capped. The format is host-endian.
- **Build:** current CLI and tests compile from source with g++ 16.2.0, C++20, and -O2; the latest regression suite passes 24/24. See TEST_REPORT.md for scope and limitations.
- **Integer semantics:** signed int64 operations and float-to-int conversion reject overflow with runtime diagnostics in interpreter and VM.
- **Type checking:** direct calls to known functions and struct/class constructors check argument counts and declared parameter types; known non-numeric operands in arithmetic and unary negation now receive static diagnostics. Member calls and builtin/module function signatures remain partial; dynamic `any` values are not rejected by these checks.
- **Typed collections:** `list<T>` and `map<K, V>` annotations infer element types from literals, check compatible assignments and index types, and propagate element types from indexing. These are compile-time checks; dynamic `any` remains allowed and runtime generic enforcement is not implemented.
- **Networking:** the prototype validates port ranges, arguments, paths, request transmission, receive timeouts, and response size; it remains a limited HTTP/1.1 IPv4 client and single-request loopback server without TLS or DNS.
- **Self-hosting prototypes:** The experimental PNH scanner and expression parser still run on the C++ interpreter. The parser builds ASTs for a limited expression subset, including arithmetic, comparisons, boolean operators, calls, indexing, and member access, and now accepts repeated input until blank input or `exit`. Neither replaces or integrates with the production frontend; see `docs/BOOTSTRAP_EXPRESSION_PARSER.md`.



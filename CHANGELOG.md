# Changelog

## [0.4.0-alpha] - 2026-12-09 (Performance, Machine, Tensor, Web & FS Declarations)
### Added
- `fast def`, `region <name>:`, and `use <module>` syntax in Lexer, Parser, TypeChecker, and Interpreter.
- `machine` module (`cpu_cores`, `os`, `arch`, `memory_mb`, `clock_ms`).
- `tensor` numerical module (`from`, `zeros`, `ones`, `relu`, `sum`, `shape`, `@` matrix multiplication, `+` scalar broadcast).
- `web` module (`serve_once`, `get`) backed by Winsock2 (`-lws2_32`).
- `fs` module (`read`, `write`, `exists`).
- `examples/super_pnh.pnh` and expanded test suite (13/13 passing).

## Unreleased
- Tuned `machine.parallel_sum` to keep lists up to 16,384 values sequential, cap worker count by useful chunk size, and validate/convert values once before threaded summation; tiled tensor transpose for cache locality and pre-sized tensor list conversion.
- Added interpreter modules `random` (seed, random, uniform, randint, choice, shuffle, sample) and `stats` (mean, median, variance, stdev, min, max, normalize), with `examples/stdlib_random_stats.pnh`.
- Added 19 interpreter-only standard modules: `json`, `csv`, `time`, `uuid`, `base64`, `url`, `hash`, `regex`, `path`, `env`, `log`, `validate`, `text`, `data`, `set`, `queue`, `stack`, `buffer`, and `compress`. The APIs are small and scoped; for example JSON currently stringifies values, CSV parses a row, and compression provides RLE string encoding.
- Added `examples/ai_variables_50.pnh`, a runnable-style sample with 50 configured, typed variables spanning AI experiment settings, collections, tensors, and evaluation metrics.
- Added generic `list<T>` and `map<K, V>` variable annotations with collection literal inference, numeric widening, typed indexing, and static checks for indexed updates.
- Added compile-time diagnostics for known non-numeric operands in arithmetic expressions and unary negation (`PNH-E212`, `PNH-E213`); dynamic `any` values remain permitted.
- Hardened .pnhc loading with file and section size limits, nesting limits, trailing-data rejection, and VM runtime guards for malformed operands, stack access, calls, and jump bounds.
- Added checked int64 arithmetic, unary negation, bs, division/modulo edge handling, and range-checked float-to-int conversion in interpreter and VM; added typed function-call argument checks.
- Hardened the experimental HTTP module with strict arguments and port/path validation, complete socket writes, receive timeouts, response-size limits, and explicit unsupported-platform errors.
- Expanded regression suite to 24 checks and aligned its displayed version with v0.4.0-alpha; refreshed status and known limitations.
- Added CPU row-chunked tiled `tensor.matmul` for sufficiently large matrices; each worker computes disjoint output rows. Small matrices retain the single-thread cache-tiled path.
- Optimized `machine.parallel_sum`: lists of up to 1024 values use a sequential path to avoid thread startup overhead; larger lists still use worker threads. Added a reproducible timing example.
- Added interpreter `str` module with trim, ASCII case conversion, prefix/suffix/search checks, replace, split, and join; added regression coverage and example.
- Added the interpreter math standard module (`math`) with constants, common scalar functions, finite-input validation, and domain checks. Added an example and regression test coverage.
- Added AVX2-dispatched machine.vector_mul with scalar fallback and CPU regression coverage.
- Added interpreter tensor operations: cache-tiled native CPU matrix multiplication, transpose, list conversion, mean, numerically stable sigmoid, row-wise softmax, row-wise argmax, stable cross-entropy, mean-squared-error and mean-absolute-error calculations; expanded the example and regression coverage.
- Added bytecode VM map literals, indexed map/list assignment, map lookup, string indexing, and checked list/string bounds; bumped `.pnhc` writer to v2 while keeping v1 read support.
- Added CPU kernels to `machine`: AVX2-dispatched vector addition, element-wise multiplication, and dot product, scalar fallback, `simd_backend()`, and multithreaded `parallel_sum()`.
- Added CPU and VM collection regression tests; current suite passes 18/18. Added `examples/cpu_compute.pnh` and `examples/maps_vm.pnh`.
- Added interpreter-only `color` and `image` modules for RGB/hex colors, blending, pixel operations, grayscale/invert, and PPM output.
- Added filled rectangles, triangles, and circles, lines, plus thickness-controlled rectangle and circle outlines for composing general images.
- Added scanline-filled polygons from user-provided point lists, with input and work limits.
- Added interpreter image composition operations: clipped blitting, in-bounds cropping, and nearest-neighbor resizing.
- Added `examples/image_composition.pnh` to show reusable image parts.
- Added a reusable shape gallery example; the Christmas scene is one sample composition rather than a special-case feature.
- Added an image gradient example that reports elapsed interpreter time with `machine.clock_ms()`.
- Converted native module exceptions into source-located PNH runtime diagnostics instead of leaking C++ exceptions.
- Added explicit immutable `let` and mutable `var` declarations with optional type annotations.
- Added `examples/declarations.pnh` and refreshed the syntax proposal and getting-started guide.
- Updated the experimental PNH lexer keyword list and mutability diagnostic to recognize and explain the new declaration forms.
- Hardened tensor constructors against invalid dimensions and allocation-size overflow.
- Made `tensor.from` validate non-empty rectangular 2D input and reject malformed rows.
- Tightened tensor operation arity checks for clearer runtime errors.

- Added interpreter-backed classes with fields, bound instance methods, `self`, and dot access.
- Added safe managed pointer handles through `use memory` (`alloc`, `read`, `write`).
- Added algorithm comparisons for recursion vs dynamic programming, greedy vs DP coin change, and linear vs binary search.
- Started the self-hosting path with `bootstrap/lexer.pnh` and the staged independence plan in `docs/SELF_HOSTING.md`.

- Expanded `bootstrap/expression_parser.pnh` with precedence-aware comparisons and boolean operators, function calls, indexing, and member access AST nodes.
- Corrected `not` precedence and improved malformed-expression reporting in the bootstrap parser.
- Added a repeated-input prompt to the bootstrap expression parser; blank input or `exit` ends the session.
- Added a public-facing README and bootstrap parser grammar notes; clarified implementation status, CLI support, and historical test-report scope.
- Added CPU-feature-dispatched AVX2/FMA accumulation for tensor.matmul contiguous output rows, with AVX2 and scalar fallbacks; recorded matched -O2 benchmark results.


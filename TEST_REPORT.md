# PNH Test Report

**Date:** 2026-12-09  
**Version:** `0.4.0-alpha`  
**Build:** `g++ 16.2.0` (`-std=c++20 -Wall -Wextra -O2 -lws2_32`) via `build.ps1`

This is a historical snapshot of the run recorded below, not verification of the current working tree. Subsequent tensor validation, OOP, managed-pointer, color/image modules, and bootstrap lexer/parser changes are outside its scope.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (`pnh_tests.exe`) | 13 | 13 | 0 | 0 | Core + VM + `.pnhc` + Machine + Tensor + FS |
| Super Demo (`examples/super_pnh.pnh`) | 1 | 1 | 0 | 0 | Verified real OS/CPU/RAM, Tensor `@` + ReLU, FS |

## Follow-up validation: VM collections and CPU kernels

**Date:** 2026-12-09  
**Compiler:** `g++` with `-std=c++20 -Wall -Wextra -O2 -lws2_32`  
**Scope:** Current working tree after map bytecode, checked indexing, AVX2 dispatch, and parallel CPU helpers were added.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (`pnh_tests.exe`) | 16 | 16 | 0 | 0 | Includes VM map save/load, indexed writes, invalid list bounds, CPU vector add/dot, SIMD backend, and parallel sum |
| CLI CPU example (`examples/cpu_compute.pnh --interp`) | 1 | 1 | 0 | 0 | Host reported 8 logical cores and `avx2`; vector add, dot product, and parallel sums produced expected output |
| CLI map example + `.pnhc` v2 build/run | 1 | 1 | 0 | 0 | Map example compiled to bytecode, serialized, loaded, and executed successfully |
| Legacy `.pnhc` v1 load/run | 1 | 1 | 0 | 0 | Existing v1 bytecode loaded and ran with the updated VM |
| Super demo (`examples/super_pnh.pnh --interp`) | 1 | 1 | 0 | 0 | Machine information, tensor operations, and filesystem path |
| Algorithms comparison (`examples/algorithms_compare.pnh --interp`) | 1 | 1 | 0 | 0 | Recursive/DP Fibonacci, greedy/DP coin change, and linear/binary search |

The test suite verifies correctness on this host. It does not establish performance gains, SIMD fallback correctness on other architectures, cross-platform support, or a speed ranking against other languages.

## Follow-up validation: tensor core operations

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, -std=c++20 -Wall -Wextra -O0 -lws2_32  
**Scope:** Native CPU tensor matrix multiplication, tensor conversions and reductions, stable activations, and example execution.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 17 | 17 | 0 | 0 | Includes tensor transpose, native tiled matrix multiplication, mean, softmax normalization, and sigmoid edge values |
| Tensor example (`examples/tensor_numerics.pnh --interp`) | 1 | 1 | 0 | 0 | Printed tensor shape, values, row probabilities, and average |

This run validates correctness on this Windows host. The tiled matrix multiplication has not been benchmarked, so no speedup is claimed. Tensor support remains 2D and interpreter-only.
## Follow-up validation: tensor row operations

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Row-wise argmax and a numerically stable weighted logarithmic loss calculation.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 17 | 17 | 0 | 0 | Tensor core test includes argmax indices and weighted log-loss on a two-row numeric example |
| Tensor example (`examples/tensor_numerics.pnh --interp`) | 1 | 1 | 0 | 0 | Includes row-wise argmax and weighted row-loss calculation |

The loss helper accepts finite values and non-negative target weights with positive total weight per row; it normalizes target weights row-wise and averages loss across rows. This is an educational CPU tensor API.
## Follow-up validation: SIMD vector multiplication

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Element-wise numeric vector multiplication through the machine module.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 17 | 17 | 0 | 0 | CPU test checks vector multiplication as well as add, dot, and parallel sum |
| CPU example (examples/cpu_compute.pnh --interp) | 1 | 1 | 0 | 0 | Expected product values printed using AVX2/scalar kernel |

Correctness was checked on this Windows host. No speedup is claimed; the optimized O2 build and non-AVX2 hardware fallback were not verified in this run.
## Follow-up validation: mean squared difference

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Mean squared element-wise difference over equal-shaped, finite, non-empty tensors, with shape and overflow checks.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 17 | 17 | 0 | 0 | Tensor test verifies the MSE result for a two-row numeric example |
| Tensor example (`examples/tensor_numerics.pnh --interp`) | 1 | 1 | 0 | 0 | Prints weighted row loss and mean squared difference |

This extends the educational 2D CPU tensor API with another loss calculation.
## Follow-up validation: mean absolute difference

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Mean absolute element-wise difference over equal-shaped, finite, non-empty tensors, with shape and overflow checks.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 17 | 17 | 0 | 0 | Tensor test checks MAE alongside MSE and weighted log-loss calculations |
| Tensor example (`examples/tensor_numerics.pnh --interp`) | 1 | 1 | 0 | 0 | Prints weighted row loss, mean squared difference, and mean absolute difference |

The MAE helper reports the mean absolute element-wise difference between two tensors.
## Follow-up validation: math standard module

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Scalar math constants and functions with finite-input, range, and domain validation.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 18 | 18 | 0 | 0 | Includes sqrt, pow, round, clamp, trigonometry, logarithm, and invalid sqrt-domain input |
| Math example (examples/math_core.pnh --interp) | 1 | 1 | 0 | 0 | Uses pi, power, square root, rounding, and clamp |

The math module currently runs through the interpreter host-module path; VM native-module parity has not been added.
## Follow-up validation: string standard module

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Trim, ASCII case conversion, searching, prefix/suffix checks, replacement, split, and join.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 19 | 19 | 0 | 0 | Includes string helpers and rejection of empty split separators |
| String example (examples/string_core.pnh --interp) | 1 | 1 | 0 | 0 | Cleans, splits, joins, uppercases, and replaces text |

The string module treats strings as UTF-8 byte sequences for search/split/replace. Case conversion is ASCII only; Unicode-aware text processing is not provided.
## Follow-up validation: short-input parallel_sum optimization

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O0  
**Scope:** Avoid worker-thread startup for lists of up to 1024 elements; retain parallel reduction for larger lists.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests.exe) | 19 | 19 | 0 | 0 | Exercises sequential reduction and a 1100-item multiworker reduction |
| `bench_parallel_sum.pnh` before optimization | 3 runs | — | — | — | 300 reductions of 128 values: 272.9 ms, 235.2 ms, 250.4 ms (median 250.4 ms) |
| `bench_parallel_sum.pnh` after optimization | 3 runs | — | — | — | Same 300 reductions of 128 values: 5.35 ms, 5.52 ms, 5.48 ms (median 5.48 ms; about 45.7x faster in this microbenchmark) |

Timings are local interpreter microbenchmarks, not cross-language or production performance claims. The default threshold is a conservative fixed value and may vary by CPU and workload. Both compared versions were built with the same compiler and `-O0` flags on the same host; the result applies to this repeated short-list microbenchmark, not all PNH programs. A separate `-O2` build also passed 19/19 tests; its three benchmark runs were 2.07 ms, 2.36 ms, and 1.95 ms (median 2.07 ms), but no matched pre-change `-O2` binary was available for a valid comparison.

## Follow-up validation: CPU chunking for tiled tensor matmul

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O2  
**Scope:** Partition large native 2D tensor matrix multiplication by output rows; keep small matrices single-threaded.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests_final.exe) | 19 | 19 | 0 | 0 | Adds 128x128 threaded matmul correctness check with mean result 128 |
| 384x384 matrix multiplication, 4 repetitions before chunking | 5 runs | — | — | — | 113.45, 123.01, 114.69, 108.59, 116.11 ms; median 114.69 ms |
| 384x384 matrix multiplication, 4 repetitions after chunking | 4 runs | — | — | — | 59.52, 62.97, 61.47, 66.67 ms; median 62.22 ms (about 1.84x faster) |

This benchmark includes matrix multiplication and a mean reduction per result. Both baseline and updated builds use g++ 16.2.0 with `-O2` on the same host, measured in isolated sequential runs. Results are host-specific and do not establish a general speed rank against other languages. Matrices smaller than roughly 1 million multiply-accumulate operations stay on the sequential tiled kernel to avoid thread startup overhead.
## Follow-up validation: AVX2/FMA tensor matmul kernel

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, O2  
**Scope:** Dispatch the contiguous output-row accumulation to AVX2+FMA when both CPU features are available, AVX2 without FMA otherwise, and scalar code on other hosts. This is combined with the existing cache tiling and row-level CPU workers.

| Suite / Check | Total | Passed | Failed | Skipped | Notes |
|---------------|-------|--------|--------|---------|-------|
| Unit & Integration (pnh_tests_fma.exe) | 19 | 19 | 0 | 0 | Run from writable build directory; includes threaded tensor matmul and file/bytecode tests |
| 384x384 matrix multiplication, 4 repetitions before SIMD kernel | 5 runs | — | — | — | 59.62, 58.23, 56.74, 58.73, 75.19 ms; median 58.73 ms |
| 384x384 matrix multiplication, 4 repetitions after SIMD kernel | 5 runs | — | — | — | 23.26, 22.12, 22.58, 25.67, 24.20 ms; median 23.26 ms (about 2.52x faster, 60% lower elapsed time) |

The benchmark includes matmul and a mean reduction per result; both binaries use g++ 16.2.0 with `-O2` on the same host and were measured sequentially in alternating pairs. The result is specific to this 384x384 repeated workload and host. FMA may produce small floating-point rounding differences compared with separate multiply/add. No cross-language ranking or whole-program speed guarantee is implied.

## Follow-up validation: runtime hardening and consistency

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, `-Wall -Wextra -O2`  
**Scope:** Bound bytecode allocations and nesting; reject trailing/corrupt payloads; guard malformed VM instructions, stack operations, local slots, calls, jumps, and integer overflow; align interpreter/VM signed-integer edge behavior; validate direct declared-function arguments and web inputs.

| Suite / Check | Total | Passed | Failed | Notes |
|---------------|-------|--------|--------|-------|
| PNH regression suite (`pnh_tests_auditfix.exe`) | 24 | 24 | 0 | Includes new integer overflow, type-call, malformed VM bytecode, bytecode resource-limit, and HTTP argument/path checks |
| `pnh check` across runnable example files | 17 | 17 | 0 | 2 additional draft files use unfinished compute and async/await syntax |
| CLI smoke check/build/run | 1 | 1 | 0 | `hello.pnh` checked, emitted to `.pnhc`, and ran on the VM |

At the time of this runtime-hardening run, the bytecode format remained host-endian and had no static instruction-boundary verifier or execution fuel limit; those VM protections were added and checked in the follow-up below. Networking remains a limited plain-HTTP IPv4 prototype. This suite does not establish full interpreter/VM parity or production readiness.

## Follow-up validation: VM preflight, execution limits, and cyclic values

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, `-Wall -Wextra -O2` via `build.ps1`  
**Scope:** Rebuild the CLI and test executable after adding bytecode stack-effect/control-flow preflight checks, break/continue local cleanup, VM instruction/stack/call limits, and cycle-safe formatting in both runtimes.

| Suite / Check | Total | Passed | Failed | Notes |
|---------------|-------|--------|--------|-------|
| Build (`build.ps1`) | 2 executables | 2 | 0 | `pnh.exe` and `pnh_tests.exe` compiled successfully |
| PNH regression suite (`pnh_tests.exe`) | 24 | 24 | 0 | All existing unit and integration checks pass |
| Algorithm comparison example on VM | 1 | 1 | 0 | Recursive/DP Fibonacci, nested loops, and `break` executed with expected output |
| Self-referential list smoke run | 2 runtimes | 2 | 0 | VM and interpreter both printed `[[...]]` and exited successfully |

This run does not directly test malformed stack-height merges or exact execution-limit boundaries. Shared-pointer cycles can still retain memory, and aggregate heap use is not capped.

## Release-preparation audit

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, `-Wall -Wextra -O2` via `build.ps1`  
**Scope:** Rebuild current sources, run the full native suite, check runnable examples, execute interpreter/VM examples, and confirm CLI version/help output.

| Suite / Check | Total | Passed | Failed | Notes |
|---------------|-------|--------|--------|-------|
| Build (`build.ps1`) | 2 executables | 2 | 0 | `pnh.exe` and `pnh_tests.exe` compiled successfully |
| PNH regression suite | 24 | 24 | 0 | Full suite passed on this Windows host |
| Runnable `.pnh` syntax/type checks | 17 | 17 | 0 | Non-runnable syntax sketches are stored separately in `drafts/` |
| Runnable non-benchmark examples | 14 | 14 | 0 | VM/interpreter examples completed successfully |
| CLI help and version | 2 | 2 | 0 | Help text was corrected to match actual VM/interpreter and bytecode behavior |
| Beginner guide example | 1 | 1 | 0 | The quick-start snippet prints the expected greeting |
| Markdown relative links | all | pass | 0 | Every checked local Markdown link target exists |

Three benchmark programs were not run as part of this audit. Results are host-specific and do not establish cross-platform support, production readiness, or a general speed ranking. A license has not been selected or added; publishing without one does not grant others permission to reuse the source.

## CLI hardening and full example verification

**Date:** 2026-12-10  
**Compiler:** g++ 16.2.0, C++20, `-Wall -Wextra -O2`  
**Scope:** Validate strict CLI argument handling, controlled output-path failures, and all runnable examples including the benchmark demos.

| Suite / Check | Total | Passed | Failed | Notes |
|---------------|-------|--------|--------|-------|
| Rebuild (`build.ps1`) | 2 executables | 2 | 0 | CLI and native test suite compiled successfully |
| PNH regression suite | 24 | 24 | 0 | Full suite passed |
| CLI smoke checks (`tests/cli_smoke.ps1`) | 19 | 19 | 0 | Covers valid help/version/check, missing args, unknown options, extension validation, extra args, and output-path errors |
| Runnable examples: syntax/type check and execution | 17 | 17 | 0 | Includes all three benchmark demos; non-runnable sketches remain under `drafts/` |
| One-command verification (`verify.ps1`) | 1 | 1 | 0 | Build, tests, CLI smoke checks, and all examples passed |

The Fibonacci benchmark was reduced to fit the VM's documented default instruction budget; it now completes rather than stopping with `PNH-E422`. The benchmark runs are correctness smoke checks, not comparable performance measurements. Cross-platform behavior, untrusted bytecode safety, stable bytecode ABI, and production readiness remain unverified. This full verification supersedes the earlier note above that the benchmark demos had not yet been run.

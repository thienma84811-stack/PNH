# PNH — Black Panther

**A small experimental language for exploring CPU-based data and numerical computing.** PNH is an alpha project: its compiler and runtime are written in C++20, and several modules currently work only in the interpreter. It is a learning and experimentation project, not yet a production-ready or independently verified high-performance alternative.

🌐 **Project page:** [PNH language](https://thienma84811-stack.github.io/PNH/) · [Publishing setup](docs/PUBLISHING.md) · **Start here:** [Vietnamese](docs/GETTING_STARTED.md) · [English](docs/GETTING_STARTED.en.md) · **Contribute:** [CONTRIBUTING.md](CONTRIBUTING.md) · [Growth plan](docs/GROWTH_PLAN.md)

**Guides:** [Getting started (English)](docs/GETTING_STARTED.en.md) · [Hướng dẫn bắt đầu (Tiếng Việt)](docs/GETTING_STARTED.md) · [Syntax proposal (English)](docs/SYNTAX_PROPOSAL.en.md) · [Đề xuất cú pháp (Tiếng Việt)](docs/SYNTAX_PROPOSAL.md)

## New to PNH?

Start with the [Vietnamese guide](docs/GETTING_STARTED.md) or [English guide](docs/GETTING_STARTED.en.md). In short: write instructions in a `.pnh` file, then use `pnh run your_file.pnh` to execute it. For example:

```pnh
name = "Lan"
print("Hello, {name}!")
```

Here, `name` stores text and `print` displays it. The guides explain how to build the runner and introduce variables and functions step by step.

## What is PNH?

PNH is an experimental, general-purpose programming language. Its current focus is making CPU and numerical operations approachable in a small language. It can check source code, run it in an interpreter, or compile supported programs to PNH bytecode and run them in its virtual machine. The production compiler and runtime are currently written in C++20. Some newer features only work in the interpreter.

## Founder

PNH was founded by **ThienLe (14)**, who is developing it as an independent experimental programming-language project.

> **Status: alpha.** PNH is not self-hosting. The production compiler, interpreter, VM, and host modules are written in C++. Some language features are prototypes or interpreter-only. This repository does not currently establish that PNH is faster than C++, Python, or Rust.

## Build on Windows

The checked-in build script expects PowerShell and `g++` on `PATH`; it links against Winsock (`ws2_32`). The current networking implementation uses Winsock, so this setup is Windows-oriented.

```powershell
./build.ps1
```

This creates `build/pnh.exe` and `build/pnh_tests.exe`. Building the test executable does not run it.

Run the regression suite with:

```powershell
./build/pnh_tests.exe
powershell -ExecutionPolicy Bypass -File ./tests/cli_smoke.ps1
```

The first command runs the language/runtime test suite. The second checks CLI argument validation and reports filesystem output errors cleanly.

To rebuild and verify the whole checkout in one step, including every runnable example, use:

```powershell
powershell -ExecutionPolicy Bypass -File .\verify.ps1
```

## Run a program

```powershell
./build/pnh.exe run examples/hello.pnh
./build/pnh.exe check examples/hello.pnh
./build/pnh.exe build examples/hello.pnh -o build/hello.pnhc
./build/pnh.exe run build/hello.pnhc
./build/pnh.exe run examples/maps_vm.pnh
./build/pnh.exe run examples/cpu_compute.pnh --interp
```

`pnh run file.pnh` tries bytecode compilation and execution, then falls back to the tree-walking interpreter if bytecode compilation fails. Use `--interp` to select the interpreter directly. Bytecode (`.pnhc`) is executed by the PNH VM; it still requires the PNH executable.
New bytecode files use format v2. The current VM can also load format v1 files; older PNH executables cannot run v2 files.

## What is implemented

- Core syntax, parsing, type checking, diagnostics, a tree-walking interpreter, and a bytecode VM.
- The bytecode VM supports map literals, lookup, indexed assignment, and checked list/string access. Current tests cover map bytecode round-trip and invalid list indices.
- Variable declarations with `const`, immutable `let`, and mutable `var`; inferred and annotated types are supported for `let`/`var`.
- A small set of host modules for filesystem access, machine information, math, string operations, tensors, HTTP networking, and managed pointer handles. APIs and platform support are limited; see the examples and current source.
- CPU numeric helpers: vector addition and multiplication use AVX2 when available with scalar fallback elsewhere; dot product uses AVX2 when available; `parallel_sum` stays sequential up to 16,384 values and bounds thread count by useful chunk size for larger lists. These early interpreter APIs have no broad speedup guarantee; benchmark results are workload-specific.
- Early numerical tensor APIs: 2D tensors support native CPU matrix multiplication, transpose, list conversion, reductions, elementwise transforms, row-wise operations, and numerical comparison metrics. Matrix multiplication is cache-tiled, partitions large outputs across CPU workers, and dispatches AVX2/FMA row accumulation when supported (AVX2 or scalar fallback otherwise); benchmark results and limitations are recorded in TEST_REPORT.md.
- RGB/hex color helpers and basic in-memory image operations with PPM output. These currently run through the tree-walking interpreter, not the bytecode VM.
- An early class/OOP implementation and managed pointer handles that currently use the interpreter/runtime path; do not assume equivalent VM support.
- Experimental PNH-written bootstrap lexer and expression parser under `bootstrap/`. They are not used by the production compiler and still run on the C++ interpreter.

Try the declaration forms in `examples/declarations.pnh` after building the compiler.
The `color` and `image` modules are general drawing tools: set colors and dimensions with variables, then combine filled and outlined rectangles and circles, triangles, arbitrary polygons, and lines into your own pictures. Images can also be cropped, resized with nearest-neighbor sampling, and composited with `image.blit`. Try `pnh run examples/shape_gallery.pnh --interp` for shapes, `pnh run examples/image_composition.pnh --interp` for reusable image parts, or `pnh run examples/christmas_scene.pnh --interp` as one themed example. The examples save PPM images under `build/`.

The built-in `random` module provides seeded random values, integer ranges, choice, shuffle, and sampling. The `stats` module provides mean, median, population variance, standard deviation, minimum, maximum, and min-max normalization for numeric lists. Try `examples/stdlib_random_stats.pnh`. Both modules currently run through the interpreter.

PNH also includes 19 additional interpreter modules: `json`, `csv`, `time`, `uuid`, `base64`, `url`, `hash`, `regex`, `path`, `env`, `log`, `validate`, `text`, `data`, `set`, `queue`, `stack`, `buffer`, and `compress`. Their current APIs are intentionally small: JSON stringification for primitive values, CSV row parsing, time helpers, UUID v4, Base64 encoding, URL component encoding, FNV-1a 64-bit hashing, regex matching, path helpers, environment reads, logging, basic type checks, text helpers, list batching, stable unique values, queue/stack operations, string byte length, and RLE string encoding. They are interpreter-only; JSON parsing and nested object serialization, Base64 decoding, and general-purpose file compression are not implemented yet.

`regex.is_match` uses the C++ standard backtracking regex engine, so its accepted inputs are deliberately restricted: patterns are limited to 256 bytes, input strings to 64 KiB, alternation and numeric backreferences are rejected, and a pattern may contain at most one quantifier. This reduces common pathological cases but is not a hard real-time guarantee; avoid using it on untrusted patterns.

For typed variable examples, see `examples/typed_collections.pnh`. `examples/ai_variables_50.pnh` shows 50 variables for an AI-style numerical workflow, including experiment settings, typed lists and maps, tensors, and evaluation values. It demonstrates language building blocks and does not train a model.

The runnable programs are in `examples/`. Non-runnable syntax sketches are kept separately in `drafts/` so they are not mistaken for working examples. Project status, known issues, design notes, and planned work are in [PROJECT_STATUS.md](PROJECT_STATUS.md), [KNOWN_ISSUES.md](KNOWN_ISSUES.md), [ARCHITECTURE.md](ARCHITECTURE.md), and [ROADMAP.md](ROADMAP.md). [TEST_REPORT.md](TEST_REPORT.md) separates the historical baseline from follow-up validation and lists each run's scope.

## Self-hosting and performance

The self-hosting plan is documented in [docs/SELF_HOSTING.md](docs/SELF_HOSTING.md). Replacing the C++ bootstrap requires a PNH compiler and VM that can rebuild themselves reliably. Performance comparisons with Python, Rust, and C++ require equivalent workloads, correctness checks, repeatable measurements, and published hardware and compiler settings. No such ranking is claimed here.

## License

PNH is licensed under the MIT License. See [LICENSE](LICENSE) for the full terms.




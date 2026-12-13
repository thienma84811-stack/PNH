# PNH — Black Panther

**PNH is an experimental language for CPU-based numerical computing and early AI workflows.** Its intended niche is making small tensor and data experiments straightforward in one language. PNH is in alpha: the compiler and runtime are written in C++20, several modules are interpreter-only, and it is not yet a production-ready or independently verified high-performance alternative.

🌐 **Project page:** [PNH language](https://thienma84811-stack.github.io/PNH/) · **Start here:** [Vietnamese](docs/GETTING_STARTED.md) · [English](docs/GETTING_STARTED.en.md) · **Share PNH:** [ready-to-post introduction](docs/SHARE.md)

**Guides:** [Getting started (English)](docs/GETTING_STARTED.en.md) · [Hướng dẫn bắt đầu (Tiếng Việt)](docs/GETTING_STARTED.md) · [Syntax proposal (English)](docs/SYNTAX_PROPOSAL.en.md) · [Đề xuất cú pháp (Tiếng Việt)](docs/SYNTAX_PROPOSAL.md)

## New to PNH?

Want to try PNH? On Windows, install PowerShell and `g++` (for example, through MSYS2 UCRT64), then open this repository in PowerShell and run:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
.\build\pnh.exe run examples\hello.pnh
```

The first command builds PNH; the second runs a sample program. Follow the [Vietnamese guide](docs/GETTING_STARTED.md) or [English guide](docs/GETTING_STARTED.en.md) for setup help. You can also start by reading a small program:

```pnh
name = "Lan"
print("Hello, {name}!")
```

Here, `name` stores text and `print` displays it. The guides explain variables and functions step by step.

Use `assert(condition)` to stop when an assumption is false, or pass a message with `assert(condition, "message")`. It works in both the interpreter and bytecode VM. See [`examples/assertions.pnh`](examples/assertions.pnh).

## What is PNH?

PNH is an experimental, general-purpose programming language. Its current focus is making CPU and numerical operations approachable in a small language. It can check source code, run it in an interpreter, or compile supported programs to PNH bytecode and run them in its virtual machine. The production compiler and runtime are currently written in C++20. Some newer features only work in the interpreter.

## Founder

PNH was founded by **ThienLe (14)**, who is developing it as an independent experimental programming-language project.

> **Status: alpha.** PNH is not self-hosting. The production compiler, interpreter, VM, and host modules are written in C++. Some language features are prototypes or interpreter-only. This repository does not currently establish that PNH is faster than C++, Python, or Rust.

New users are welcome to try the examples and report confusing setup steps or reproducible bugs through [GitHub Issues](https://github.com/thienma84811-stack/PNH/issues/new/choose).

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
New bytecode files use format v2 with explicit little-endian numeric fields. The current VM can also load format v1 files; older PNH executables cannot run v2 files. The format has no stable ABI guarantee.

## What is implemented

- Core syntax, parsing, type checking, diagnostics, a tree-walking interpreter, and a bytecode VM.
- The bytecode VM supports map literals, lookup, indexed assignment, and checked list/string access. Current tests cover map bytecode round-trip and invalid list indices.
- Variable declarations with `const`, immutable `let`, and mutable `var`; inferred and annotated types are supported for `let`/`var`.
- A small set of host modules for filesystem access, machine information, math, string operations, tensors, HTTP networking, and managed pointer handles. APIs and platform support are limited; see the examples and current source.
- CPU numeric helpers: vector addition and multiplication use AVX2 when available with scalar fallback elsewhere; dot product uses AVX2 when available; `parallel_sum` stays sequential up to 16,384 values and bounds thread count by useful chunk size for larger lists. These early interpreter APIs have no broad speedup guarantee; benchmark results are workload-specific.
- Early numerical tensor APIs: 2D tensors support native CPU matrix multiplication, transpose, list conversion, reductions, elementwise transforms, row-wise bias broadcasting for tensor addition, and numerical comparison metrics. Matrix multiplication is cache-tiled, partitions large outputs across CPU workers, and dispatches AVX2/FMA row accumulation when supported (AVX2 or scalar fallback otherwise); benchmark results and limitations are recorded in TEST_REPORT.md. The tensor APIs currently run through the interpreter.
- RGB/hex color helpers and basic in-memory image operations with PPM output. These currently run through the tree-walking interpreter, not the bytecode VM.
- An early class/OOP implementation and managed pointer handles that currently use the interpreter/runtime path; do not assume equivalent VM support.
- Experimental PNH-written bootstrap lexer and expression parser under `bootstrap/`. They are not used by the production compiler and still run on the C++ interpreter.

Try the declaration forms in `examples/declarations.pnh` after building the compiler.
The `color` and `image` modules are general drawing tools: set colors and dimensions with variables, then combine filled and outlined rectangles and circles, triangles, arbitrary polygons, and lines into your own pictures. Images can also be cropped, resized with nearest-neighbor sampling, and composited with `image.blit`. Try `pnh run examples/shape_gallery.pnh --interp` for shapes, `pnh run examples/image_composition.pnh --interp` for reusable image parts, or `pnh run examples/christmas_scene.pnh --interp` as one themed example. The examples save PPM images under `build/`.

For the current CPU/AI direction, run `./build/pnh.exe run examples/linear_regression_train.pnh` to train a tiny linear-regression model with batch gradient descent, written directly in PNH using scalar arithmetic and loops. `./build/pnh.exe run examples/batch_linear_layer.pnh` demonstrates batched matrix multiplication, shared row-bias addition, ReLU, softmax, prediction, and loss. For tensor-based inference with fixed weights, see `examples/tiny_classifier.pnh`. These are educational CPU examples; PNH does not yet provide automatic differentiation or a complete model-training framework. The built-in `math` module also includes inverse and hyperbolic trigonometry, angle conversion, `hypot`, `atan2`, `lerp`, coordinate distance, rounding, modulo, and number checks. The `collections` module adds list cloning, slicing by count, concatenation, flattening, chunking, enumeration, zipping, scalar search/count, numeric summaries, sorting, and stable uniqueness. These APIs currently run through the interpreter; see `examples/collections_math.pnh`.

The `random` module provides seeded random values, integer ranges, choice, shuffle, and sampling. The `stats` module provides mean, median, population variance, standard deviation, minimum, maximum, and min-max normalization for numeric lists. Try `examples/stdlib_random_stats.pnh`. These modules currently run through the interpreter.

PNH also includes 20 additional interpreter modules: `json`, `csv`, `time`, `uuid`, `base64`, `url`, `hash`, `regex`, `path`, `env`, `log`, `validate`, `text`, `data`, `collections`, `set`, `queue`, `stack`, `buffer`, and `compress`. Their APIs include JSON stringification for primitive values, CSV row parsing, time helpers, UUID v4, Base64 encoding, URL component encoding, FNV-1a 64-bit hashing, regex matching, path helpers, environment reads, logging, basic type checks, UTF-8 text operations, list batching and operations, stable unique values, queue/stack operations, string byte length, and RLE string encoding. The `text` module supports `is_valid_utf8`, `char_count`, `char_at`, `codepoint_at`, `slice`, `split_chars`, `reverse`, and `from_codepoint`; indexes count Unicode code points and accept negative offsets where applicable, not grapheme clusters (a displayed character can contain multiple code points). These modules are interpreter-only; JSON parsing and nested object serialization, Base64 decoding, and general-purpose file compression are not implemented yet. Try `examples/text_utf8.pnh` for Vietnamese text.

`regex.is_match` uses the C++ standard backtracking regex engine, so its accepted inputs are deliberately restricted: patterns are limited to 256 bytes, input strings to 64 KiB, alternation and numeric backreferences are rejected, and a pattern may contain at most one quantifier. This reduces common pathological cases but is not a hard real-time guarantee; avoid using it on untrusted patterns.

For typed variable examples, see `examples/typed_collections.pnh`. `examples/ai_variables_120.pnh` shows 120 variables for an AI-style numerical workflow, including experiment settings, typed lists and maps, tensors, and evaluation values. `examples/library_variables_500.pnh` and `examples/library_variables_500_more.pnh` provide 1,000 sample declarations in total (500 per file, 25 per module in each); they demonstrate module return values and do not add these names to PNH's global scope. These examples demonstrate language building blocks and do not train a model.

The runnable programs are in `examples/`. Non-runnable syntax sketches are kept separately in `drafts/` so they are not mistaken for working examples. Project status, known issues, design notes, and planned work are in [PROJECT_STATUS.md](PROJECT_STATUS.md), [KNOWN_ISSUES.md](KNOWN_ISSUES.md), [ARCHITECTURE.md](ARCHITECTURE.md), and [ROADMAP.md](ROADMAP.md). [TEST_REPORT.md](TEST_REPORT.md) separates the historical baseline from follow-up validation and lists each run's scope.

## Self-hosting and performance

The self-hosting plan is documented in [docs/SELF_HOSTING.md](docs/SELF_HOSTING.md). Replacing the C++ bootstrap requires a PNH compiler and VM that can rebuild themselves reliably. Performance comparisons with Python, Rust, and C++ require equivalent workloads, correctness checks, repeatable measurements, and published hardware and compiler settings. No such ranking is claimed here.

## License

PNH is licensed under the MIT License. See [LICENSE](LICENSE) for the full terms.




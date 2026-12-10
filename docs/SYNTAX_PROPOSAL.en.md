# PNH (Black Panther) Syntax Proposal — v0.4 draft

> **Status:** Updated draft. The compiler and runtime are currently written in C++20; not every feature is supported by the bytecode VM.

## 1. Variables and constants

```pnh
# Backward-compatible form: declares a mutable variable and infers its type
name = "Black Panther"
count = 0
count += 1

# Immutable constant
const VERSION = 1.0

# Explicit declarations with type inferred from the initializer
let app_name = "Black Panther"  # immutable
var request_count = 0           # reassignment allowed

# let and var may include an explicit type annotation
let max_clients: int = 128
var active_clients: int = 0

# Existing typed declaration remains mutable by default
port: int = 8080
```

`let` prevents reassignment of a variable after declaration; `var` allows reassignment. Both require an initializer. `const` remains the existing form for immutable constants. First assignment without a declaration keyword, such as `count = 0`, remains supported for compatibility with existing examples.

## 2. Other declaration forms

```pnh
def double(value: int) as int => value * 2

struct Point:
    x: float
    y: float

class Counter:
    value: int
    def increment(self):
        self.value += 1
```

Class support is still limited in the interpreter; do not assume that every class construct can be compiled to `.pnhc`.

## 3. Build and run

- Run source directly: `pnh run examples/hello.pnh`
- Compile to binary bytecode `.pnhc`: `pnh build examples/hello.pnh`
- Run a `.pnhc` file: `pnh run build/hello.pnhc`

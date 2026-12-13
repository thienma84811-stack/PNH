# Start Learning PNH

PNH is a programming language under development. You write instructions in a `.pnh` file, then use the PNH program to check or run it. This guide starts with a first program and introduces variables and functions. PNH is still in alpha, so some features are experimental.

## 1. Your first program

```pnh
name = "Lan"
print("Hello, {name}!")
```

`name = "Lan"` stores the text `Lan` in a variable named `name`. `print(...)` displays text. `{name}` is replaced by the value stored in that variable. A fuller example is in `examples/hello.pnh`.

## 2. Set up on Windows

You need PowerShell and the C++ compiler `g++` available on your `PATH` (for example, from MSYS2 UCRT64). Open PowerShell in the PNH project root — the folder containing `build.ps1` — and run:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

This creates `build/pnh.exe` to run PNH and `build/pnh_tests.exe` to check the project itself. If it cannot find `g++`, install/configure a compiler so `g++ --version` works, then build again.

## 3. Run and check a program

```powershell
.\build\pnh.exe run examples\hello.pnh
.\build\pnh.exe check examples\hello.pnh
```

`run` executes the program. `check` checks syntax and types without running it. To run your own file, replace `examples\hello.pnh` with its path, such as `hello.pnh`.

## 4. Variables: store values for reuse

```pnh
const greeting: str = "Hello"
let person: str = "Lan"
var visits: int = 0

visits += 1
print("{greeting}, {person}! Visit {visits}")
```

`const` creates a constant; `let` creates a value that cannot be reassigned; `var` creates a variable that can change. `str` means text and `int` means integer. You can omit the type and let PNH infer it from the initial value. The older form `person = "Lan"` is still supported.

## 5. Functions: group instructions for reuse

```pnh
def double(number: int) as int:
    return number * 2

print(double(4))  # prints 8
```

`def` starts a function declaration. `number` is its input; `return` gives back the result. The indented lines under `def` make up the function body.

## 6. Explore further

- Open the REPL to enter commands one line at a time: `.\build\pnh.exe repl` (type `exit` to leave).
- Browse the examples in the `examples/` folder.
- Run the project's test suite: `.\build\pnh_tests.exe`.
- Read the [syntax proposal](SYNTAX_PROPOSAL.en.md) after learning the basics.

## 7. Try CPU tensor math for AI

PNH is currently exploring CPU numerical computing and foundational AI workflows. Run this small classifier example:

```powershell
.\build\pnh.exe run examples\tiny_classifier.pnh
```

It creates input and weight tensors, calculates `inputs @ weights`, converts logits to probabilities with softmax, then calculates a predicted class and loss. This is inference with fixed weights only; PNH does not yet provide automatic differentiation or complete model training. Open [`examples/tiny_classifier.pnh`](../examples/tiny_classifier.pnh) to read the source.

To see a model actually update its weights, run the linear-regression example:

```powershell
.\build\pnh.exe run examples\linear_regression_train.pnh
```

It learns `y = 2*x + 1` with batch gradient descent, loops, and ordinary PNH arithmetic. The example writes out the gradients explicitly; automatic differentiation is not implemented yet.

PNH can also add a `1 x N` bias tensor to every row in a batch. Run [`examples/batch_linear_layer.pnh`](../examples/batch_linear_layer.pnh) to see matrix multiplication, shared-bias addition, ReLU, softmax, and loss in one linear layer.

Some advanced features only run in the interpreter and are not supported by the bytecode VM yet. Check the [project status](../PROJECT_STATUS.md) and each example for specific limits. `pnh_tests.exe` checks the PNH project; it is not required to run your own programs.


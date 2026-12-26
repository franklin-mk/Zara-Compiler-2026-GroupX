# Zara Compiler (CCS 3207)

A compiler and Three-Address Code (TAC) interpreter for the **Zara** programming language, built for **CCS 3207: Compiler Construction (2026)**.

The project covers **Weeks 1–7**, progressing from lexical analysis and parsing to semantic analysis, Three-Address Code (IR) generation, and execution using a built-in virtual machine.

## Compiler Pipeline

```text
Source Text
    |
    v
Flex Lexer (src/lex.l)
    |
    v
Tokens + Lexeme Intern Table
    |
    v
TDParser (Recursive Descent) or BUParser (GNU Bison)
    |
    v
zara::ast (Variant-Based AST)
    |
    v
PrettyPrintor
    |
    v
SemanticAnalyzer (Weeks 5–6, unified typed/scoped SymbolTable)
    |
    v
SDTTranslator -> Three-Address Code (TAC) IR (Week 7)
    |
    v
TACInterpreter / VM (optional --run execution)
```

Both parsers construct the same AST and produce diagnostics through `zara::diagnostics::printError`.

The semantic analysis pass (`SemanticAnalyzer`) runs after parsing and reports issues such as:

- Undeclared identifiers.
- Variable redeclarations.
- Type mismatches.
- Invalid conditions.
- Invalid function calls and arguments.
- Invalid return statements.
- Invalid array indexing and size expressions.

## Supported Language

### Types

- `int`
- `float`
- `string`
- `bool`
- `array`
- `stack`
- User-defined class types, such as `Shape` and `Rectangle`.

### Declarations

- Initialized and uninitialized variable declarations.
- Curly-brace initializer lists.

```zara
array values = {1, 2, 3};
```

- Dynamic array allocation.

```zara
array values = new int[3];
```

### Expressions and Operators

- Integer, floating-point, string, and boolean literals (`true` and `false`).
- Identifiers and `this`.
- Unary operators: `+`, `-`, `!`.
- Arithmetic operators: `+`, `-`, `*`, `/`.
- Relational operators: `<`, `<=`, `>`, `>=`.
- Equality operators: `==`, `!=`.
- Logical operators: `&&`, `||`.
- Assignment expressions.
- Function and constructor calls.
- Member access.
- Array indexing.
- Object creation using `new`.
- Parenthesized expressions.

### Control Flow

- `if` / `else`.
- `else if` chains.
- `while` loops.
- `do` / `while` loops.
- `for` loops with optional initializer, condition, and update clauses.

### Functions and Classes

- Function declarations with optional return types.
- Parameter lists.
- Recursive function calls.
- Block-bodied functions.
- Class declarations.
- Optional class inheritance using `extends`.
- Class fields and methods.

### Operator Precedence

Operators are evaluated according to the following precedence, from lowest to highest:

1. Assignment
2. Logical OR (`||`)
3. Logical AND (`&&`)
4. Equality (`==`, `!=`)
5. Relational (`<`, `<=`, `>`, `>=`)
6. Additive (`+`, `-`)
7. Multiplicative (`*`, `/`)
8. Unary (`+`, `-`, `!`)
9. Postfix
10. Primary

Assignment is right-associative, while the parsers consistently resolve dangling `else` clauses by binding them to the nearest unmatched `if`.

## Build

### Requirements

- CMake **3.25 or newer** (the currently declared `3.20` minimum is stale).
- A C++26-compatible compiler (`g++`).
- Flex.
- GNU Bison **3.2 or newer**.
- GoogleTest (optional; without it, the `zara_tests` target is omitted).

**Compiler note:** `src/main.cpp` uses C++26 reflection (`<meta>`, `^^`, and splices) to derive token names. Building the `zara_compiler` executable therefore requires a compiler with reflection support, such as GCC 16. The library and tests do not use reflection.

### Build Commands

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

### Test Status

**191/191 tests passing** 

The test suite covers:

- Lexical analysis.
- Top-down and bottom-up parsing.
- Symbol table operations.
- Semantic analysis.
- Syntax-directed translation.
- Three-Address Code generation, validation, scoping, and temporary variables.
- TAC interpreter execution and sanity checks.

### Running Specific Tests

Run a particular test suite:

```bash
ctest --test-dir build -R TACInterpreterTests --output-on-failure
```

Run tests matching a GoogleTest filter:

```bash
./build/zara_tests --gtest_filter='ParserValidTest.*'
```

## Running the Compiler

The `zara_compiler` executable supports:

- Selecting the parser backend.
- Compiling individual source files.
- Compiling multiple source files.
- Executing generated TAC using the built-in virtual machine.
- Optimizing generated TAC with constant folding, dead code elimination, and loop-invariant code motion (`--optimize`).
- Automatically scanning the `demos/` directory when no source files are supplied.

The default parser backend is the Bison bottom-up parser.

### Compile All Demo Programs

```bash
./build/zara_compiler
```

When no source-file arguments are supplied, the compiler scans regular files in `demos/`, trying `../demos/` first and then `demos/`.

### Compile Specific Source Files

```bash
./build/zara_compiler demos/control_flow.zara
```

Compile multiple files:

```bash
./build/zara_compiler demos/logic_and_loops.zara demos/arrays_and_vm.zara
```

### Select a Parser Backend

Use the bottom-up Bison parser:

```bash
./build/zara_compiler --parser=bu demos/main.zara
```

Use the top-down recursive-descent parser:

```bash
./build/zara_compiler --parser=td demos/main.zara
```

### Execute Generated TAC

Use the `--run` option to execute the generated Three-Address Code using the built-in `TACInterpreter` virtual machine.

```bash
./build/zara_compiler --run demos/arrays_and_vm.zara
```

Combine execution with parser selection:

```bash
./build/zara_compiler --parser=td --run demos/logic_and_loops.zara
```

### Optimize Generated TAC

Use `--optimize` to run the Week 8 TAC optimizer and print both the original and optimized instruction sequences along with per-pass statistics:

```bash
./build/zara_compiler --optimize --run demos/optimization_demo.zara
```

When `--run` is also supplied, the driver executes both the unoptimized and optimized TAC in `TACInterpreter` and reports whether the results match.

### Display CLI Help

```bash
./build/zara_compiler --help
```

## Project Structure

```text
.
├── demos/
│   ├── main.zara
│   ├── elsematching.zara
│   ├── control_flow.zara
│   ├── subprograms_and_classes.zara
│   ├── logic_and_loops.zara
│   ├── arrays_and_vm.zara
│   ├── optimization_demo.zara
│   └── oop_demo.zara
│
├── include/
│   ├── Analyzer/
│   ├── CodeGen/
│   ├── Opt/
│   ├── Parser/
│   ├── SDT/
│   ├── BUParser.hpp
│   ├── LexemeToSymbolTable.hpp
│   ├── Lexer.hpp
│   ├── SemanticAnalyzer.hpp
│   └── SymbolTable.hpp
│
├── src/
│   ├── Analyzer/
│   ├── BUParser.cpp
│   ├── BUParser.yy
│   ├── Lexer.cpp
│   ├── PrettyPrintor.cpp
│   ├── SDTTranslator.cpp
│   ├── SemanticAnalyzer.cpp
│   ├── SymbolTable.cpp
│   ├── TACInterpreter.cpp
│   ├── TACOptimizer.cpp
│   ├── TDParser.cpp
│   ├── lex.l
│   └── main.cpp
│
├── tests/
│   ├── LexerTests.cpp
│   ├── ParserTests.cpp
│   ├── SymbolTableTests.cpp
│   ├── SemanticAnalyzerTests.cpp
│   ├── SDTTranslatorTests.cpp
│   ├── TACInterpreterTests.cpp
│   └── TACOptimizerTests.cpp
│
├── CMakeLists.txt
├── README.md
└── TODO.md
```

### Important Components

| Component | Description |
|---|---|
| `src/lex.l` | Flex lexer specification. |
| `src/Lexer.cpp` | Lexer implementation and token generation. |
| `include/LexemeToSymbolTable.hpp` | Defines token kinds whose lexemes are stored in the intern table. |
| `include/SymbolTable.hpp`, `src/SymbolTable.cpp` | Unified typed and scoped symbol table. |
| `src/TDParser.cpp` | Week 3 recursive-descent parser. |
| `src/BUParser.yy` | Week 4 GNU Bison grammar. |
| `include/BUParser.hpp`, `src/BUParser.cpp` | Bottom-up parser adapter. |
| `include/Parser/AST.hpp` | Variant-based AST nodes and helpers. |
| `include/SemanticAnalyzer.hpp`, `src/SemanticAnalyzer.cpp` | Semantic analysis implementation. |
| `include/Analyzer/` | Semantic types and semantic context. |
| `include/SDT/`, `src/SDTTranslator.cpp` | Syntax-directed translation and TAC generation. |
| `include/CodeGen/TACInterpreter.hpp`, `src/TACInterpreter.cpp` | TAC interpreter and virtual machine. |
| `include/Opt/TACOptimizer.hpp`, `src/TACOptimizer.cpp` | Week 8 TAC optimizer (constant folding, DCE, LICM). |
| `src/PrettyPrintor.cpp` | Human-readable AST output with source locations. |
| `demos/` | Eight sample Zara programs. |
| `tests/` | GoogleTest suite. |

## Demo Programs

The `demos/` directory contains eight sample programs demonstrating the supported language features.

| Demo | Features Demonstrated |
|---|---|
| `main.zara` | Integer, float, string, stack, and array literals and declarations. |
| `elsematching.zara` | Dangling-`else` resolution. |
| `control_flow.zara` | `for`, `do`/`while`, `if`/`else if`/`else`, initializer lists, and arithmetic precedence. |
| `subprograms_and_classes.zara` | Classes, inheritance, `this.member`, recursive factorial, and object construction. |
| `logic_and_loops.zara` | Booleans, `&&`, `||`, `!`, unary `-`, `while`, and relational operators. |
| `arrays_and_vm.zara` | Dynamic array allocation, indexed reads and writes, and function calls. |
| `optimization_demo.zara` | Constant folding, dead code elimination, and loop-invariant code motion. |
| `oop_demo.zara` | Class hierarchies, inheritance, object creation, method overriding, and `this`. |

## Development Milestones

### Weeks 1–3: Foundations and Top-Down Parsing

- Implemented foundational lexeme interning and the Flex lexer.
- Developed the recursive-descent parser (`TDParser`).
- Established Zara's grammar and parser error-reporting behavior.
- Implemented AST construction.

### Week 4: Bottom-Up Parsing

- Implemented the GNU Bison grammar in `src/BUParser.yy`.
- Generated the Bison parser implementation.
- Resolved dangling-`else` ambiguity in favor of shifting `else`, matching the top-down parser.
- Ensured leading `{` begins a block while initializer lists remain valid in other expression positions.
- Implemented parse-time semantic checks and shared location-aware diagnostics.
- Added error recovery for multiple syntax errors per run.

### Week 5: Semantic Analysis

- Implemented AST-based semantic analysis.
- Added type checking and scope validation.
- Added diagnostics for:
  - Undeclared identifiers.
  - Same-scope redeclarations.
  - Assignment and initializer type mismatches.
  - Arithmetic, relational, equality, logical, and unary operator errors.
  - Invalid conditions.
  - Function call arity and argument mismatches.
  - Invalid return contexts and return types.
  - Array index and size validation.

### Week 6: Unified Symbol Table and Syntax-Directed Translation

- Unified the typed/scoped `SymbolTable` with `SemanticContext`.
- Removed duplicated scope management from `SemanticContext`.
- Expanded semantic analyzer test coverage.
- Established the `SDTTranslator` foundation using synthesized attributes.

### Week 7: TAC Generation, VM, CLI, and Demos

- Completed Three-Address Code generation using `SDTTranslator`.
- Added TAC translation for:
  - Expressions and assignments.
  - Boolean and logical operations.
  - Conditional statements.
  - `while`, `do`/`while`, and `for` loops.
  - Functions and class methods.
  - Arrays.
- Implemented `zara::codegen::TACInterpreter` as an in-memory virtual machine.
- Added support for globals, function call stacks, arithmetic, relational and logical operations, control flow, arrays, and object member operations.
- Added command-line source-file arguments.
- Added the `--run` execution option.
- Preserved automatic demo-directory scanning when no source files are provided.
- Expanded the demo collection to six programs covering the full grammar.
- Expanded `SDTTranslatorTests` with **21/21** passing tests covering:
  - Custom classes, inheritance, `this` member updates, class/array interactions, and stack operations (`push`, `pop`).
  - IR validation and error handling (unsupported opcodes, division by zero, unknown functions, missing jump labels, non-numeric operands, and structured `IRInstruction` field checks).
  - Scoping rules, variable shadowing, scope isolation across functions, and sequential temporary variable naming.
  - `TACInterpreter` runtime sanity checks paired with direct IR assertions.
- Verified **191/191 tests passing**.

### Week 8: TAC Optimization

- Implemented `zara::opt::TACOptimizer` over the existing Week 7 TAC with an instruction-level CFG and dominator analysis.
- Constant folding and algebraic identities (`x + 0`, `x * 1`, etc.), preserving `int64_t` vs `double` runtime types and refusing to fold division by zero or overflow.
- Dead code elimination: unreachable instructions and dead pure assignments, while preserving jump-target labels, side-effecting operations, and potentially throwing divisions.
- Loop-invariant code motion: hoists provably numeric, dominating invariant computations immediately before loop headers when entry paths are unique.
- Added the `--optimize` CLI flag with before/after TAC, `OptimizationStats`, and VM result comparison via `--run`.
- Added `demos/optimization_demo.zara` and `tests/TACOptimizerTests.cpp` (**13/13** tests, including VM equivalence and idempotence checks).
- Verified **204/204 tests passing**.

### Week 9: Object-Oriented Code

- Added a class registry (`ClassInfo` in `SemanticContext`) populated by `DeclarationCollector`, validating `extends` parents and detecting direct and indirect circular inheritance.
- Semantic analysis resolves inherited fields and methods along the single-inheritance chain, type-checks `obj.method(...)` calls and member access, and accepts derived objects where base class variables are expected.
- `TACInterpreter` now uses the `extends` chain for inherited/overridden method dispatch, binds `this` to the runtime object, defaults uninitialized/inherited fields to zero, and invokes `<Class>.init` for `new Class(args)` when declared.
- Added `demos/oop_demo.zara` and `tests/OOPTests.cpp` (**12/12** tests covering valid hierarchies, inheritance, dispatch, constructor arguments, optimizer equivalence, and invalid OOP cases).
- Verified **216/216 tests passing**.

## Known Limitations

- `super.method(...)` calls are not supported; overriding methods cannot explicitly invoke a base implementation.
- Control-flow return completeness is not fully verified.
- Function overloading is not yet implemented.
- The `TACInterpreter` executes TAC directly in memory rather than generating native x86-64 or C code.
- Top-level `return` statements outside functions are rejected by semantic analysis. Programs should place return statements inside functions.

## Future Work

Refer to [`TODO.md`](TODO.md) for outstanding tasks and planned improvements.

## Testing and Verification

Run the complete test suite after making changes:

```bash
cmake --build build
ctest --test-dir build --output-on-failure
```

Keep both parser implementations consistent in:

- Grammar and AST construction.
- Operator precedence and associativity.
- Dangling-`else` resolution.
- Syntax error reporting and recovery.

---

**Course:** CCS 3207 – Compiler Construction  
**Project:** Zara Compiler  
**Academic Year:** 2026  
**Milestone:** Week 7 – Three-Address Code Generation and Execution

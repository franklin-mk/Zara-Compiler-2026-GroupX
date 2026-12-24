# Zara Compiler (CCS 3207)

A compiler for the **Zara** programming language, built for **CCS 3207: Compiler Construction** (2026). The repository currently covers **Weeks 1–5** and is actively progressing through **Week 6: Syntax-Directed Translation**.

## Pipeline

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
SemanticAnalyzer (Week 5)
    |
    v
SDTTranslator / Intermediate Instructions (Week 6 - In Progress)
```

Both parsers build the same AST and produce diagnostics through `zara::diagnostics::printError`.

The semantic pass (`SemanticAnalyzer`) runs after parsing and reports issues such as undeclared identifiers, redeclarations, type mismatches, invalid conditions, bad calls/arguments, and invalid return/index usage.

## Supported Language

- **Types:** `int`, `float`, `string`, `array`, `stack`, plus user-defined type names (for example, `Point`).
- **Declarations:** Initialized and uninitialized variables, including initializer lists such as `array values = {1, 2, 3};`.
- **Expressions:** Integer, float, and string literals, identifiers, `this`, unary `+`/`-`, binary `+`, `-`, `*`, `/`, `>`, `==`, assignment, calls, member access, indexing, `new` constructor calls, `new type[size]`, and parenthesized expressions.
- **Control Flow:** `if`/`else` (including `else if` chains), `while`, `do`/`while`, and `for` loops with any combination of empty initializer, condition, and update clauses.
- **Subprograms:** `function` declarations with an optional return type, parameter lists, and block bodies.
- **Classes:** `class` declarations with optional `extends`, fields, and methods.

Binary operators are limited to `>`, `==`, `+`, `-`, `*`, and `/`, matching the tokens currently provided by the lexer.

Precedence from loosest to tightest is assignment, equality, relational, additive, multiplicative, unary, postfix, and primary.

## Build

### Requirements

- CMake **3.25 or newer** (the declared `3.20` minimum is stale).
- A C++26 compiler (`g++`).
- Flex.
- GNU Bison **3.2 or newer**.
- GoogleTest (optional; without it, `zara_tests` is silently omitted).

`src/main.cpp` currently uses reflection (`<meta>`, `^^`, splices) to derive token names, so building the `zara_compiler` executable additionally requires a compiler with reflection support, such as GCC 16.

The library and tests do not use reflection.

### Build Commands

```bash
cmake -S . -B build
cmake --build build --target zara_tests
ctest --test-dir build --output-on-failure
cmake --build build
```

### Run a Specific Test Suite or Test

```bash
ctest --test-dir build -R LexerTokenTest --output-on-failure
```

```bash
./build/zara_tests --gtest_filter='ParserValidTest.*'
```

## Running the Driver

`zara_compiler` accepts no file arguments. It scans every regular file in `demos/` (trying `../demos/` first, then `demos/`) and prints lexer/parser results.

Run it from the repository root or from the build directory.

```bash
./build/zara_compiler
```

The Bison parser is the default.

```bash
./build/zara_compiler --parser=bu
```

Use the hand-written top-down parser:

```bash
./build/zara_compiler --parser=td
```

Both parser backends are exercised by the parser tests, which also compare their pretty-printed ASTs.

## Project Structure

- `src/lex.l` - Flex lexer. It generates `lex.yy.cc` in the build directory, and `Lexer` derives from `yyFlexLexer`.
- `include/LexemeToSymbolTable.hpp` - The kinds of tokens whose text is stored in the intern table. Keep this list and its tests in sync with the lexer.
- `include/SymbolTable.hpp` - Lexeme-only intern table (`add`, `update`, `exists`, `operator[]`). It does not yet store types or scopes.
- `src/TDParser.cpp` - Week 3 recursive-descent parser and the authoritative grammar/error behaviour.
- `src/BUParser.yy` - Week 4 GNU Bison grammar using a C++ skeleton (`%language "c++"`, `api.value.type variant`, `api.token.constructor`, `parse.error detailed`, `%locations`).
- `include/BUParser.hpp`, `src/BUParser.cpp` - Adapter that feeds existing `Lexer` tokens into the Bison parser and exposes the same `parse()`/`hasErrors()`/`errors()` interface as `TDParser`.
- `include/Parser/AST.hpp` - The `std::variant` AST nodes and helpers.
- `include/SemanticAnalyzer.hpp`, `src/SemanticAnalyzer.cpp` - Week 5 semantic analysis pass (`include/Analyzer/*`).
- `src/PrettyPrintor.cpp` - Human-readable AST dump, including source locations.
- `demos/` - Sample Zara programs used by the driver.

## Milestone Notes

### Weeks 1–3: Foundations and Top-Down Parsing

- Foundational lexeme/symbol table.
- Flex lexer implementation.
- Recursive-descent parser (`TDParser`) establishing Zara's grammar and error reporting.

### Week 4: Bottom-Up Parsing

- The Bison grammar lives in `src/BUParser.yy` and is generated into `BUParser.tab.cc`/`BUParser.tab.hh` in the build directory.
- The dangling-else conflict is resolved in favour of shifting `else`, so an `else` binds to the nearest unmatched `if`, matching `TDParser`.
- A statement may not start with an initializer list: a leading `{` always begins a block, exactly like `TDParser`. Initializer lists remain valid in every other expression position. The grammar uses a separate statement-expression chain for this rule, keeping the grammar free of shift/reduce and reduce/reduce conflicts.
- Semantic checks that `TDParser` performs while parsing (invalid assignment targets, non-callable callees, invalid member-access targets, and non-indexable expressions) are implemented as the same checks in Bison actions and reported through the shared diagnostics helper.
- Bison syntax errors carry the lookahead token's location and are reported as `At line L, column C: message`.

### Week 5: Semantic Analysis

- `include/SemanticAnalyzer.hpp` and `src/SemanticAnalyzer.cpp` implement an AST walk that builds scoped symbol tables and performs basic type checks.
- The driver runs semantic analysis after a successful parse and reports semantic diagnostics with source locations.
- Current checks include:
  - Undeclared identifiers.
  - Redeclarations in the same scope.
  - Assignment and initializer type mismatches.
  - Numeric operator checks.
  - Condition type checks.
  - Function call arity and type checks.
  - Return-context and return-type checks.
  - Basic array index validation.

### Week 6: Syntax-Directed Translation (Current Branch)

The current development milestone focuses on implementing syntax-directed translation (SDT) for Zara.

Planned areas include:

- Syntax-directed translation rules for Zara expressions.
- Intermediate instruction generation.
- Translation of control-flow constructs, including `for` and `do`/`while` loops.
- Translation of subprograms, including functions and class methods.
- Use of synthesized attributes to generate intermediate instructions.
- Demonstration of the translation process using sample Zara programs.

## Known Limitations

- Semantic analysis is intentionally lightweight; it does not yet provide full class/member type resolution, control-flow return completeness proofs, or function overloading.
- `zara_compiler` does not yet accept source-file paths through command-line arguments.
- Week 6 syntax-directed translation is still in progress.
# Zara Compiler Front End

A front end for the Zara programming language, built for CCS 3207. The project
now covers the first five milestones: the lexer, the lexeme intern table, the
hand-written top-down parser, an equivalent GNU Bison bottom-up parser, and
an initial AST-based semantic analyzer.

## Pipeline

```
source text
    -> Flex lexer (src/lex.l)
    -> tokens + lexeme intern table
    -> TDParser (recursive descent) or BUParser (GNU Bison)
    -> zara::ast variant-based AST
    -> PrettyPrintor
```

Both parsers build the same AST and produce diagnostics through
`zara::diagnostics::printError`. The semantic pass (`SemanticAnalyzer`) runs
after parsing and reports issues such as undeclared identifiers,
redeclarations, type mismatches, invalid conditions, bad calls/arguments, and
invalid return/index usage.

## Supported language

- **Types:** `int`, `float`, `string`, `array`, `stack`, plus user-defined type
  names (for example `Point`).
- **Declarations:** initialized and uninitialized variables, including
  initializer lists such as `array values = {1, 2, 3};`.
- **Expressions:** integer, float, and string literals, identifiers, `this`,
  unary `+`/`-`, binary `+`, `-`, `*`, `/`, `>`, `==`, assignment, calls,
  member access, indexing, `new` constructor calls, `new type[size]`, and
  parenthesized expressions.
- **Control flow:** `if`/`else` (including `else if` chains), `while`,
  `do`/`while`, and `for` loops with any combination of empty initializer,
  condition, and update clauses.
- **Subprograms:** `function` declarations with an optional return type,
  parameter lists, and block bodies.
- **Classes:** `class` declarations with optional `extends`, fields, and
  methods.

Binary operators are limited to `>`, `==`, `+`, `-`, `*`, and `/`, matching the
tokens currently provided by the lexer. Precedence from loosest to tightest is
assignment, equality, relational, additive, multiplicative, unary, postfix, and
primary.

## Build

Requirements:

- CMake **3.25 or newer** (the declared `3.20` minimum is stale)
- A C++26 compiler
- Flex
- GNU Bison **3.2 or newer**
- GoogleTest (optional; without it `zara_tests` is silently omitted)

`src/main.cpp` currently uses reflection (`<meta>`, `^^`, splices) to derive
token names, so building the `zara_compiler` executable additionally needs a
compiler with reflection support such as GCC 16. The library and tests do not
use reflection.

```sh
cmake -S . -B build
cmake --build build --target zara_tests
ctest --test-dir build --output-on-failure
cmake --build build
```

Run a single suite or test:

```sh
ctest --test-dir build -R LexerTokenTest --output-on-failure
./build/zara_tests --gtest_filter='ParserValidTest.*'
```

## Running the driver

`zara_compiler` accepts no file arguments. It scans every regular file in
`demos/` (trying `../demos/` first, then `demos/`) and prints lexer/parser
results. Run it from the repository root or from the build directory.

```sh
./build/zara_compiler                 # uses the Bison parser
./build/zara_compiler --parser=bu     # explicit Bison parser
./build/zara_compiler --parser=td     # hand-written top-down parser
```

The Bison parser is the default. Both backends are exercised by the parser
tests, which also compare their pretty-printed ASTs.

## Layout

- `src/lex.l` - Flex lexer. It generates `lex.yy.cc` in the build directory and
  `Lexer` derives from `yyFlexLexer`.
- `include/LexemeToSymbolTable.hpp` - the kinds of tokens whose text is stored
  in the intern table. Keep this list and its tests in sync with the lexer.
- `include/SymbolTable.hpp` - lexeme-only intern table (`add`, `update`,
  `exists`, `operator[]`). It does not yet store types or scopes.
- `src/TDParser.cpp` - Week 3 recursive-descent parser and the authoritative
  grammar/error behaviour.
- `src/BUParser.yy` - Week 4 GNU Bison grammar using a C++ skeleton
  (`%language "c++"`, `api.value.type variant`, `api.token.constructor`,
  `parse.error detailed`, `%locations`).
- `include/BUParser.hpp`, `src/BUParser.cpp` - adapter that feeds existing
  `Lexer` tokens into the Bison parser and exposes the same
  `parse()`/`hasErrors()`/`errors()` interface as `TDParser`.
- `include/Parser/AST.hpp` - the `std::variant` AST nodes and helpers.
- `src/PrettyPrintor.cpp` - human-readable AST dump, including source locations.
- `demos/` - sample Zara programs used by the driver.

## Week 4 notes

- The Bison grammar lives in `src/BUParser.yy` and is generated into
  `BUParser.tab.cc`/`BUParser.tab.hh` in the build directory.
- The dangling-else conflict is resolved in favour of shifting `else`, so an
  `else` binds to the nearest unmatched `if`, matching `TDParser`.
- A statement may not start with an initializer list: a leading `{` always
  begins a block, exactly like `TDParser`. Initializer lists remain valid in
  every other expression position. The grammar uses a separate
  statement-expression chain for this rule, which keeps the grammar free of
  shift/reduce and reduce/reduce conflicts.
- Semantic checks that `TDParser` performs while parsing (invalid assignment
  targets, non-callable callees, invalid member-access targets, and
  non-indexable expressions) are implemented as the same checks in Bison
  actions and reported through the shared diagnostics helper.
- Bison syntax errors carry the lookahead token's location and are reported as
  `At line L, column C: message`.

## Week 5 notes (semantic analysis)

- `include/SemanticAnalyzer.hpp` / `src/SemanticAnalyzer.cpp` implement an
  AST walk that builds scoped symbol tables and performs basic type checks.
- The driver runs semantic analysis after a successful parse and reports
  semantic diagnostics with source locations.
- Current checks include undeclared identifiers, redeclarations in the same
  scope, unknown type names, assignment/initializer type mismatches, numeric
  operator checks, condition type checks, function call arity/type checks,
  return-context/type checks, required returns in non-void functions, array
  index/element checks, and stack `push`/`pop`/`peek` element checks.
- Fields and methods of declared classes are resolved through inheritance;
  `tests/SemanticAnalyzerTests.cpp` uses `tests/semantics/*.zara` fixtures to
  verify the same diagnostics from both parser backends.

## Known limitations

- There is no generic collection syntax; array/stack element types are inferred
  from initializer lists or collection expressions and otherwise stay unknown.
- Function overloading and constructor signatures are not modelled; `new C(...)`
  is accepted only with no arguments for a class `C`.
- Return completeness is syntactic (any `return` statement satisfies a
  non-void function), not a full control-flow proof.
- The symbol table still only interns lexemes for parsing; semantic symbols are
  tracked separately during analysis.
- The top-down parser performs synchronization and can report several errors in
  one run; the Bison parser uses the default aborting error recovery and
  reports the first syntax error.
- `README.md` and `TODO.md` are kept as project notes, but the code and CMake
  configuration are the source of truth for current behaviour.

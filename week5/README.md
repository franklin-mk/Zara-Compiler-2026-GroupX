# Zara Compiler - Week 5: Semantic Analysis

## Directory Layout
- `src/symbol_table.h`, `src/symbol_table.c`: Hierarchical parent-linked scope stack and symbol table.
- `src/semantic.h`, `src/semantic.c`: Type checker, scope validator, function/method signature checker, and Array/Stack consistency verifier.
- `src/lexer.l`: Flex lexical analyzer tracking line numbers (`yylineno`).
- `src/parser.y`: GNU Bison LALR(1) bottom-up parser integrated with semantic actions.
- `src/main.c`: Compiler driver entry point.
- `tests/valid_semantics.zara`: Valid test program covering all semantic rules.
- `tests/invalid_semantics.zara`: Invalid test program verifying error detection across all categories.

## Build & Run
```bash
make
make test
```

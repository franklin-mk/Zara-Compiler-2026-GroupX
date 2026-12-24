# TODO

## Completed

- [x] **Semantic analysis:** Implement type checking, declaration resolution, and scope management. Tested across 169 passing tests covering type mismatches, undeclared variables, variable shadowing, function and class scopes, and loop/conditional scoping.

- [x] **Bison parser error recovery:** Implement error recovery using `error SEMICOLON` and `error RIGHTBRACE` rules. Verify recovery from multiple syntax errors and consistent error reporting between the top-down and bottom-up parsers.

- [x] **Assignment associativity:** Ensure assignment is right-associative in both parsers. The top-down parser recursively parses the right-hand side, while the Bison parser uses `logical_or ASSIGNMENT assignment`.

- [x] **Dangling `else` handling:** Ensure both parsers bind `else` to the nearest unmatched `if`. Bison uses `%precedence IF_WITHOUT_ELSE` and `%precedence ELSE` to resolve the ambiguity.

- [x] **Operator support:** Implement comparison, equality, logical, and unary operators in both parsers:
  - Relational: `<`, `>`, `<=`, `>=`
  - Equality: `==`, `!=`
  - Logical: `&&`, `||`
  - Unary: `!`

## Pending

- [ ] **Typed and scoped symbol table:** Replace the lexeme-only intern table in the lexer pipeline with the typed/scoped symbol table described in the project specification. Integrate symbol information, including identifiers, types, declarations, and scope management.

- [ ] **Intermediate representation (IR) generation:** Implement an intermediate representation generation stage based on the constructed AST and existing `SDTTranslator`.

- [ ] **Code generation:** Implement the code generation stage to translate the intermediate representation into executable or target code.

- [ ] **Command-line source-file arguments:** Update `src/main.cpp` to accept source-file paths as command-line arguments instead of exclusively scanning the `demos/` directory.

- [ ] **Additional demo programs:** Expand the `demos/` directory with programs covering the full grammar, including declarations, expressions, control flow, functions, classes, and supported operators.

## Verification

- [ ] Run the complete test suite after each major implementation change.
- [ ] Ensure the top-down and bottom-up parsers remain consistent in parsing behavior, precedence, associativity, and error reporting.
- [ ] Update project documentation to reflect newly implemented features and usage instructions.

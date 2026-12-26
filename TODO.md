# TODO

## Completed

- [x] **Semantic analysis:** Implement type checking, declaration resolution, and scope management. Tested across type mismatches, undeclared variables, variable shadowing, function and class scopes, and loop/conditional scoping.

- [x] **Bison parser error recovery:** Implement error recovery using `error SEMICOLON` and `error RIGHTBRACE` rules. Verify recovery from multiple syntax errors and consistent error reporting between the top-down and bottom-up parsers.

- [x] **Assignment associativity:** Ensure assignment is right-associative in both parsers. The top-down parser recursively parses the right-hand side, while the Bison parser uses `logical_or ASSIGNMENT assignment`.

- [x] **Dangling `else` handling:** Ensure both parsers bind `else` to the nearest unmatched `if`. Bison uses `%precedence IF_WITHOUT_ELSE` and `%precedence ELSE` to resolve the ambiguity.

- [x] **Operator support:** Implement comparison, equality, logical, and unary operators in both parsers:
  - Relational: `<`, `>`, `<=`, `>=`
  - Equality: `==`, `!=`
  - Logical: `&&`, `||`
  - Unary: `!`

- [x] **Typed and scoped symbol table:** Integrated the unified typed and scoped `SymbolTable` with `SemanticContext`, storing identifiers, types, declarations, and scope management.

- [x] **Intermediate representation (IR) generation:** Completed Three-Address Code (TAC) generation in `SDTTranslator` covering expressions, boolean/logical ops, control flow (`if`/`else`, `while`, `do`/`while`, `for`), functions, class methods, and arrays.

- [x] **Code generation (VM backend):** Implemented `zara::codegen::TACInterpreter` to execute TAC directly in-memory, supporting globals, function call stacks, arithmetic, relational/logical operators, control flow, arrays, and object member operations.

- [x] **Command-line source-file arguments:** Updated `src/main.cpp` to accept `--parser=td`, `--parser=bu`, `--optimize`, `--run`, `--help`, and explicit source-file paths while preserving fallback scanning of `demos/`.

- [x] **Week 8 TAC optimization:** Implemented `zara::opt::TACOptimizer` with constant folding, algebraic identities, dead/unreachable code elimination, and loop-invariant code motion; added `--optimize` before/after TAC dump with VM equivalence checks, `demos/optimization_demo.zara`, and `tests/TACOptimizerTests.cpp`.

- [x] **Week 9 object-oriented code:** Added class hierarchy/member registry and validation (unknown parent, circular inheritance, inherited fields/methods, member and method-call type checking), `TACInterpreter` inherited/overridden dispatch with `this` binding and `init` constructor support, `demos/oop_demo.zara`, and `tests/OOPTests.cpp`.

- [x] **Additional demo programs:** Expanded `demos/` to 6 passing programs covering the full grammar (`main.zara`, `elsematching.zara`, `control_flow.zara`, `subprograms_and_classes.zara`, `logic_and_loops.zara`, and `arrays_and_vm.zara`).

- [x] **Expanded Week 7 IR generation & validation tests (`tests/SDTTranslatorTests.cpp`):**
  - *IR generation:* Added exact TAC tests for custom classes, inheritance, `this` member updates, class/array interactions, and stack initialization/operations (`push`, `pop`).
  - *IR validation & error handling:* Verified meaningful error messages for unsupported binary/unary opcodes, division by zero, unknown functions, missing jump labels, and non-numeric operands, plus structured `IRInstruction` field and jump-target label assertions.
  - *Scoping & temporary variables:* Added tests for nested scopes, variable shadowing, scope isolation across functions, and unique sequential temporary variable naming.
  - *`TACInterpreter` sanity checks:* Paired direct IR assertions with `TACInterpreter::execute(...)` runtime checks on control flow, loops, function calls, and arithmetic.
  - *Cleanup:* Refactored repeated `Lexer -> BUParser -> SemanticAnalyzer -> SDTTranslator` setup into a `translateToAttr()` helper.

## Pending (Weeks 10–11)

- [ ] **Remaining work for Weeks 10–11:** Complete the upcoming course milestones beyond Week 9 OOP support (e.g. register allocation or native code generation).

## Verification

- [x] Run the complete test suite after each major implementation change (**216/216 tests passing** via `ctest --test-dir build --output-on-failure`, including **12/12** in `OOPTests`, **13/13** in `TACOptimizerTests`, and **21/21** in `SDTTranslatorTests`).
- [x] Ensure the top-down and bottom-up parsers remain consistent in parsing behavior, precedence, associativity, and error reporting.
- [x] Update project documentation (`README.md`) to reflect newly implemented Week 7 features and CLI usage instructions.
# Things that are pending

+ Expand semantic analysis: generics for collection element types, constructor
   signatures, function overloads, and control-flow return completeness.
+ Replace the lexeme-only intern table with the typed/scoped symbol table
   described in the project specification.
+ Add intermediate representation generation and code generation.
+ Add error recovery to the Bison parser so it can report multiple syntax
   errors per run, matching the top-down parser.
+ Accept source-file paths as command-line arguments instead of only scanning
   `demos/`.
+ Add more demo programs covering the full grammar.

+ Actually, assignment is left-associative, should fix that

+ Might have to reconsider how we match dangling else

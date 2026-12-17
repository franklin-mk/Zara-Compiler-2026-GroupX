### Things that are pending

+ Add more demos files

+ Add semantic analysis: type checking, declaration resolution, and scopes.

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

+ Have to add support for more operators, such as we only currently support greater than, without less than

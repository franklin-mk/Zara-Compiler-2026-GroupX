#include <stdio.h>
#include <stdlib.h>
#include "symbol_table.h"
#include "semantic.h"

extern FILE *yyin;
extern int yyparse(void);

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <source.zara>\n", argv[0]);
        return 1;
    }

    yyin = fopen(argv[1], "r");
    if (!yyin) {
        perror("Failed to open Zara source file");
        return 1;
    }

    symtab_init();
    semantic_init();

    printf("=== Zara Compiler (Week 5 Semantic Analyzer) ===\n");
    printf("Analyzing: %s\n\n", argv[1]);

    int parse_status = yyparse();
    fclose(yyin);

    print_all_archived_scopes();

    printf("\nSemantic Analysis Completed: %d error(s) found.\n", semantic_error_count);

    symtab_cleanup();

    if (parse_status != 0 || semantic_error_count > 0) {
        return 1;
    }
    return 0;
}

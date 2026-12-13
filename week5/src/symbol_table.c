#include "symbol_table.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Scope *curr_scope = NULL;
static int next_level = 0;

/* Keep an archive of exited scopes so the full symbol table can be printed at the end */
typedef struct ScopeArchive {
    Scope *scope;
    struct ScopeArchive *next;
} ScopeArchive;

static ScopeArchive *archived_scopes = NULL;

static char *str_dup(const char *s) {
    if (!s) return NULL;
    char *copy = (char *)malloc(strlen(s) + 1);
    if (copy) strcpy(copy, s);
    return copy;
}

void symtab_init(void) {
    curr_scope = NULL;
    next_level = 0;
    archived_scopes = NULL;
    enter_scope("Global");
}

Scope *enter_scope(const char *scope_name) {
    Scope *s = (Scope *)calloc(1, sizeof(Scope));
    s->level = next_level++;
    s->scope_name = str_dup(scope_name ? scope_name : "Block");
    s->parent = curr_scope;
    s->symbols = NULL;
    curr_scope = s;
    return curr_scope;
}

Scope *exit_scope(void) {
    if (!curr_scope) return NULL;
    Scope *exited = curr_scope;

    /* Archive exited scope for final symbol table dump */
    ScopeArchive *node = (ScopeArchive *)malloc(sizeof(ScopeArchive));
    node->scope = exited;
    node->next = archived_scopes;
    archived_scopes = node;

    curr_scope = curr_scope->parent;
    return curr_scope;
}

Scope *current_scope(void) {
    return curr_scope;
}

Symbol *lookup_local(const char *name) {
    if (!curr_scope || !name) return NULL;
    for (Symbol *sym = curr_scope->symbols; sym != NULL; sym = sym->next) {
        if (strcmp(sym->name, name) == 0) {
            return sym;
        }
    }
    return NULL;
}

Symbol *lookup_global(const char *name) {
    for (Scope *s = curr_scope; s != NULL; s = s->parent) {
        for (Symbol *sym = s->symbols; sym != NULL; sym = sym->next) {
            if (strcmp(sym->name, name) == 0) {
                return sym;
            }
        }
    }
    return NULL;
}

Symbol *insert_symbol(const char *name, SymbolKind kind, DataType type,
                      DataType elem_type, int line) {
    if (!curr_scope) symtab_init();
    if (lookup_local(name) != NULL) {
        return NULL; /* Caller reports duplicate declaration error */
    }

    Symbol *sym = (Symbol *)calloc(1, sizeof(Symbol));
    sym->name = str_dup(name);
    sym->kind = kind;
    sym->type = type;
    sym->elem_type = elem_type;
    sym->line_declared = line;
    sym->scope_level = curr_scope->level;
    sym->next = curr_scope->symbols;
    curr_scope->symbols = sym;
    return sym;
}

const char *datatype_to_str(DataType type) {
    switch (type) {
        case TYPE_INT:    return "Integer";
        case TYPE_FLOAT:  return "Float";
        case TYPE_STRING: return "String";
        case TYPE_ARRAY:  return "Array";
        case TYPE_STACK:  return "Stack";
        case TYPE_VOID:   return "Void";
        case TYPE_BOOL:   return "Boolean";
        case TYPE_OBJECT: return "Object";
        default:          return "ErrorType";
    }
}

static const char *kind_to_str(SymbolKind kind) {
    switch (kind) {
        case SYM_VAR:    return "Variable";
        case SYM_PARAM:  return "Parameter";
        case SYM_FUNC:   return "Function";
        case SYM_METHOD: return "Method";
        case SYM_CLASS:  return "Class";
        default:         return "Unknown";
    }
}

void print_scope_table(Scope *scope) {
    if (!scope) return;
    printf("\n--- Scope [Level %d: %s] ---\n", scope->level, scope->scope_name);
    printf("%-16s | %-10s | %-12s | %-12s | %-6s\n",
           "Identifier", "Kind", "Type", "ElemType", "Line");
    printf("--------------------------------------------------------------------\n");
    for (Symbol *sym = scope->symbols; sym != NULL; sym = sym->next) {
        const char *elem = (sym->type == TYPE_ARRAY || sym->type == TYPE_STACK)
                               ? datatype_to_str(sym->elem_type)
                               : "-";
        printf("%-16s | %-10s | %-12s | %-12s | %-6d\n",
               sym->name,
               kind_to_str(sym->kind),
               datatype_to_str(sym->type),
               elem,
               sym->line_declared);
    }
}

void print_all_archived_scopes(void) {
    printf("\n================ POPULATED SYMBOL TABLE (ALL SCOPES) ================\n");
    if (curr_scope) {
        print_scope_table(curr_scope);
    }
    for (ScopeArchive *a = archived_scopes; a != NULL; a = a->next) {
        print_scope_table(a->scope);
    }
    printf("=====================================================================\n");
}

void symtab_cleanup(void) {
    while (curr_scope != NULL) {
        exit_scope();
    }
    ScopeArchive *a = archived_scopes;
    while (a != NULL) {
        ScopeArchive *next_a = a->next;
        Symbol *sym = a->scope->symbols;
        while (sym != NULL) {
            Symbol *next_sym = sym->next;
            ParamInfo *p = sym->params;
            while (p != NULL) {
                ParamInfo *next_p = p->next;
                free(p->name);
                free(p);
                p = next_p;
            }
            free(sym->name);
            free(sym->class_name);
            free(sym);
            sym = next_sym;
        }
        free(a->scope->scope_name);
        free(a->scope);
        free(a);
        a = next_a;
    }
    archived_scopes = NULL;
}

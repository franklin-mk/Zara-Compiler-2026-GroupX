#ifndef SYMBOL_TABLE_H
#define SYMBOL_TABLE_H

#include <stdbool.h>

typedef enum {
    TYPE_INT,
    TYPE_FLOAT,
    TYPE_STRING,
    TYPE_ARRAY,
    TYPE_STACK,
    TYPE_VOID,
    TYPE_BOOL,
    TYPE_OBJECT,
    TYPE_ERROR
} DataType;

typedef enum {
    SYM_VAR,
    SYM_PARAM,
    SYM_FUNC,
    SYM_METHOD,
    SYM_CLASS
} SymbolKind;

typedef struct ParamInfo {
    char *name;
    DataType type;
    DataType elem_type;
    struct ParamInfo *next;
} ParamInfo;

typedef struct Symbol {
    char *name;
    SymbolKind kind;
    DataType type;
    DataType elem_type;     /* Element type if type is TYPE_ARRAY or TYPE_STACK */
    char *class_name;       /* Class name if type is TYPE_OBJECT or SYM_METHOD */
    int param_count;
    ParamInfo *params;      /* Ordered list of parameters for functions/methods */
    int line_declared;
    int scope_level;
    struct Symbol *next;
} Symbol;

typedef struct Scope {
    int level;
    char *scope_name;
    struct Scope *parent;
    Symbol *symbols;
} Scope;

/* Scope lifecycle */
void symtab_init(void);
void symtab_cleanup(void);
Scope *enter_scope(const char *scope_name);
Scope *exit_scope(void);
Scope *current_scope(void);

/* Symbol operations */
Symbol *insert_symbol(const char *name, SymbolKind kind, DataType type,
                      DataType elem_type, int line);
Symbol *lookup_local(const char *name);
Symbol *lookup_global(const char *name);

/* Helper utilities */
const char *datatype_to_str(DataType type);
void print_scope_table(Scope *scope);
void print_all_archived_scopes(void);

#endif /* SYMBOL_TABLE_H */

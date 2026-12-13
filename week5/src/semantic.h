#ifndef SEMANTIC_H
#define SEMANTIC_H

#include "symbol_table.h"
#include <stdbool.h>

typedef struct ExprAttr {
    DataType type;
    DataType elem_type;
    bool is_lvalue;
} ExprAttr;

typedef struct ArgNode {
    DataType type;
    DataType elem_type;
    struct ArgNode *next;
} ArgNode;

extern int semantic_error_count;

void semantic_init(void);
void semantic_error(int line, const char *category, const char *fmt, ...);

/* Type compatibility & expression checks */
bool is_numeric(DataType t);
bool is_assignable(DataType target, DataType source);
ExprAttr check_binary_arith(const char *op, ExprAttr lhs, ExprAttr rhs, int line);
ExprAttr check_relational(const char *op, ExprAttr lhs, ExprAttr rhs, int line);
void check_condition(ExprAttr cond, const char *construct_name, int line);

/* Declarations & assignments */
Symbol *declare_variable(const char *name, DataType type, DataType elem_type,
                         ExprAttr *init_expr, int line);
void check_assignment(const char *name, ExprAttr rhs, int line);
ExprAttr resolve_identifier(const char *name, int line);

/* Functions & methods */
Symbol *begin_function_decl(const char *name, DataType ret_type,
                            ParamInfo *params, bool is_method, int line);
void register_return_stmt(ExprAttr *ret_expr, int line);
void end_function_decl(int line);
ExprAttr check_function_call(const char *name, ArgNode *args, int line);

/* Arrays & Stacks */
ExprAttr check_array_access(const char *name, ExprAttr index_expr, int line);
void check_array_assignment(const char *name, ExprAttr index_expr,
                            ExprAttr rhs, int line);
void check_stack_push(const char *name, ExprAttr val_expr, int line);
ExprAttr check_stack_pop_or_peek(const char *name, const char *op_name, int line);

#endif /* SEMANTIC_H */

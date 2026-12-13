#include "semantic.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int semantic_error_count = 0;

static Symbol *active_function = NULL;
static bool active_function_has_return = false;

void semantic_init(void) {
    semantic_error_count = 0;
    active_function = NULL;
    active_function_has_return = false;
}

void semantic_error(int line, const char *category, const char *fmt, ...) {
    semantic_error_count++;
    fprintf(stderr, "[Line %d] [Semantic Error - %s] ", line, category);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fprintf(stderr, "\n");
}

bool is_numeric(DataType t) {
    return (t == TYPE_INT || t == TYPE_FLOAT);
}

bool is_assignable(DataType target, DataType source) {
    if (target == TYPE_ERROR || source == TYPE_ERROR) return true; /* Suppress cascading errors */
    if (target == source) return true;
    /* Allow implicit numeric widening: Integer -> Float */
    if (target == TYPE_FLOAT && source == TYPE_INT) return true;
    return false;
}

ExprAttr check_binary_arith(const char *op, ExprAttr lhs, ExprAttr rhs, int line) {
    ExprAttr res = {TYPE_ERROR, TYPE_VOID, false};
    if (lhs.type == TYPE_ERROR || rhs.type == TYPE_ERROR) return res;

    if (!is_numeric(lhs.type) || !is_numeric(rhs.type)) {
        semantic_error(line, "Type Mismatch",
                       "Operator '%s' requires numeric operands (Integer/Float), got '%s' and '%s'.",
                       op, datatype_to_str(lhs.type), datatype_to_str(rhs.type));
        return res;
    }

    res.type = (lhs.type == TYPE_FLOAT || rhs.type == TYPE_FLOAT) ? TYPE_FLOAT : TYPE_INT;
    return res;
}

ExprAttr check_relational(const char *op, ExprAttr lhs, ExprAttr rhs, int line) {
    ExprAttr res = {TYPE_BOOL, TYPE_VOID, false};
    if (lhs.type == TYPE_ERROR || rhs.type == TYPE_ERROR) {
        res.type = TYPE_ERROR;
        return res;
    }

    if (strcmp(op, ">") == 0 || strcmp(op, "<") == 0 ||
        strcmp(op, ">=") == 0 || strcmp(op, "<=") == 0) {
        if (!is_numeric(lhs.type) || !is_numeric(rhs.type)) {
            semantic_error(line, "Type Mismatch",
                           "Relational operator '%s' requires numeric operands, got '%s' and '%s'.",
                           op, datatype_to_str(lhs.type), datatype_to_str(rhs.type));
            res.type = TYPE_ERROR;
        }
    } else if (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0) {
        bool valid_eq = (is_numeric(lhs.type) && is_numeric(rhs.type)) ||
                        (lhs.type == TYPE_STRING && rhs.type == TYPE_STRING) ||
                        (lhs.type == TYPE_BOOL && rhs.type == TYPE_BOOL);
        if (!valid_eq) {
            semantic_error(line, "Type Mismatch",
                           "Equality operator '%s' cannot compare '%s' with '%s'.",
                           op, datatype_to_str(lhs.type), datatype_to_str(rhs.type));
            res.type = TYPE_ERROR;
        }
    }
    return res;
}

void check_condition(ExprAttr cond, const char *construct_name, int line) {
    if (cond.type == TYPE_ERROR) return;
    if (cond.type != TYPE_BOOL && cond.type != TYPE_INT) {
        semantic_error(line, "Invalid Condition",
                       "'%s' condition must evaluate to Boolean or Integer, got '%s'.",
                       construct_name, datatype_to_str(cond.type));
    }
}

Symbol *declare_variable(const char *name, DataType type, DataType elem_type,
                         ExprAttr *init_expr, int line) {
    if (lookup_local(name) != NULL) {
        semantic_error(line, "Scope Error",
                       "Redeclaration of identifier '%s' in the same scope.", name);
        return NULL;
    }

    if (init_expr != NULL) {
        if (!is_assignable(type, init_expr->type)) {
            semantic_error(line, "Type Mismatch",
                           "Cannot initialize '%s' of type '%s' with expression of type '%s'.",
                           name, datatype_to_str(type), datatype_to_str(init_expr->type));
        } else if ((type == TYPE_ARRAY || type == TYPE_STACK) &&
                   init_expr->elem_type != elem_type) {
            semantic_error(line, "Collection Type Mismatch",
                           "Collection '%s' expects element type '%s', got '%s'.",
                           name, datatype_to_str(elem_type), datatype_to_str(init_expr->elem_type));
        }
    }

    return insert_symbol(name, SYM_VAR, type, elem_type, line);
}

void check_assignment(const char *name, ExprAttr rhs, int line) {
    Symbol *sym = lookup_global(name);
    if (!sym) {
        semantic_error(line, "Undeclared Variable",
                       "Assignment to undeclared identifier '%s'.", name);
        return;
    }
    if (sym->kind == SYM_FUNC || sym->kind == SYM_METHOD || sym->kind == SYM_CLASS) {
        semantic_error(line, "Invalid Assignment",
                       "Cannot assign a value to non-variable '%s'.", name);
        return;
    }
    if (!is_assignable(sym->type, rhs.type)) {
        semantic_error(line, "Type Mismatch",
                       "Cannot assign '%s' to variable '%s' of type '%s'.",
                       datatype_to_str(rhs.type), name, datatype_to_str(sym->type));
    } else if ((sym->type == TYPE_ARRAY || sym->type == TYPE_STACK) &&
               rhs.type == sym->type && rhs.elem_type != sym->elem_type) {
        semantic_error(line, "Collection Type Mismatch",
                       "Cannot assign %s<%s> to '%s' declared as %s<%s>.",
                       datatype_to_str(rhs.type), datatype_to_str(rhs.elem_type),
                       name, datatype_to_str(sym->type), datatype_to_str(sym->elem_type));
    }
}

ExprAttr resolve_identifier(const char *name, int line) {
    ExprAttr res = {TYPE_ERROR, TYPE_VOID, true};
    Symbol *sym = lookup_global(name);
    if (!sym) {
        semantic_error(line, "Undeclared Variable",
                       "Use of undeclared identifier '%s'.", name);
        return res;
    }
    res.type = sym->type;
    res.elem_type = sym->elem_type;
    return res;
}

Symbol *begin_function_decl(const char *name, DataType ret_type,
                            ParamInfo *params, bool is_method, int line) {
    SymbolKind kind = is_method ? SYM_METHOD : SYM_FUNC;
    Symbol *fn = insert_symbol(name, kind, ret_type, TYPE_VOID, line);
    if (!fn) {
        semantic_error(line, "Scope Error",
                       "Duplicate %s declaration '%s' in the same scope.",
                       is_method ? "method" : "function", name);
    } else {
        fn->params = params;
        int count = 0;
        for (ParamInfo *p = params; p != NULL; p = p->next) count++;
        fn->param_count = count;
    }

    /* Enter function/method lexical scope and bind parameters */
    enter_scope(name);
    for (ParamInfo *p = params; p != NULL; p = p->next) {
        if (!insert_symbol(p->name, SYM_PARAM, p->type, p->elem_type, line)) {
            semantic_error(line, "Scope Error",
                           "Duplicate parameter name '%s' in '%s'.", p->name, name);
        }
    }

    active_function = fn;
    active_function_has_return = false;
    return fn;
}

void register_return_stmt(ExprAttr *ret_expr, int line) {
    if (!active_function) {
        semantic_error(line, "Scope Error",
                       "'return' statement found outside of any function or method.");
        return;
    }

    active_function_has_return = true;
    DataType expected = active_function->type;

    if (expected == TYPE_VOID) {
        if (ret_expr != NULL && ret_expr->type != TYPE_VOID) {
            semantic_error(line, "Signature Mismatch",
                           "Void function '%s' cannot return a value of type '%s'.",
                           active_function->name, datatype_to_str(ret_expr->type));
        }
    } else {
        if (ret_expr == NULL || ret_expr->type == TYPE_VOID) {
            semantic_error(line, "Signature Mismatch",
                           "Function '%s' must return a value of type '%s'.",
                           active_function->name, datatype_to_str(expected));
        } else if (!is_assignable(expected, ret_expr->type)) {
            semantic_error(line, "Signature Mismatch",
                           "Return type mismatch in '%s': expected '%s', got '%s'.",
                           active_function->name,
                           datatype_to_str(expected),
                           datatype_to_str(ret_expr->type));
        }
    }
}

void end_function_decl(int line) {
    if (active_function && active_function->type != TYPE_VOID && !active_function_has_return) {
        semantic_error(line, "Signature Mismatch",
                       "Non-void function '%s' (returns '%s') has no return statement.",
                       active_function->name, datatype_to_str(active_function->type));
    }
    active_function = NULL;
    active_function_has_return = false;
    exit_scope();
}

ExprAttr check_function_call(const char *name, ArgNode *args, int line) {
    ExprAttr res = {TYPE_ERROR, TYPE_VOID, false};
    Symbol *sym = lookup_global(name);

    if (!sym) {
        semantic_error(line, "Undeclared Function",
                       "Call to undeclared function or method '%s'.", name);
        return res;
    }
    if (sym->kind != SYM_FUNC && sym->kind != SYM_METHOD) {
        semantic_error(line, "Signature Mismatch",
                       "Identifier '%s' is a %s and cannot be called as a function.",
                       name, datatype_to_str(sym->type));
        return res;
    }

    int actual_count = 0;
    for (ArgNode *a = args; a != NULL; a = a->next) actual_count++;

    if (actual_count != sym->param_count) {
        semantic_error(line, "Signature Mismatch",
                       "Function '%s' expects %d argument(s), but %d were provided.",
                       name, sym->param_count, actual_count);
    } else {
        ParamInfo *p = sym->params;
        ArgNode *a = args;
        int idx = 1;
        while (p && a) {
            if (!is_assignable(p->type, a->type)) {
                semantic_error(line, "Signature Mismatch",
                               "Argument %d of '%s' expects '%s', got '%s'.",
                               idx, name, datatype_to_str(p->type), datatype_to_str(a->type));
            } else if ((p->type == TYPE_ARRAY || p->type == TYPE_STACK) &&
                       p->elem_type != a->elem_type) {
                semantic_error(line, "Collection Type Mismatch",
                               "Argument %d of '%s' expects %s<%s>, got %s<%s>.",
                               idx, name,
                               datatype_to_str(p->type), datatype_to_str(p->elem_type),
                               datatype_to_str(a->type), datatype_to_str(a->elem_type));
            }
            p = p->next;
            a = a->next;
            idx++;
        }
    }

    res.type = sym->type;
    res.elem_type = sym->elem_type;
    return res;
}

ExprAttr check_array_access(const char *name, ExprAttr index_expr, int line) {
    ExprAttr res = {TYPE_ERROR, TYPE_VOID, true};
    Symbol *sym = lookup_global(name);
    if (!sym) {
        semantic_error(line, "Undeclared Variable",
                       "Indexing undeclared array '%s'.", name);
        return res;
    }
    if (sym->type != TYPE_ARRAY) {
        semantic_error(line, "Collection Type Mismatch",
                       "Variable '%s' of type '%s' cannot be indexed as an Array.",
                       name, datatype_to_str(sym->type));
        return res;
    }
    if (index_expr.type != TYPE_ERROR && index_expr.type != TYPE_INT) {
        semantic_error(line, "Collection Type Mismatch",
                       "Array index for '%s' must be 'Integer', got '%s'.",
                       name, datatype_to_str(index_expr.type));
    }
    res.type = sym->elem_type;
    return res;
}

void check_array_assignment(const char *name, ExprAttr index_expr,
                            ExprAttr rhs, int line) {
    ExprAttr elem = check_array_access(name, index_expr, line);
    if (elem.type != TYPE_ERROR && !is_assignable(elem.type, rhs.type)) {
        semantic_error(line, "Collection Type Mismatch",
                       "Cannot assign '%s' into Array '%s' of element type '%s'.",
                       datatype_to_str(rhs.type), name, datatype_to_str(elem.type));
    }
}

void check_stack_push(const char *name, ExprAttr val_expr, int line) {
    Symbol *sym = lookup_global(name);
    if (!sym) {
        semantic_error(line, "Undeclared Variable",
                       "Stack operation 'push' on undeclared identifier '%s'.", name);
        return;
    }
    if (sym->type != TYPE_STACK) {
        semantic_error(line, "Collection Type Mismatch",
                       "Method 'push' requires a Stack, but '%s' is '%s'.",
                       name, datatype_to_str(sym->type));
        return;
    }
    if (!is_assignable(sym->elem_type, val_expr.type)) {
        semantic_error(line, "Collection Type Mismatch",
                       "Cannot push '%s' onto Stack '%s' of element type '%s'.",
                       datatype_to_str(val_expr.type), name, datatype_to_str(sym->elem_type));
    }
}

ExprAttr check_stack_pop_or_peek(const char *name, const char *op_name, int line) {
    ExprAttr res = {TYPE_ERROR, TYPE_VOID, false};
    Symbol *sym = lookup_global(name);
    if (!sym) {
        semantic_error(line, "Undeclared Variable",
                       "Stack operation '%s' on undeclared identifier '%s'.", op_name, name);
        return res;
    }
    if (sym->type != TYPE_STACK) {
        semantic_error(line, "Collection Type Mismatch",
                       "Method '%s' requires a Stack, but '%s' is '%s'.",
                       op_name, name, datatype_to_str(sym->type));
        return res;
    }
    res.type = sym->elem_type;
    return res;
}

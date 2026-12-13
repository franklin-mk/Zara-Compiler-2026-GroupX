%{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "symbol_table.h"
#include "semantic.h"

extern int yylex(void);
extern int yylineno;
void yyerror(const char *s);

static ParamInfo *make_param(const char *name, DataType type, DataType elem_type) {
    ParamInfo *p = (ParamInfo *)calloc(1, sizeof(ParamInfo));
    p->name = (char *)malloc(strlen(name) + 1);
    strcpy(p->name, name);
    p->type = type;
    p->elem_type = elem_type;
    return p;
}

static ArgNode *make_arg(ExprAttr expr) {
    ArgNode *a = (ArgNode *)calloc(1, sizeof(ArgNode));
    a->type = expr.type;
    a->elem_type = expr.elem_type;
    return a;
}
%}

%code requires {
    #include "symbol_table.h"
    #include "semantic.h"

    typedef struct TypeDesc {
        DataType base;
        DataType elem;
    } TypeDesc;
}

%union {
    int ival;
    double fval;
    char *sval;
    TypeDesc tdesc;
    ExprAttr expr;
    ParamInfo *plist;
    ArgNode *alist;
}

%token <ival> INT_LIT
%token <fval> FLOAT_LIT
%token <sval> STRING_LIT IDENT

%token KW_INT KW_FLOAT KW_STRING KW_ARRAY KW_STACK KW_VOID
%token KW_IF KW_ELSE KW_FOR KW_DO KW_WHILE KW_FUNC KW_METHOD KW_CLASS KW_RETURN
%token KW_PUSH KW_POP KW_PEEK
%token OP_EQ OP_NEQ OP_GE OP_LE OP_GT OP_LT OP_ASSIGN OP_MUL OP_DIV OP_SUB OP_ADD
%token LPAREN RPAREN LBRACE RBRACE LBRACK RBRACK SEMI COMMA DOT

%type <tdesc> type_spec base_type
%type <expr> expression opt_expr
%type <plist> param_list opt_param_list param
%type <alist> arg_list opt_arg_list

/* Resolve dangling-else and operator precedence (Week 4 conflict resolution) */
%nonassoc LOWER_THAN_ELSE
%nonassoc KW_ELSE

%right OP_ASSIGN
%left OP_EQ OP_NEQ
%left OP_GT OP_LT OP_GE OP_LE
%left OP_ADD OP_SUB
%left OP_MUL OP_DIV

%%

program
    : top_level_list
    ;

top_level_list
    : top_level_list top_level_item
    | /* empty */
    ;

top_level_item
    : var_decl
    | func_decl
    | class_decl
    | statement
    ;

base_type
    : KW_INT    { $$.base = TYPE_INT;    $$.elem = TYPE_VOID; }
    | KW_FLOAT  { $$.base = TYPE_FLOAT;  $$.elem = TYPE_VOID; }
    | KW_STRING { $$.base = TYPE_STRING; $$.elem = TYPE_VOID; }
    | KW_VOID   { $$.base = TYPE_VOID;   $$.elem = TYPE_VOID; }
    ;

type_spec
    : base_type
        { $$ = $1; }
    | KW_ARRAY OP_LT base_type OP_GT
        { $$.base = TYPE_ARRAY; $$.elem = $3.base; }
    | KW_STACK OP_LT base_type OP_GT
        { $$.base = TYPE_STACK; $$.elem = $3.base; }
    ;

var_decl
    : type_spec IDENT SEMI
        {
            declare_variable($2, $1.base, $1.elem, NULL, yylineno);
            free($2);
        }
    | type_spec IDENT OP_ASSIGN expression SEMI
        {
            declare_variable($2, $1.base, $1.elem, &$4, yylineno);
            free($2);
        }
    | type_spec IDENT LBRACK INT_LIT RBRACK SEMI
        {
            if ($1.base != TYPE_ARRAY) {
                semantic_error(yylineno, "Collection Type Mismatch",
                               "Bracket size declaration requires 'Array<Type>', got '%s'.",
                               datatype_to_str($1.base));
            }
            if ($4 <= 0) {
                semantic_error(yylineno, "Collection Type Mismatch",
                               "Array size for '%s' must be positive, got %d.", $2, $4);
            }
            declare_variable($2, $1.base, $1.elem, NULL, yylineno);
            free($2);
        }
    ;

class_decl
    : KW_CLASS IDENT LBRACE
        {
            if (!insert_symbol($2, SYM_CLASS, TYPE_OBJECT, TYPE_VOID, yylineno)) {
                semantic_error(yylineno, "Scope Error",
                               "Duplicate class declaration '%s'.", $2);
            }
            enter_scope($2);
            free($2);
        }
      class_body RBRACE
        {
            exit_scope();
        }
    ;

class_body
    : class_body class_member
    | /* empty */
    ;

class_member
    : var_decl
    | method_decl
    ;

func_decl
    : KW_FUNC type_spec IDENT LPAREN opt_param_list RPAREN
        {
            begin_function_decl($3, $2.base, $5, false, yylineno);
            free($3);
        }
      LBRACE stmt_list RBRACE
        {
            end_function_decl(yylineno);
        }
    ;

method_decl
    : KW_METHOD type_spec IDENT LPAREN opt_param_list RPAREN
        {
            begin_function_decl($3, $2.base, $5, true, yylineno);
            free($3);
        }
      LBRACE stmt_list RBRACE
        {
            end_function_decl(yylineno);
        }
    ;

opt_param_list
    : param_list { $$ = $1; }
    | /* empty */ { $$ = NULL; }
    ;

param_list
    : param
        { $$ = $1; }
    | param_list COMMA param
        {
            ParamInfo *curr = $1;
            while (curr->next) curr = curr->next;
            curr->next = $3;
            $$ = $1;
        }
    ;

param
    : type_spec IDENT
        {
            $$ = make_param($2, $1.base, $1.elem);
            free($2);
        }
    ;

stmt_list
    : stmt_list statement
    | /* empty */
    ;

block_stmt
    : LBRACE
        { enter_scope("Block"); }
      stmt_list RBRACE
        { exit_scope(); }
    ;

statement
    : var_decl
    | IDENT OP_ASSIGN expression SEMI
        {
            check_assignment($1, $3, yylineno);
            free($1);
        }
    | IDENT LBRACK expression RBRACK OP_ASSIGN expression SEMI
        {
            check_array_assignment($1, $3, $6, yylineno);
            free($1);
        }
    | IDENT DOT KW_PUSH LPAREN expression RPAREN SEMI
        {
            check_stack_push($1, $5, yylineno);
            free($1);
        }
    | expression SEMI
    | block_stmt
    | KW_IF LPAREN expression RPAREN
        { check_condition($3, "if", yylineno); }
      statement %prec LOWER_THAN_ELSE
    | KW_IF LPAREN expression RPAREN
        { check_condition($3, "if", yylineno); }
      statement KW_ELSE statement
    | KW_FOR LPAREN
        { enter_scope("ForLoop"); }
      for_init expression SEMI
        { check_condition($5, "for", yylineno); }
      for_step RPAREN statement
        { exit_scope(); }
    | KW_DO
        { enter_scope("DoWhileLoop"); }
      statement KW_WHILE LPAREN expression RPAREN SEMI
        {
            check_condition($6, "do-while", yylineno);
            exit_scope();
        }
    | KW_RETURN opt_expr SEMI
        {
            register_return_stmt(&$2, yylineno);
        }
    ;

for_init
    : var_decl
    | IDENT OP_ASSIGN expression SEMI
        { check_assignment($1, $3, yylineno); free($1); }
    | SEMI
    ;

for_step
    : IDENT OP_ASSIGN expression
        { check_assignment($1, $3, yylineno); free($1); }
    | /* empty */
    ;

opt_expr
    : expression { $$ = $1; }
    | /* empty */ { $$.type = TYPE_VOID; $$.elem_type = TYPE_VOID; $$.is_lvalue = false; }
    ;

expression
    : INT_LIT
        { $$.type = TYPE_INT; $$.elem_type = TYPE_VOID; $$.is_lvalue = false; }
    | FLOAT_LIT
        { $$.type = TYPE_FLOAT; $$.elem_type = TYPE_VOID; $$.is_lvalue = false; }
    | STRING_LIT
        { $$.type = TYPE_STRING; $$.elem_type = TYPE_VOID; $$.is_lvalue = false; free($1); }
    | IDENT
        {
            $$ = resolve_identifier($1, yylineno);
            free($1);
        }
    | IDENT LBRACK expression RBRACK
        {
            $$ = check_array_access($1, $3, yylineno);
            free($1);
        }
    | IDENT LPAREN opt_arg_list RPAREN
        {
            $$ = check_function_call($1, $3, yylineno);
            free($1);
        }
    | IDENT DOT KW_POP LPAREN RPAREN
        {
            $$ = check_stack_pop_or_peek($1, "pop", yylineno);
            free($1);
        }
    | IDENT DOT KW_PEEK LPAREN RPAREN
        {
            $$ = check_stack_pop_or_peek($1, "peek", yylineno);
            free($1);
        }
    | expression OP_MUL expression
        { $$ = check_binary_arith("*", $1, $3, yylineno); }
    | expression OP_DIV expression
        { $$ = check_binary_arith("/", $1, $3, yylineno); }
    | expression OP_SUB expression
        { $$ = check_binary_arith("-", $1, $3, yylineno); }
    | expression OP_ADD expression
        { $$ = check_binary_arith("+", $1, $3, yylineno); }
    | expression OP_GT expression
        { $$ = check_relational(">", $1, $3, yylineno); }
    | expression OP_LT expression
        { $$ = check_relational("<", $1, $3, yylineno); }
    | expression OP_GE expression
        { $$ = check_relational(">=", $1, $3, yylineno); }
    | expression OP_LE expression
        { $$ = check_relational("<=", $1, $3, yylineno); }
    | expression OP_EQ expression
        { $$ = check_relational("==", $1, $3, yylineno); }
    | expression OP_NEQ expression
        { $$ = check_relational("!=", $1, $3, yylineno); }
    | LPAREN expression RPAREN
        { $$ = $2; }
    ;

opt_arg_list
    : arg_list { $$ = $1; }
    | /* empty */ { $$ = NULL; }
    ;

arg_list
    : expression
        { $$ = make_arg($1); }
    | arg_list COMMA expression
        {
            ArgNode *curr = $1;
            while (curr->next) curr = curr->next;
            curr->next = make_arg($3);
            $$ = $1;
        }
    ;

%%

void yyerror(const char *s) {
    fprintf(stderr, "[Line %d] [Syntax Error] %s\n", yylineno, s);
}

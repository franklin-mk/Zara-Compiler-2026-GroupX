%{
#include "parser.tab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dup_lexeme(const char *s) {
    char *p = (char *)malloc(strlen(s) + 1);
    if (p) strcpy(p, s);
    return p;
}
%}

%option noyywrap
%option yylineno

DIGIT       [0-9]
ID          [a-zA-Z_][a-zA-Z0-9_]*

%%

[ \t\r\n]+                  { /* Skip whitespace */ }
"//".*                      { /* Skip single-line comment */ }
"/*"([^*]|\*+[^*/])*\*+"/"  { /* Skip multi-line comment */ }

"Integer"                   { return KW_INT; }
"Float"                     { return KW_FLOAT; }
"String"                    { return KW_STRING; }
"Array"                     { return KW_ARRAY; }
"Stack"                     { return KW_STACK; }
"Void"                      { return KW_VOID; }

"if"                        { return KW_IF; }
"else"                      { return KW_ELSE; }
"for"                       { return KW_FOR; }
"do"                        { return KW_DO; }
"while"                     { return KW_WHILE; }
"func"                      { return KW_FUNC; }
"method"                    { return KW_METHOD; }
"class"                     { return KW_CLASS; }
"return"                    { return KW_RETURN; }
"push"                      { return KW_PUSH; }
"pop"                       { return KW_POP; }
"peek"                      { return KW_PEEK; }

"=="                        { return OP_EQ; }
"!="                        { return OP_NEQ; }
">="                        { return OP_GE; }
"<="                        { return OP_LE; }
">"                         { return OP_GT; }
"<"                         { return OP_LT; }
"="                         { return OP_ASSIGN; }
"*"                         { return OP_MUL; }
"/"                         { return OP_DIV; }
"-"                         { return OP_SUB; }
"+"                         { return OP_ADD; }

"("                         { return LPAREN; }
")"                         { return RPAREN; }
"{"                         { return LBRACE; }
"}"                         { return RBRACE; }
"["                         { return LBRACK; }
"]"                         { return RBRACK; }
";"                         { return SEMI; }
","                         { return COMMA; }
"."                         { return DOT; }

{DIGIT}+"."{DIGIT}+         { yylval.fval = atof(yytext); return FLOAT_LIT; }
{DIGIT}+                    { yylval.ival = atoi(yytext); return INT_LIT; }
\"([^\"\\]|\\.)*\"          { yylval.sval = dup_lexeme(yytext); return STRING_LIT; }
{ID}                        { yylval.sval = dup_lexeme(yytext); return IDENT; }

.                           {
                              fprintf(stderr, "[Line %d] [Lexical Error] Unexpected character '%s'\n",
                                      yylineno, yytext);
                            }

%%

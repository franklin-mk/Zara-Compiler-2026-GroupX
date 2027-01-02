%language "c++"
%require "3.2"

%define api.namespace {zara::bison}
%define api.parser.class {parser}
%define api.value.type variant
%define api.token.constructor
%define parse.error custom
%locations
%define parse.lac full
%parse-param { ::BUParser& buParser }
%lex-param { ::BUParser& buParser }

%code requires {
  #include <optional>
  #include <string>
  #include <utility>
  #include <vector>

  #include "BUParser.hpp"

  struct BUParserFunctionTail {
    std::vector<zara::ast::Parameter> parameters;
    zara::ast::BlockStmt body;
  };

  struct BUParserClassBody {
    std::vector<zara::ast::VarDeclStmt> fields;
    std::vector<zara::ast::FunctionDeclStmt> methods;
  };
}

%code provides {
  namespace zara::bison {
  parser::symbol_type yylex(::BUParser& buParser);
  }
}

%code {
  #include <cstddef>
  #include <utility>

  using namespace zara::ast;

  namespace {
  [[nodiscard]] size_t buLine(const zara::bison::location& sourceLocation) {
    return static_cast<size_t>(sourceLocation.begin.line);
  }

  [[nodiscard]] size_t buColumn(const zara::bison::location& sourceLocation) {
    return static_cast<size_t>(sourceLocation.begin.column);
  }
  } // namespace
}

// Tokens carrying lexemes from the symbol table.
%token <std::string> INTEGERLIT "integer literal"
%token <std::string> FLOATLIT "float literal"
%token <std::string> STRINGLIT "string literal"
%token <std::string> BOOLLIT "boolean literal"
%token <std::string> IDENTIFIER "identifier"

// Keywords.
%token STRINGKW "string"
%token FLOATKW "float"
%token INTEGERKW "int"
%token BOOLKW "bool"
%token ARRAYKW "array"
%token STACKKW "stack"
%token IF "if"
%token ELSE "else"
%token DO "do"
%token WHILE "while"
%token FOR "for"
%token FUNCTION "function"
%token RETURN "return"
%token CLASS "class"
%token NEW "new"
%token EXTENDS "extends"
%token THIS "this"
%token SUPERKW "super"
%token EXTERN "extern"

// Operators and delimiters.
%token ASSIGNMENT "="
%token EQUALITY "=="
%token NOTEQUAL "!="
%token GREATEREQUAL ">="
%token LESSTHAN "<"
%token LESSEQUAL "<="
%token AND "&&"
%token OR "||"
%token NOT "!"
%token MULTIPLICATION "*"
%token DIVISION "/"
%token SUBTRACTION "-"
%token ADDITION "+"
%token GREATERTHAN ">"
%token SEMICOLON ";"
%token COMMA ","
%token DOT "."
%token LEFTPAREN "("
%token RIGHTPAREN ")"
%token LEFTBRACE "{"
%token RIGHTBRACE "}"
%token LEFTBRACKET "["
%token RIGHTBRACKET "]"
%token ARRAY_SUFFIX "[]"

// The dangling-else conflict is resolved in favour of shifting ELSE, which
// binds an else to the nearest unmatched if (the same behaviour as TDParser).
%precedence IF_WITHOUT_ELSE
%precedence ELSE

%type <zara::ast::StmtPtr> program_item
%type <zara::ast::StmtPtr> block_item
%type <std::vector<zara::ast::StmtPtr>> block_items
%type <zara::ast::StmtPtr> statement
%type <zara::ast::StmtPtr> if_statement
%type <zara::ast::StmtPtr> for_statement
%type <zara::ast::StmtPtr> while_statement
%type <zara::ast::StmtPtr> do_while_statement
%type <zara::ast::StmtPtr> return_statement
%type <zara::ast::StmtPtr> expression_statement
%type <zara::ast::StmtPtr> class_declaration
%type <zara::ast::StmtPtr> for_initializer
%type <zara::ast::StmtPtr> for_initializer_declaration
%type <zara::ast::StmtPtr> for_initializer_expression

%type <zara::ast::ExprPtr> expression
%type <zara::ast::ExprPtr> assignment
%type <zara::ast::ExprPtr> logical_or
%type <zara::ast::ExprPtr> logical_and
%type <zara::ast::ExprPtr> equality
%type <zara::ast::ExprPtr> relational
%type <zara::ast::ExprPtr> additive
%type <zara::ast::ExprPtr> multiplicative
%type <zara::ast::ExprPtr> unary
%type <zara::ast::ExprPtr> postfix
%type <zara::ast::ExprPtr> primary
%type <zara::ast::ExprPtr> statement_expression
%type <zara::ast::ExprPtr> statement_assignment
%type <zara::ast::ExprPtr> statement_logical_or
%type <zara::ast::ExprPtr> statement_logical_and
%type <zara::ast::ExprPtr> statement_equality
%type <zara::ast::ExprPtr> statement_relational
%type <zara::ast::ExprPtr> statement_additive
%type <zara::ast::ExprPtr> statement_multiplicative
%type <zara::ast::ExprPtr> statement_unary
%type <zara::ast::ExprPtr> statement_postfix
%type <zara::ast::ExprPtr> statement_primary
%type <zara::ast::ExprPtr> condition_expression
%type <zara::ast::ExprPtr> update_expression
%type <zara::ast::ExprPtr> return_value
%type <zara::ast::ExprPtr> variable_initializer

%type <zara::ast::VarDeclStmt> variable_declaration
%type <zara::ast::VarDeclStmt> variable_declaration_core
%type <zara::ast::FunctionDeclStmt> function_declaration
%type <zara::ast::BlockStmt> block_statement

%type <zara::ast::Parameter> parameter
%type <std::vector<zara::ast::Parameter>> parameter_list
%type <std::vector<zara::ast::ExprPtr>> argument_list
%type <std::vector<zara::ast::ExprPtr>> expression_list
%type <std::vector<zara::ast::ExprPtr>> initializer_list

%type <std::string> base_type type_name typed_type_name
%type <std::optional<std::string>> class_extends
%type <BUParserFunctionTail> function_tail
%type <std::vector<zara::ast::Parameter>> function_tail_extern
%type <BUParserClassBody> class_body

%start program

%%

program:
    %empty
  | program program_item {
      if ($2) {
        buParser.appendTopLevelStatement(std::move($2));
      }
    }
  ;

program_item:
    class_declaration {
      $$ = std::move($1);
    }
  | function_declaration {
      $$ = makeStatement<FunctionDeclStmt>($1.line, $1.column, std::move($1));
    }
  | block_item {
      $$ = std::move($1);
    }
  | error RIGHTBRACE {
      yyerrok;
      $$ = nullptr;
    }
  ;

block_item:
    statement {
      $$ = std::move($1);
    }
  | error SEMICOLON {
      yyerrok;
      $$ = nullptr;
    }
  ;

statement:
    variable_declaration {
      $$ = makeStatement<VarDeclStmt>(
          $1.line, $1.column, std::move($1));
    }
  | if_statement { $$ = std::move($1); }
  | for_statement { $$ = std::move($1); }
  | while_statement { $$ = std::move($1); }
  | do_while_statement { $$ = std::move($1); }
  | return_statement { $$ = std::move($1); }
  | block_statement {
      $$ = makeStatement<BlockStmt>($1.line, $1.column, std::move($1));
    }
  | expression_statement { $$ = std::move($1); }
  ;

block_statement:
    LEFTBRACE block_items RIGHTBRACE {
      $$ = BlockStmt{
          .line = buLine(@1),
          .column = buColumn(@1),
          .statements = std::move($2),
      };
    }
  | LEFTBRACE block_items error RIGHTBRACE {
      yyerrok;
      $$ = BlockStmt{
          .line = buLine(@1),
          .column = buColumn(@1),
          .statements = std::move($2),
      };
    }
  ;

block_items:
    %empty { $$ = std::vector<zara::ast::StmtPtr>{}; }
  | block_items block_item {
      $$ = std::move($1);
      if ($2) {
        $$.push_back(std::move($2));
      }
    }
  ;

if_statement:
    IF LEFTPAREN expression RIGHTPAREN statement %prec IF_WITHOUT_ELSE {
      $$ = makeStatement<IfStmt>(buLine(@1), buColumn(@1),
                                 std::move($3), std::move($5), nullptr);
    }
  | IF LEFTPAREN expression RIGHTPAREN statement ELSE statement {
      $$ = makeStatement<IfStmt>(buLine(@1), buColumn(@1),
                                 std::move($3), std::move($5), std::move($7));
    }
  ;

for_statement:
    FOR LEFTPAREN for_initializer SEMICOLON condition_expression SEMICOLON
        update_expression RIGHTPAREN statement {
      $$ = makeStatement<ForStmt>(buLine(@1), buColumn(@1),
                                  std::move($3), std::move($5),
                                  std::move($7), std::move($9));
    }
  ;

for_initializer:
    %empty { $$ = nullptr; }
  | for_initializer_declaration { $$ = std::move($1); }
  | for_initializer_expression { $$ = std::move($1); }
  ;

for_initializer_declaration:
    variable_declaration_core {
      $$ = makeStatement<VarDeclStmt>($1.line, $1.column, std::move($1));
    }
  ;

for_initializer_expression:
    expression {
      $$ = makeStatement<ExprStmt>(buLine(@1), buColumn(@1),
                                   std::move($1));
    }
  ;

condition_expression:
    %empty { $$ = nullptr; }
  | expression { $$ = std::move($1); }
  ;

update_expression:
    %empty { $$ = nullptr; }
  | expression { $$ = std::move($1); }
  ;

while_statement:
    WHILE LEFTPAREN expression RIGHTPAREN statement {
      $$ = makeStatement<WhileStmt>(buLine(@1), buColumn(@1),
                                    std::move($3), std::move($5));
    }
  ;

do_while_statement:
    DO statement WHILE LEFTPAREN expression RIGHTPAREN SEMICOLON {
      $$ = makeStatement<DoWhileStmt>(buLine(@1), buColumn(@1),
                                      std::move($2), std::move($5));
    }
  ;

return_statement:
    RETURN return_value SEMICOLON {
      $$ = makeStatement<ReturnStmt>(buLine(@1), buColumn(@1),
                                     std::move($2));
    }
  ;

return_value:
    %empty { $$ = nullptr; }
  | expression { $$ = std::move($1); }
  ;

expression_statement:
    statement_expression SEMICOLON {
      $$ = makeStatement<ExprStmt>(buLine(@1), buColumn(@1),
                                   std::move($1));
    }
  ;

// A statement may not begin with an initializer list: a leading '{' always
// starts a block, exactly like TDParser.  This restriction only applies to the
// leftmost primary; initializer lists remain available everywhere else.
statement_expression:
    statement_assignment { $$ = std::move($1); }
  ;

statement_assignment:
    statement_logical_or { $$ = std::move($1); }
  | statement_logical_or ASSIGNMENT assignment {
      if (!BUParser::isAssignableTarget($1.get())) {
        throw parser::syntax_error(@2, "Invalid assignment target.");
      }
      $$ = makeExpression<AssignExpr>(buLine(@2), buColumn(@2),
                                      std::move($1), std::move($3));
    }
  ;

statement_logical_or:
    statement_logical_and { $$ = std::move($1); }
  | statement_logical_or OR logical_and {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::OR,
                                      std::move($1), std::move($3));
    }
  ;

statement_logical_and:
    statement_equality { $$ = std::move($1); }
  | statement_logical_and AND equality {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::AND,
                                      std::move($1), std::move($3));
    }
  ;

statement_equality:
    statement_relational { $$ = std::move($1); }
  | statement_equality EQUALITY relational {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::EQUAL,
                                      std::move($1), std::move($3));
    }
  | statement_equality NOTEQUAL relational {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::NOTEQUAL,
                                      std::move($1), std::move($3));
    }
  ;

statement_relational:
    statement_additive { $$ = std::move($1); }
  | statement_relational GREATERTHAN additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::GREATERTHAN,
                                      std::move($1), std::move($3));
    }
  | statement_relational GREATEREQUAL additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::GREATEREQUAL,
                                      std::move($1), std::move($3));
    }
  | statement_relational LESSTHAN additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::LESSTHAN,
                                      std::move($1), std::move($3));
    }
  | statement_relational LESSEQUAL additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::LESSEQUAL,
                                      std::move($1), std::move($3));
    }
  ;

statement_additive:
    statement_multiplicative { $$ = std::move($1); }
  | statement_additive ADDITION multiplicative {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::ADD,
                                      std::move($1), std::move($3));
    }
  | statement_additive SUBTRACTION multiplicative {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::SUBTRACT,
                                      std::move($1), std::move($3));
    }
  ;

statement_multiplicative:
    statement_unary { $$ = std::move($1); }
  | statement_multiplicative MULTIPLICATION unary {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::MULTIPLY,
                                      std::move($1), std::move($3));
    }
  | statement_multiplicative DIVISION unary {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::DIVIDE,
                                      std::move($1), std::move($3));
    }
  ;

statement_unary:
    statement_postfix { $$ = std::move($1); }
  | ADDITION unary {
      $$ = makeExpression<UnaryExpr>(buLine(@1), buColumn(@1),
                                     OperatorType::ADD, std::move($2));
    }
  | SUBTRACTION unary {
      $$ = makeExpression<UnaryExpr>(buLine(@1), buColumn(@1),
                                     OperatorType::SUBTRACT, std::move($2));
    }
  | NOT unary {
      $$ = makeExpression<UnaryExpr>(buLine(@1), buColumn(@1),
                                     OperatorType::NOT, std::move($2));
    }
  ;

statement_postfix:
    statement_primary { $$ = std::move($1); }
  | statement_postfix LEFTPAREN argument_list RIGHTPAREN {
      if (!BUParser::isCallableExpression($1.get())) {
        throw parser::syntax_error(@2, "Expression is not callable.");
      }
      $$ = makeExpression<CallExpr>(buLine(@2), buColumn(@2),
                                    std::move($1), std::move($3));
    }
  | statement_postfix DOT IDENTIFIER {
      if (!BUParser::supportsMemberAccess($1.get())) {
        throw parser::syntax_error(@2,
                                   "Invalid target for member access '.'.");
      }
      $$ = makeExpression<MemberAccessExpr>(buLine(@2), buColumn(@2),
                                            std::move($1), std::move($3));
    }
  | statement_postfix LEFTBRACKET expression RIGHTBRACKET {
      if (!BUParser::isIndexableExpression($1.get())) {
        throw parser::syntax_error(@2, "Expression cannot be indexed.");
      }
      $$ = makeExpression<IndexExpr>(buLine(@2), buColumn(@2),
                                     std::move($1), std::move($3));
    }
  ;

statement_primary:
    INTEGERLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::INT, std::move($1));
    }
  | FLOATLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::FLOAT, std::move($1));
    }
  | STRINGLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::STRING, std::move($1));
    }
  | BOOLLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::BOOL, std::move($1));
    }
  | IDENTIFIER {
      $$ = makeExpression<IdentifierExpr>(buLine(@1), buColumn(@1),
                                          std::move($1));
    }
  | THIS {
      $$ = makeExpression<ThisExpr>(buLine(@1), buColumn(@1));
    }
  | SUPERKW {
      $$ = makeExpression<SuperExpr>(buLine(@1), buColumn(@1));
    }
  | LEFTPAREN expression RIGHTPAREN {
      $$ = std::move($2);
    }
  | NEW type_name LEFTPAREN argument_list RIGHTPAREN {
      $$ = makeExpression<NewExpr>(buLine(@1), buColumn(@1),
                                   std::move($2), std::move($4), nullptr, false);
    }
  | NEW type_name LEFTBRACKET expression RIGHTBRACKET {
      $$ = makeExpression<NewExpr>(buLine(@1), buColumn(@1),
                                   std::move($2), std::vector<ExprPtr>{},
                                   std::move($4), true);
    }
  ;

variable_declaration:
    variable_declaration_core SEMICOLON {
      $$ = std::move($1);
    }
  ;

variable_declaration_core:
    typed_type_name IDENTIFIER variable_initializer {
      $$ = VarDeclStmt{
          .line = buLine(@1),
          .column = buColumn(@1),
          .typeName = std::move($1),
          .name = std::move($2),
          .initializer = std::move($3),
      };
    }
  ;

variable_initializer:
    %empty { $$ = nullptr; }
  | ASSIGNMENT expression { $$ = std::move($2); }
  ;

function_declaration:
    FUNCTION IDENTIFIER function_tail {
      $$ = FunctionDeclStmt{
          .line = buLine(@1),
          .column = buColumn(@1),
          .name = std::move($2),
          .returnType = std::nullopt,
          .parameters = std::move($3.parameters),
          .body = std::move($3.body),
          .isExtern = false,
      };
    }
  | FUNCTION typed_type_name IDENTIFIER function_tail {
      $$ = FunctionDeclStmt{
          .line = buLine(@1),
          .column = buColumn(@1),
          .name = std::move($3),
          .returnType = std::move($2),
          .parameters = std::move($4.parameters),
          .body = std::move($4.body),
          .isExtern = false,
      };
    }
  | EXTERN FUNCTION IDENTIFIER function_tail_extern {
      $$ = FunctionDeclStmt{
          .line = buLine(@2),
          .column = buColumn(@2),
          .name = std::move($3),
          .returnType = std::nullopt,
          .parameters = std::move($4),
          .body = zara::ast::BlockStmt{.line = buLine(@2), .column = buColumn(@2), .statements = {}},
          .isExtern = true,
      };
    }
  | EXTERN FUNCTION typed_type_name IDENTIFIER function_tail_extern {
      $$ = FunctionDeclStmt{
          .line = buLine(@2),
          .column = buColumn(@2),
          .name = std::move($4),
          .returnType = std::move($3),
          .parameters = std::move($5),
          .body = zara::ast::BlockStmt{.line = buLine(@2), .column = buColumn(@2), .statements = {}},
          .isExtern = true,
      };
    }
  ;

function_tail:
    LEFTPAREN parameter_list RIGHTPAREN block_statement {
      $$ = BUParserFunctionTail{
          .parameters = std::move($2),
          .body = std::move($4),
      };
    }
  ;

function_tail_extern:
    LEFTPAREN parameter_list RIGHTPAREN SEMICOLON {
      $$ = std::move($2);
    }
  ;

parameter_list:
    %empty { $$ = std::vector<zara::ast::Parameter>{}; }
  | parameter {
      $$ = std::vector<zara::ast::Parameter>{};
      $$.push_back(std::move($1));
    }
  | parameter_list COMMA parameter {
      $$ = std::move($1);
      $$.push_back(std::move($3));
    }
  ;

parameter:
    typed_type_name IDENTIFIER {
      $$ = Parameter{
          .typeName = std::move($1),
          .name = std::move($2),
          .line = buLine(@1),
          .column = buColumn(@1),
      };
    }
  ;

class_declaration:
    CLASS IDENTIFIER class_extends LEFTBRACE class_body RIGHTBRACE {
      $$ = makeStatement<ClassDeclStmt>(
          buLine(@1), buColumn(@1), std::move($2), std::move($3),
          std::move($5.fields), std::move($5.methods));
    }
  | CLASS IDENTIFIER class_extends LEFTBRACE class_body error RIGHTBRACE {
      yyerrok;
      $$ = nullptr;
    }
  ;

class_extends:
    %empty { $$ = std::nullopt; }
  | EXTENDS IDENTIFIER { $$ = std::move($2); }
  ;

class_body:
    %empty { $$ = BUParserClassBody{}; }
  | class_body variable_declaration {
      $$ = std::move($1);
      $$.fields.push_back(std::move($2));
    }
  | class_body function_declaration {
      $$ = std::move($1);
      $$.methods.push_back(std::move($2));
    }
  | class_body error SEMICOLON {
      yyerrok;
      $$ = std::move($1);
    }
  | class_body RETURN expression SEMICOLON {
      throw parser::syntax_error(@2, "Expected field or method declaration in class body.");
    }
  ;

type_name:
    base_type { $$ = std::move($1); }
  ;

typed_type_name:
    type_name { $$ = std::move($1); }
  | type_name ARRAY_SUFFIX { $$ = std::move($1) + "[]"; }
  ;

base_type:
    STRINGKW { $$ = "string"; }
  | FLOATKW { $$ = "float"; }
  | INTEGERKW { $$ = "int"; }
  | BOOLKW { $$ = "bool"; }
  | ARRAYKW { $$ = "array"; }
  | STACKKW { $$ = "stack"; }
  | IDENTIFIER { $$ = std::move($1); }
  ;

expression:
    assignment { $$ = std::move($1); }
  ;

assignment:
    logical_or { $$ = std::move($1); }
  | logical_or ASSIGNMENT assignment {
      if (!BUParser::isAssignableTarget($1.get())) {
        throw parser::syntax_error(@2, "Invalid assignment target.");
      }
      $$ = makeExpression<AssignExpr>(buLine(@2), buColumn(@2),
                                      std::move($1), std::move($3));
    }
  ;

logical_or:
    logical_and { $$ = std::move($1); }
  | logical_or OR logical_and {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::OR,
                                      std::move($1), std::move($3));
    }
  ;

logical_and:
    equality { $$ = std::move($1); }
  | logical_and AND equality {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::AND,
                                      std::move($1), std::move($3));
    }
  ;

equality:
    relational { $$ = std::move($1); }
  | equality EQUALITY relational {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::EQUAL,
                                      std::move($1), std::move($3));
    }
  | equality NOTEQUAL relational {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::NOTEQUAL,
                                      std::move($1), std::move($3));
    }
  ;

relational:
    additive { $$ = std::move($1); }
  | relational GREATERTHAN additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::GREATERTHAN,
                                      std::move($1), std::move($3));
    }
  | relational GREATEREQUAL additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::GREATEREQUAL,
                                      std::move($1), std::move($3));
    }
  | relational LESSTHAN additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::LESSTHAN,
                                      std::move($1), std::move($3));
    }
  | relational LESSEQUAL additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::LESSEQUAL,
                                      std::move($1), std::move($3));
    }
  ;

additive:
    multiplicative { $$ = std::move($1); }
  | additive ADDITION multiplicative {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::ADD,
                                      std::move($1), std::move($3));
    }
  | additive SUBTRACTION multiplicative {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::SUBTRACT,
                                      std::move($1), std::move($3));
    }
  ;

multiplicative:
    unary { $$ = std::move($1); }
  | multiplicative MULTIPLICATION unary {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::MULTIPLY,
                                      std::move($1), std::move($3));
    }
  | multiplicative DIVISION unary {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::DIVIDE,
                                      std::move($1), std::move($3));
    }
  ;

unary:
    postfix { $$ = std::move($1); }
  | ADDITION unary {
      $$ = makeExpression<UnaryExpr>(buLine(@1), buColumn(@1),
                                     OperatorType::ADD, std::move($2));
    }
  | SUBTRACTION unary {
      $$ = makeExpression<UnaryExpr>(buLine(@1), buColumn(@1),
                                     OperatorType::SUBTRACT, std::move($2));
    }
  | NOT unary {
      $$ = makeExpression<UnaryExpr>(buLine(@1), buColumn(@1),
                                     OperatorType::NOT, std::move($2));
    }
  ;

postfix:
    primary { $$ = std::move($1); }
  | postfix LEFTPAREN argument_list RIGHTPAREN {
      if (!BUParser::isCallableExpression($1.get())) {
        throw parser::syntax_error(@2, "Expression is not callable.");
      }
      $$ = makeExpression<CallExpr>(buLine(@2), buColumn(@2),
                                    std::move($1), std::move($3));
    }
  | postfix DOT IDENTIFIER {
      if (!BUParser::supportsMemberAccess($1.get())) {
        throw parser::syntax_error(@2,
                                   "Invalid target for member access '.'.");
      }
      $$ = makeExpression<MemberAccessExpr>(buLine(@2), buColumn(@2),
                                            std::move($1), std::move($3));
    }
  | postfix LEFTBRACKET expression RIGHTBRACKET {
      if (!BUParser::isIndexableExpression($1.get())) {
        throw parser::syntax_error(@2, "Expression cannot be indexed.");
      }
      $$ = makeExpression<IndexExpr>(buLine(@2), buColumn(@2),
                                     std::move($1), std::move($3));
    }
  ;

primary:
    INTEGERLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::INT, std::move($1));
    }
  | FLOATLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::FLOAT, std::move($1));
    }
  | STRINGLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::STRING, std::move($1));
    }
  | BOOLLIT {
      $$ = makeExpression<LiteralExpr>(buLine(@1), buColumn(@1),
                                       LiteralKind::BOOL, std::move($1));
    }
  | IDENTIFIER {
      $$ = makeExpression<IdentifierExpr>(buLine(@1), buColumn(@1),
                                          std::move($1));
    }
  | THIS {
      $$ = makeExpression<ThisExpr>(buLine(@1), buColumn(@1));
    }
  | SUPERKW {
      $$ = makeExpression<SuperExpr>(buLine(@1), buColumn(@1));
    }
  | LEFTPAREN expression RIGHTPAREN {
      $$ = std::move($2);
    }
  | LEFTBRACE initializer_list RIGHTBRACE {
      $$ = makeExpression<InitializerListExpr>(buLine(@1),
                                               buColumn(@1),
                                               std::move($2));
    }
  | NEW type_name LEFTPAREN argument_list RIGHTPAREN {
      $$ = makeExpression<NewExpr>(buLine(@1), buColumn(@1),
                                   std::move($2), std::move($4), nullptr, false);
    }
  | NEW type_name LEFTBRACKET expression RIGHTBRACKET {
      $$ = makeExpression<NewExpr>(buLine(@1), buColumn(@1),
                                   std::move($2), std::vector<ExprPtr>{},
                                   std::move($4), true);
    }
  ;

argument_list:
    %empty { $$ = std::vector<zara::ast::ExprPtr>{}; }
  | expression_list { $$ = std::move($1); }
  ;

initializer_list:
    %empty { $$ = std::vector<zara::ast::ExprPtr>{}; }
  | expression_list { $$ = std::move($1); }
  ;

expression_list:
    expression {
      $$ = std::vector<zara::ast::ExprPtr>{};
      $$.push_back(std::move($1));
    }
  | expression_list COMMA expression {
      $$ = std::move($1);
      $$.push_back(std::move($3));
    }
  ;

%%

namespace zara::bison {

parser::symbol_type yylex(::BUParser& buParser) {
  const Token& token = buParser.advanceToken();
  const parser::location_type tokenLocation(
      nullptr, static_cast<int>(token.line), static_cast<int>(token.column));

  switch (token.type) {
  case TokenType::INTEGERLIT:
    return parser::make_INTEGERLIT(buParser.resolveTokenLexeme(token),
                                   tokenLocation);
  case TokenType::FLOATLIT:
    return parser::make_FLOATLIT(buParser.resolveTokenLexeme(token),
                                 tokenLocation);
  case TokenType::STRINGLIT:
    return parser::make_STRINGLIT(buParser.resolveTokenLexeme(token),
                                  tokenLocation);
  case TokenType::BOOLLIT:
    return parser::make_BOOLLIT(buParser.resolveTokenLexeme(token),
                                tokenLocation);
  case TokenType::IDENTIFIER:
    return parser::make_IDENTIFIER(buParser.resolveTokenLexeme(token),
                                   tokenLocation);

  case TokenType::STRINGKW:
    return parser::make_STRINGKW(tokenLocation);
  case TokenType::FLOATKW:
    return parser::make_FLOATKW(tokenLocation);
  case TokenType::INTEGERKW:
    return parser::make_INTEGERKW(tokenLocation);
  case TokenType::BOOLKW:
    return parser::make_BOOLKW(tokenLocation);
  case TokenType::ARRAYKW:
    return parser::make_ARRAYKW(tokenLocation);
  case TokenType::STACKKW:
    return parser::make_STACKKW(tokenLocation);
  case TokenType::IF:
    return parser::make_IF(tokenLocation);
  case TokenType::ELSE:
    return parser::make_ELSE(tokenLocation);
  case TokenType::DO:
    return parser::make_DO(tokenLocation);
  case TokenType::WHILE:
    return parser::make_WHILE(tokenLocation);
  case TokenType::FOR:
    return parser::make_FOR(tokenLocation);
  case TokenType::FUNCTION:
    return parser::make_FUNCTION(tokenLocation);
  case TokenType::RETURN:
    return parser::make_RETURN(tokenLocation);
  case TokenType::CLASS:
    return parser::make_CLASS(tokenLocation);
  case TokenType::NEW:
    return parser::make_NEW(tokenLocation);
  case TokenType::EXTENDS:
    return parser::make_EXTENDS(tokenLocation);
  case TokenType::THIS:
    return parser::make_THIS(tokenLocation);
  case TokenType::SUPERKW:
    return parser::make_SUPERKW(tokenLocation);
  case TokenType::EXTERN:
    return parser::make_EXTERN(tokenLocation);

  case TokenType::ASSIGNMENT:
    return parser::make_ASSIGNMENT(tokenLocation);
  case TokenType::EQUALITY:
    return parser::make_EQUALITY(tokenLocation);
  case TokenType::NOTEQUAL:
    return parser::make_NOTEQUAL(tokenLocation);
  case TokenType::GREATEREQUAL:
    return parser::make_GREATEREQUAL(tokenLocation);
  case TokenType::LESSTHAN:
    return parser::make_LESSTHAN(tokenLocation);
  case TokenType::LESSEQUAL:
    return parser::make_LESSEQUAL(tokenLocation);
  case TokenType::AND:
    return parser::make_AND(tokenLocation);
  case TokenType::OR:
    return parser::make_OR(tokenLocation);
  case TokenType::NOT:
    return parser::make_NOT(tokenLocation);
  case TokenType::MULTIPLICATION:
    return parser::make_MULTIPLICATION(tokenLocation);
  case TokenType::DIVISION:
    return parser::make_DIVISION(tokenLocation);
  case TokenType::SUBTRACTION:
    return parser::make_SUBTRACTION(tokenLocation);
  case TokenType::ADDITION:
    return parser::make_ADDITION(tokenLocation);
  case TokenType::GREATERTHAN:
    return parser::make_GREATERTHAN(tokenLocation);
  case TokenType::SEMICOLON:
    return parser::make_SEMICOLON(tokenLocation);
  case TokenType::COMMA:
    return parser::make_COMMA(tokenLocation);
  case TokenType::DOT:
    return parser::make_DOT(tokenLocation);
  case TokenType::LEFTPAREN:
    return parser::make_LEFTPAREN(tokenLocation);
  case TokenType::RIGHTPAREN:
    return parser::make_RIGHTPAREN(tokenLocation);
  case TokenType::LEFTBRACE:
    return parser::make_LEFTBRACE(tokenLocation);
  case TokenType::RIGHTBRACE:
    return parser::make_RIGHTBRACE(tokenLocation);
  case TokenType::LEFTBRACKET:
    return parser::make_LEFTBRACKET(tokenLocation);
  case TokenType::RIGHTBRACKET:
    return parser::make_RIGHTBRACKET(tokenLocation);
  case TokenType::ARRAY_SUFFIX:
    return parser::make_ARRAY_SUFFIX(tokenLocation);

  case TokenType::ENDOFFILE:
    return parser::make_YYEOF(tokenLocation);
  }

  throw parser::syntax_error(tokenLocation, "Unknown token.");
}

void parser::error(const location_type& errorLocation,
                   const std::string& message) {
  buParser.reportError(static_cast<size_t>(errorLocation.begin.line),
                       static_cast<size_t>(errorLocation.begin.column),
                       message);
}

void parser::report_syntax_error(const context& ctx) const {
  // Produce the same messages as TDParser by mapping Bison's expected-token
  // set and the lookahead token to TD's context-specific diagnostics.
  const auto &loc = ctx.location();
  const size_t line = static_cast<size_t>(loc.begin.line);
  const size_t column = static_cast<size_t>(loc.begin.column);

  const symbol_kind_type lookahead = ctx.token();
  const size_t curIdx = buParser.currentTokenIndex();
  // advanceToken() increments past non-EOF tokens, but not past EOF.
  const bool lookaheadIsEof = (lookahead == symbol_kind::S_YYEOF);
  const size_t lookaheadIdx = lookaheadIsEof ? curIdx : (curIdx > 0 ? curIdx - 1 : 0);
  const TokenType prevType = (lookaheadIdx > 0) ? buParser.tokenAt(lookaheadIdx - 1).type : TokenType::ENDOFFILE;

  enum { MAX_EXPECTED = 32 };
  symbol_kind_type expected[MAX_EXPECTED];
  const int rawCount = ctx.expected_tokens(expected, MAX_EXPECTED);
  // The postfix '[]' array-suffix token is an alternative to IDENTIFIER after
  // a type name; normalize it so declaration diagnostics stay unchanged.
  int n = 0;
  for (int i = 0; i < rawCount; ++i) {
    const symbol_kind_type kind =
        (expected[i] == symbol_kind::S_ARRAY_SUFFIX)
            ? symbol_kind::S_IDENTIFIER
            : expected[i];
    bool seen = false;
    for (int j = 0; j < n; ++j) {
      if (expected[j] == kind) {
        seen = true;
        break;
      }
    }
    if (!seen)
      expected[n++] = kind;
  }

  auto expects = [&](symbol_kind_type kind) -> bool {
    for (int i = 0; i < n; ++i)
      if (expected[i] == kind)
        return true;
    return false;
  };

  auto isExprStart = [](symbol_kind_type kind) -> bool {
    switch (kind) {
    case symbol_kind::S_INTEGERLIT:
    case symbol_kind::S_FLOATLIT:
    case symbol_kind::S_STRINGLIT:
    case symbol_kind::S_BOOLLIT:
    case symbol_kind::S_NOT:
    case symbol_kind::S_IDENTIFIER:
    case symbol_kind::S_NEW:
    case symbol_kind::S_THIS:
    case symbol_kind::S_SUPERKW:
    case symbol_kind::S_SUBTRACTION:
    case symbol_kind::S_ADDITION:
    case symbol_kind::S_LEFTPAREN:
    case symbol_kind::S_LEFTBRACE:
      return true;
    default:
      return false;
    }
  };

  auto isTypeKind = [](symbol_kind_type kind) -> bool {
    switch (kind) {
    case symbol_kind::S_STRINGKW:
    case symbol_kind::S_FLOATKW:
    case symbol_kind::S_INTEGERKW:
    case symbol_kind::S_BOOLKW:
    case symbol_kind::S_ARRAYKW:
    case symbol_kind::S_STACKKW:
    case symbol_kind::S_IDENTIFIER:
      return true;
    default:
      return false;
    }
  };

  auto isTypeToken = [](TokenType t) -> bool {
    switch (t) {
    case TokenType::STRINGKW:
    case TokenType::FLOATKW:
    case TokenType::INTEGERKW:
    case TokenType::BOOLKW:
    case TokenType::ARRAYKW:
    case TokenType::STACKKW:
      return true;
    default:
      return false;
    }
  };

  auto report = [&](std::string_view msg) {
    buParser.reportError(line, column, msg);
  };

  int exprCount = 0;
  int typeCount = 0;
  for (int i = 0; i < n; ++i) {
    if (isExprStart(expected[i]))
      ++exprCount;
    if (isTypeKind(expected[i]))
      ++typeCount;
  }
  const bool expectsExpression = (exprCount >= 6) && !isExprStart(lookahead);
  const bool expectsTypeName = (!expectsExpression && typeCount >= 5 && n <= 8);

  // --- Expression expected ---
  if (expectsExpression) {
    // If '}' is also expected, this is likely a missing block terminator.
    if (expects(symbol_kind::S_RIGHTBRACE) &&
        (lookahead == symbol_kind::S_YYEOF || lookahead == symbol_kind::S_FUNCTION ||
         lookahead == symbol_kind::S_CLASS)) {
      report("Expected '}' after block.");
      return;
    }
    report("Expected expression.");
    return;
  }

  // --- Type name expected (e.g. "new ;" or "function ()" in some contexts) ---
  if (expectsTypeName && !isTypeToken(prevType)) {
    if (prevType == TokenType::FUNCTION) {
      report("Expected function name.");
      return;
    }
    report("Expected type name.");
    return;
  }

  auto semicolonMessage = [&]() -> std::string_view {
    if (prevType == TokenType::RIGHTPAREN) {
      // Distinguish do-while ')'<;> from other ')' cases.
      size_t j = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
      int paren = 0;
      bool isDoWhile = false;
      while (j > 0) {
        size_t k = j - 1;
        TokenType tt = buParser.tokenAt(k).type;
        if (tt == TokenType::RIGHTPAREN) { paren++; j = k; continue; }
        if (tt == TokenType::LEFTPAREN) {
          if (paren == 0) {
            if (k > 0 && buParser.tokenAt(k - 1).type == TokenType::WHILE) {
              if (k >= 2 && buParser.tokenAt(k - 2).type == TokenType::RIGHTBRACE)
                isDoWhile = true;
            }
            break;
          }
          paren--; j = k; continue;
        }
        j = k;
      }
      if (isDoWhile) return "Expected ';' after 'do-while' statement.";
    }
    const size_t scanPrevIdx = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
    size_t j = scanPrevIdx;
    int paren = 0, bracket = 0, brace = 0;
    bool sawReturn = false;
    bool sawTypeAtStart = false;
    while (j > 0) {
      size_t k = j - 1;
      TokenType tt = buParser.tokenAt(k).type;
      if (tt == TokenType::RIGHTPAREN) { paren++; j = k; continue; }
      if (tt == TokenType::LEFTPAREN) { if (paren == 0) break; paren--; j = k; continue; }
      if (tt == TokenType::RIGHTBRACKET) { bracket++; j = k; continue; }
      if (tt == TokenType::LEFTBRACKET) { if (bracket == 0) break; bracket--; j = k; continue; }
      if (tt == TokenType::RIGHTBRACE) { brace++; j = k; continue; }
      if (tt == TokenType::LEFTBRACE) { if (brace == 0) { j = k; break; } brace--; j = k; continue; }
      if (paren == 0 && bracket == 0 && brace == 0) {
        if (tt == TokenType::RETURN) { sawReturn = true; break; }
        if (isTypeToken(tt)) {
          TokenType before = (k == 0) ? TokenType::ENDOFFILE : buParser.tokenAt(k - 1).type;
          if (k == 0 || before == TokenType::SEMICOLON || before == TokenType::LEFTBRACE ||
              before == TokenType::RIGHTBRACE || before == TokenType::COMMA ||
              before == TokenType::LEFTPAREN) { sawTypeAtStart = true; break; }
        }
        if (tt == TokenType::SEMICOLON || tt == TokenType::LEFTBRACE || tt == TokenType::RIGHTBRACE) break;
      }
      j = k;
    }
    if (sawReturn) return "Expected ';' after return statement.";
    if (sawTypeAtStart) return "Expected ';' after variable declaration.";
    return "Expected ';' after expression.";
  };

  // Prefer semicolon diagnostic when ';' is expected and lookahead doesn't continue an expression.
  if (expects(symbol_kind::S_SEMICOLON)) {
    const bool lookaheadContinuesExpr =
        (lookahead == symbol_kind::S_ADDITION || lookahead == symbol_kind::S_SUBTRACTION ||
         lookahead == symbol_kind::S_MULTIPLICATION || lookahead == symbol_kind::S_DIVISION ||
         lookahead == symbol_kind::S_EQUALITY || lookahead == symbol_kind::S_NOTEQUAL ||
         lookahead == symbol_kind::S_GREATERTHAN || lookahead == symbol_kind::S_GREATEREQUAL ||
         lookahead == symbol_kind::S_LESSTHAN || lookahead == symbol_kind::S_LESSEQUAL ||
         lookahead == symbol_kind::S_AND || lookahead == symbol_kind::S_OR ||
         lookahead == symbol_kind::S_ASSIGNMENT || lookahead == symbol_kind::S_DOT ||
         lookahead == symbol_kind::S_LEFTBRACKET || lookahead == symbol_kind::S_LEFTPAREN ||
         lookahead == symbol_kind::S_COMMA);
    if (!lookaheadContinuesExpr) {
      // Special case: missing ';' after for-loop condition: for (...; cond <HERE> )
      if (lookahead == symbol_kind::S_RIGHTPAREN) {
        size_t j = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
        int paren = 0;
        TokenType owner = TokenType::ENDOFFILE;
        while (j > 0) {
          size_t k = j - 1;
          TokenType tt = buParser.tokenAt(k).type;
          if (tt == TokenType::RIGHTPAREN) { paren++; j = k; continue; }
          if (tt == TokenType::LEFTPAREN) {
            if (paren == 0) { owner = (k > 0) ? buParser.tokenAt(k - 1).type : TokenType::ENDOFFILE; break; }
            paren--; j = k; continue;
          }
          j = k;
        }
        if (owner == TokenType::FOR) {
          report("Expected ';' after loop condition.");
          return;
        }
      }
      report(semicolonMessage());
      return;
    }
  }

  // --- Single expected token ---
  if (n == 1) {
    const auto e = expected[0];
    switch (e) {
    case symbol_kind::S_SEMICOLON:
      report(semicolonMessage());
      return;
    case symbol_kind::S_LEFTPAREN:
      if (prevType == TokenType::IF)
        report("Expected '(' after 'if'.");
      else if (prevType == TokenType::WHILE)
        report("Expected '(' after 'while'.");
      else if (prevType == TokenType::FOR)
        report("Expected '(' after 'for'.");
      else if (prevType == TokenType::IDENTIFIER || prevType == TokenType::FUNCTION)
        report("Expected '(' after function name.");
      else
        report("Expected '(' after 'if'.");
      return;
    case symbol_kind::S_LEFTBRACE:
      if (prevType == TokenType::RIGHTPAREN)
        report("Expected '{' before function body.");
      else
        report("Expected '{' before class body.");
      return;
    case symbol_kind::S_RIGHTBRACE:
      report("Expected '}' after block.");
      return;
    case symbol_kind::S_RIGHTBRACKET:
      report("Expected ']' after index expression.");
      return;
    case symbol_kind::S_RIGHTPAREN: {
      size_t j = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
      int paren = 0;
      TokenType owner = TokenType::ENDOFFILE;
      while (j > 0) {
        size_t k = j - 1;
        TokenType tt = buParser.tokenAt(k).type;
        if (tt == TokenType::RIGHTPAREN) { paren++; j = k; continue; }
        if (tt == TokenType::LEFTPAREN) {
          if (paren == 0) { owner = (k > 0) ? buParser.tokenAt(k - 1).type : TokenType::ENDOFFILE; break; }
          paren--; j = k; continue;
        }
        j = k;
      }
      if (owner == TokenType::IF) { report("Expected ')' after 'if' condition."); return; }
      if (owner == TokenType::WHILE) {
        bool isDoWhile = false;
        size_t j2 = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
        int paren2 = 0; size_t whileIdx = 0; bool foundWhile = false;
        while (j2 > 0) {
          size_t k = j2 - 1; TokenType tt = buParser.tokenAt(k).type;
          if (tt == TokenType::RIGHTPAREN) { paren2++; j2 = k; continue; }
          if (tt == TokenType::LEFTPAREN) { if (paren2 == 0) { whileIdx = (k > 0 ? k - 1 : 0); foundWhile = true; break; } paren2--; j2 = k; continue; }
          j2 = k;
        }
        if (foundWhile && whileIdx > 0 && buParser.tokenAt(whileIdx).type == TokenType::RIGHTBRACE)
          isDoWhile = true;
        if (isDoWhile) { report("Expected ')' after 'do-while' condition."); return; }
        report("Expected ')' after 'while' condition."); return;
      }
      if (owner == TokenType::FOR) { report("Expected ')' after 'for' clauses."); return; }
      if (owner == TokenType::IDENTIFIER || isTypeToken(owner)) { report("Expected ')' after arguments."); return; }
      report("Expected ')' after expression.");
      return;
    }
    case symbol_kind::S_IDENTIFIER:
      if (prevType == TokenType::CLASS) report("Expected class name.");
      else if (prevType == TokenType::EXTENDS) report("Expected base class name after 'extends'.");
      else if (prevType == TokenType::FUNCTION) report("Expected function name.");
      else if (prevType == TokenType::DOT) report("Expected property or method name after '.'.");
      else if (isTypeToken(prevType)) {
        bool inParamList = false;
        size_t j = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
        while (j > 0) {
          size_t k = j - 1; TokenType tt = buParser.tokenAt(k).type;
          if (tt == TokenType::LEFTPAREN) { inParamList = true; break; }
          if (tt == TokenType::SEMICOLON || tt == TokenType::LEFTBRACE || tt == TokenType::RIGHTBRACE) break;
          j = k;
        }
        if (inParamList) report("Expected parameter name.");
        else report("Expected variable name.");
      } else {
        report("Expected variable name.");
      }
      return;
    case symbol_kind::S_WHILE:
      report("Expected 'while' after 'do' loop body.");
      return;
    default:
      break;
    }
  }

  // --- Two expected tokens: '(' or '[' after new ---
  if (n == 2 && expects(symbol_kind::S_LEFTPAREN) && expects(symbol_kind::S_LEFTBRACKET)) {
    // TDParser consumes a postfix '[]' as part of the type name before checking
    // for '(' or '['; align the reported location with the following token.
    size_t errorLine = line;
    size_t errorColumn = column;
    if (lookahead == symbol_kind::S_ARRAY_SUFFIX &&
        lookaheadIdx + 1 < buParser.tokenCount()) {
      const auto &nextToken = buParser.tokenAt(lookaheadIdx + 1);
      errorLine = static_cast<size_t>(nextToken.line);
      errorColumn = static_cast<size_t>(nextToken.column);
    }
    buParser.reportError(errorLine, errorColumn,
                         "Expected '(' or '[' after type name in 'new' expression.");
    return;
  }

  // --- Right paren/bracket among others ---
  if (expects(symbol_kind::S_RIGHTPAREN) && expects(symbol_kind::S_COMMA)) {
    report("Expected ')' after arguments.");
    return;
  }
  if (expects(symbol_kind::S_RIGHTBRACKET) && expects(symbol_kind::S_COMMA)) {
    report("Expected ']' after array size in 'new' expression.");
    return;
  }
  if (expects(symbol_kind::S_RIGHTPAREN) && !expects(symbol_kind::S_SEMICOLON)) {
    size_t j = (lookaheadIdx > 0) ? (lookaheadIdx - 1) : 0;
    int paren = 0; TokenType owner = TokenType::ENDOFFILE;
    while (j > 0) {
      size_t k = j - 1; TokenType tt = buParser.tokenAt(k).type;
      if (tt == TokenType::RIGHTPAREN) { paren++; j = k; continue; }
      if (tt == TokenType::LEFTPAREN) { if (paren == 0) { owner = (k > 0) ? buParser.tokenAt(k - 1).type : TokenType::ENDOFFILE; break; } paren--; j = k; continue; }
      j = k;
    }
    if (owner == TokenType::IF) { report("Expected ')' after 'if' condition."); return; }
    if (owner == TokenType::WHILE) { report("Expected ')' after 'while' condition."); return; }
    if (owner == TokenType::FOR) { report("Expected ')' after 'for' clauses."); return; }
    report("Expected ')' after expression.");
    return;
  }
  if (expects(symbol_kind::S_RIGHTBRACKET) && !expects(symbol_kind::S_SEMICOLON)) {
    report("Expected ']' after index expression.");
    return;
  }
  if (expects(symbol_kind::S_RIGHTBRACE) && (expects(symbol_kind::S_COMMA) || expectsExpression)) {
    report("Expected '}' after initializer list.");
    return;
  }

  // --- Semicolon expected among others (for-loop header cases) ---
  if (expects(symbol_kind::S_SEMICOLON)) {
    if (lookahead == symbol_kind::S_RIGHTPAREN) {
      report("Expected ';' after loop condition.");
      return;
    }
    if (lookahead == symbol_kind::S_IDENTIFIER || isExprStart(lookahead)) {
      report("Expected ';' after variable declaration.");
      return;
    }
    report(semicolonMessage());
    return;
  }

  // --- Fallback: Bison-style message (kept for uncommon cases) ---
  {
    std::string msg = "syntax error";
    if (n > 0) {
      msg += ", expected ";
      for (int i = 0; i < n && i < 5; ++i) {
        if (i > 0) msg += " or ";
        msg += symbol_name(expected[i]);
      }
    }
    report(msg);
  }
}
} // namespace zara::bison
%language "c++"
%require "3.2"

%define api.namespace {zara::bison}
%define api.parser.class {parser}
%define api.value.type variant
%define api.token.constructor
%define parse.error detailed
%locations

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
%token <std::string> IDENTIFIER "identifier"

// Keywords.
%token STRINGKW "string"
%token FLOATKW "float"
%token INTEGERKW "int"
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

// Operators and delimiters.
%token ASSIGNMENT "="
%token EQUALITY "=="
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
%type <zara::ast::ExprPtr> equality
%type <zara::ast::ExprPtr> relational
%type <zara::ast::ExprPtr> additive
%type <zara::ast::ExprPtr> multiplicative
%type <zara::ast::ExprPtr> unary
%type <zara::ast::ExprPtr> postfix
%type <zara::ast::ExprPtr> primary
%type <zara::ast::ExprPtr> statement_expression
%type <zara::ast::ExprPtr> statement_assignment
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

%type <std::string> type_name
%type <std::optional<std::string>> class_extends
%type <BUParserFunctionTail> function_tail
%type <BUParserClassBody> class_body

%start program

%%

program:
    %empty
  | program program_item {
      buParser.appendTopLevelStatement(std::move($2));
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
  ;

block_item:
  statement {
      $$ = std::move($1);
    }
  ;

statement:
     variable_declaration {
        $$ = makeStatement<VarDeclStmt>(
            $1.line, $1.column, std::move($1));
      }
  |  if_statement { $$ = std::move($1); }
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
  ;

block_items:
    %empty { $$ = std::vector<zara::ast::StmtPtr>{}; }
  | block_items block_item {
      $$ = std::move($1);
      $$.push_back(std::move($2));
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
    statement_equality { $$ = std::move($1); }
  | statement_equality ASSIGNMENT assignment {
      if (!BUParser::isAssignableTarget($1.get())) {
        throw parser::syntax_error(@2, "Invalid assignment target.");
      }
      $$ = makeExpression<AssignExpr>(buLine(@2), buColumn(@2),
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
  ;

statement_relational:
    statement_additive { $$ = std::move($1); }
  | statement_relational GREATERTHAN additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::GREATERTHAN,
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
  | IDENTIFIER {
      $$ = makeExpression<IdentifierExpr>(buLine(@1), buColumn(@1),
                                          std::move($1));
    }
  | THIS {
      $$ = makeExpression<ThisExpr>(buLine(@1), buColumn(@1));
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
    type_name IDENTIFIER variable_initializer {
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
      };
    }
  | FUNCTION type_name IDENTIFIER function_tail {
      $$ = FunctionDeclStmt{
          .line = buLine(@1),
          .column = buColumn(@1),
          .name = std::move($3),
          .returnType = std::move($2),
          .parameters = std::move($4.parameters),
          .body = std::move($4.body),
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
    type_name IDENTIFIER {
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
  ;

type_name:
    STRINGKW { $$ = "string"; }
  | FLOATKW { $$ = "float"; }
  | INTEGERKW { $$ = "int"; }
  | ARRAYKW { $$ = "array"; }
  | STACKKW { $$ = "stack"; }
  | IDENTIFIER { $$ = std::move($1); }
  ;

expression:
    assignment { $$ = std::move($1); }
  ;

assignment:
    equality { $$ = std::move($1); }
  | equality ASSIGNMENT assignment {
      if (!BUParser::isAssignableTarget($1.get())) {
        throw parser::syntax_error(@2, "Invalid assignment target.");
      }
      $$ = makeExpression<AssignExpr>(buLine(@2), buColumn(@2),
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
  ;

relational:
    additive { $$ = std::move($1); }
  | relational GREATERTHAN additive {
      $$ = makeExpression<BinaryExpr>(buLine(@2), buColumn(@2),
                                      OperatorType::GREATERTHAN,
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
  | IDENTIFIER {
      $$ = makeExpression<IdentifierExpr>(buLine(@1), buColumn(@1),
                                          std::move($1));
    }
  | THIS {
      $$ = makeExpression<ThisExpr>(buLine(@1), buColumn(@1));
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
  case TokenType::IDENTIFIER:
    return parser::make_IDENTIFIER(buParser.resolveTokenLexeme(token),
                                   tokenLocation);

  case TokenType::STRINGKW:
    return parser::make_STRINGKW(tokenLocation);
  case TokenType::FLOATKW:
    return parser::make_FLOATKW(tokenLocation);
  case TokenType::INTEGERKW:
    return parser::make_INTEGERKW(tokenLocation);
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

  case TokenType::ASSIGNMENT:
    return parser::make_ASSIGNMENT(tokenLocation);
  case TokenType::EQUALITY:
    return parser::make_EQUALITY(tokenLocation);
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

} // namespace zara::bison

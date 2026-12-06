%{
#include <format>
#include "Lexer.hpp"

#define YY_USER_ACTION                                                         \
  tokenLine_ = line_;                                                          \
  tokenColumn_ = column_;                                                      \
  for (int i = 0; i < yyleng; ++i) {                                           \
    if (yytext[i] == '\n') {                                                   \
      ++line_;                                                                 \
      column_ = 1;                                                             \
    } else {                                                                   \
      ++column_;                                                               \
    }                                                                          \
  }
%}

%option c++ noyywrap nodefault yyclass="Lexer"
%x STRING_STATE
%x MULTILINE_COMMENT_STATE

DIGIT       [0-9]
IDENTIFIER  [a-zA-Z_][a-zA-Z0-9_]*
INTEGER     {DIGIT}+
FLOAT       {DIGIT}+\.{DIGIT}+
BAD_FLOAT   {DIGIT}+(\.{DIGIT}*){2,}

%%

[ \t\r\n]+      { /* Whitespace handled in YY_USER_ACTION */ }
"//".*          { /* Single-line comment */ }

"string"        { addToken(TokenType::STRINGKW); return 1; }
"float"         { addToken(TokenType::FLOATKW); return 1; }
"int"           { addToken(TokenType::INTEGERKW); return 1; }
"array"         { addToken(TokenType::ARRAYKW); return 1; }
"stack"         { addToken(TokenType::STACKKW); return 1; }
"if"            { addToken(TokenType::IF); return 1; }
"else"          { addToken(TokenType::ELSE); return 1; }
"do"            { addToken(TokenType::DO); return 1; }
"while"         { addToken(TokenType::WHILE); return 1; }
"for"           { addToken(TokenType::FOR); return 1; }
"function"      { addToken(TokenType::FUNCTION); return 1; }
"return"        { addToken(TokenType::RETURN); return 1; }
"class"         { addToken(TokenType::CLASS); return 1; }
"new"           { addToken(TokenType::NEW); return 1; }
"extends"       { addToken(TokenType::EXTENDS); return 1; }
"this"          { addToken(TokenType::THIS); return 1; }

"=="            { addToken(TokenType::EQUALITY); return 1; }
"="             { addToken(TokenType::ASSIGNMENT); return 1; }
"*"             { addToken(TokenType::MULTIPLICATION); return 1; }
"/"             { addToken(TokenType::DIVISION); return 1; }
"-"             { addToken(TokenType::SUBTRACTION); return 1; }
"+"             { addToken(TokenType::ADDITION); return 1; }
">"             { addToken(TokenType::GREATERTHAN); return 1; }
";"             { addToken(TokenType::SEMICOLON); return 1; }
","             { addToken(TokenType::COMMA); return 1; }
"."             { addToken(TokenType::DOT); return 1; }
"("             { addToken(TokenType::LEFTPAREN); return 1; }
")"             { addToken(TokenType::RIGHTPAREN); return 1; }
"{"             { addToken(TokenType::LEFTBRACE); return 1; }
"}"             { addToken(TokenType::RIGHTBRACE); return 1; }
"["             { addToken(TokenType::LEFTBRACKET); return 1; }
"]"             { addToken(TokenType::RIGHTBRACKET); return 1; }

{BAD_FLOAT}     {
  logError(std::format(
      "At line {}, column {}: Extraneous '.' used in definition of the floating point number: {}",
      tokenLine_, tokenColumn_, YYText()));
  return 1;
}

{FLOAT}         { addToken(TokenType::FLOATLIT); return 1; }
{INTEGER}       { addToken(TokenType::INTEGERLIT); return 1; }
{IDENTIFIER}    { addToken(TokenType::IDENTIFIER); return 1; }

\"              {
  stringBuffer_.clear();
  stringStartLine_ = tokenLine_;
  stringStartColumn_ = tokenColumn_;
  BEGIN(STRING_STATE);
}

<STRING_STATE>\"        {
  BEGIN(INITIAL);
  addToken(TokenType::STRINGLIT);
  return 1;
}
<STRING_STATE>\\\\      { stringBuffer_ += '\\'; }
<STRING_STATE>\\\"      { stringBuffer_ += '"'; }
<STRING_STATE>\\n       { stringBuffer_ += '\n'; }
<STRING_STATE>\\t       { stringBuffer_ += '\t'; }
<STRING_STATE>\\r       { stringBuffer_ += '\r'; }
<STRING_STATE>\\.       {
  logError(std::format("At line {}, column {}: Unsupported escape sequence: {}",
                       tokenLine_, tokenColumn_, YYText()));
}
<STRING_STATE>\\\n      {
  logError(std::format("At line {}, column {}: Unclosed string literal",
                       stringStartLine_, stringStartColumn_));
  BEGIN(INITIAL);
}
<STRING_STATE>\\        {
  logError(std::format("At line {}, column {}: Unclosed string literal",
                       stringStartLine_, stringStartColumn_));
  BEGIN(INITIAL);
}
<STRING_STATE>\n        {
  logError(std::format("At line {}, column {}: Unclosed string literal",
                       stringStartLine_, stringStartColumn_));
  BEGIN(INITIAL);
}
<STRING_STATE><<EOF>>   {
  logError(std::format("At line {}, column {}: Unclosed string literal",
                       stringStartLine_, stringStartColumn_));
  BEGIN(INITIAL);
  addToken(TokenType::ENDOFFILE);
  return 0;
}
<STRING_STATE>[^\\"\n]+ { stringBuffer_ += YYText(); }

"/*" {
  commentDepth++;
  commentStartLine_ = tokenLine_;
  commentStartColumn_ = tokenColumn_;
  BEGIN(MULTILINE_COMMENT_STATE);
}

<MULTILINE_COMMENT_STATE>\/\* {
  commentDepth++;
}

<MULTILINE_COMMENT_STATE>\*\/ {
  commentDepth--;
  if(commentDepth == 0){
    BEGIN(INITIAL);
  }
}

<MULTILINE_COMMENT_STATE>\n { /* Line and column updated in YY_USER_ACTION */ }
<MULTILINE_COMMENT_STATE>.  { /* Consume multiline comment character */ }

<MULTILINE_COMMENT_STATE><<EOF>> {
  logError(std::format(
        "At line {}, column {}: Unterminated multiline comment encountered",
        commentStartLine_, commentStartColumn_));
  BEGIN(INITIAL);
  addToken(TokenType::ENDOFFILE);
  return 0;
}

<<EOF>>         {
  addToken(TokenType::ENDOFFILE);
  return 0;
}

.               {
  logError(std::format("At line {}, column {}: Unsupported character: {}",
                       tokenLine_, tokenColumn_, YYText()));
  return 1;
}

%%

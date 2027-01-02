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

%option c++ noyywrap yyclass="Lexer"
%x STRING_STATE
%x COMMENT_STATE

DIGIT       [0-9]
IDENTIFIER  [a-zA-Z_][a-zA-Z0-9_]*
INTEGER     {DIGIT}+
FLOAT       {DIGIT}+\.{DIGIT}+
BAD_FLOAT   {DIGIT}+(\.{DIGIT}*){2,}

%%

[ \t\r\n]+      { /* Whitespace handled in YY_USER_ACTION */ }
"//".*          { /* Single-line comment */ }

"/*"            {
  commentStartLine_ = tokenLine_;
  commentStartColumn_ = tokenColumn_;
  BEGIN(COMMENT_STATE);
}

<COMMENT_STATE>"*/"      { BEGIN(INITIAL); }
<COMMENT_STATE>\n        { /* Line and column updated in YY_USER_ACTION */ }
<COMMENT_STATE>[^\*\n]+  { /* Consume multiline comment body */ }
<COMMENT_STATE>"*"       { /* Consume '*' not closing comment */ }

<COMMENT_STATE><<EOF>>   {
  reportErrorAt(commentStartLine_, commentStartColumn_,
                "Unclosed multiline comment");
  BEGIN(INITIAL);
  addToken(TokenType::ENDOFFILE);
  return 0;
}

  /* =========================================
     KEYWORDS AND DATA TYPES
     ========================================= */

"string"        { addToken(TokenType::STRINGKW); return 1; }
"float"         { addToken(TokenType::FLOATKW); return 1; }
"int"           { addToken(TokenType::INTEGERKW); return 1; }
"bool"          { addToken(TokenType::BOOLKW); return 1; }

"true"          { addToken(TokenType::BOOLLIT); return 1; }
"false"         { addToken(TokenType::BOOLLIT); return 1; }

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
"super"         { addToken(TokenType::SUPERKW); return 1; }
"extern"        { addToken(TokenType::EXTERN); return 1; }

  /* =========================================
     MULTI-CHARACTER AND SINGLE-CHARACTER OPERATORS
     ========================================= */

"=="            { addToken(TokenType::EQUALITY); return 1; }
"!="            { addToken(TokenType::NOTEQUAL); return 1; }
">="            { addToken(TokenType::GREATEREQUAL); return 1; }
"<="            { addToken(TokenType::LESSEQUAL); return 1; }
"&&"            { addToken(TokenType::AND); return 1; }
"||"            { addToken(TokenType::OR); return 1; }

"="             { addToken(TokenType::ASSIGNMENT); return 1; }
"!"             { addToken(TokenType::NOT); return 1; }

"*"             { addToken(TokenType::MULTIPLICATION); return 1; }
"/"             { addToken(TokenType::DIVISION); return 1; }
"-"             { addToken(TokenType::SUBTRACTION); return 1; }
"+"             { addToken(TokenType::ADDITION); return 1; }

">"             { addToken(TokenType::GREATERTHAN); return 1; }
"<"             { addToken(TokenType::LESSTHAN); return 1; }

  /* =========================================
     PUNCTUATION AND DELIMITERS
     ========================================= */

";"             { addToken(TokenType::SEMICOLON); return 1; }
","             { addToken(TokenType::COMMA); return 1; }
"."             { addToken(TokenType::DOT); return 1; }

"("             { addToken(TokenType::LEFTPAREN); return 1; }
")"             { addToken(TokenType::RIGHTPAREN); return 1; }

"{"             { addToken(TokenType::LEFTBRACE); return 1; }
"}"             { addToken(TokenType::RIGHTBRACE); return 1; }

"[]"            { addToken(TokenType::ARRAY_SUFFIX); return 1; }
"["             { addToken(TokenType::LEFTBRACKET); return 1; }
"]"             { addToken(TokenType::RIGHTBRACKET); return 1; }

  /* =========================================
     NUMERIC LITERALS
     ========================================= */

{BAD_FLOAT}     {
  reportErrorAt(
      tokenLine_, tokenColumn_,
      std::format("Extraneous '.' used in definition of the floating point number: {}",
                  YYText()));
  return 1;
}

{FLOAT}         { addToken(TokenType::FLOATLIT); return 1; }
{INTEGER}       { addToken(TokenType::INTEGERLIT); return 1; }

  /* =========================================
     IDENTIFIERS
     ========================================= */

{IDENTIFIER}    { addToken(TokenType::IDENTIFIER); return 1; }

  /* =========================================
     STRING LITERALS
     ========================================= */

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

<STRING_STATE>\\\\     { stringBuffer_ += '\\'; }
<STRING_STATE>\\\"     { stringBuffer_ += '"'; }
<STRING_STATE>\\n      { stringBuffer_ += '\n'; }
<STRING_STATE>\\t      { stringBuffer_ += '\t'; }
<STRING_STATE>\\r      { stringBuffer_ += '\r'; }

<STRING_STATE>\\.      {
  reportErrorAt(tokenLine_, tokenColumn_,
                std::format("Unsupported escape sequence: {}", YYText()));
}

<STRING_STATE>\\\n|\\|\n {
  reportErrorAt(stringStartLine_, stringStartColumn_,
                "Unclosed string literal");
  BEGIN(INITIAL);
}

<STRING_STATE><<EOF>>  {
  reportErrorAt(stringStartLine_, stringStartColumn_,
                "Unclosed string literal");
  BEGIN(INITIAL);
  addToken(TokenType::ENDOFFILE);
  return 0;
}

<STRING_STATE>[^\\"\n]+ {
  stringBuffer_ += YYText();
}

  /* =========================================
     END OF FILE
     ========================================= */

<<EOF>>         {
  addToken(TokenType::ENDOFFILE);
  return 0;
}

  /* =========================================
     UNSUPPORTED CHARACTERS
     ========================================= */

.               {
  reportErrorAt(tokenLine_, tokenColumn_,
                std::format("Unsupported character: {}", YYText()));
  return 1;
}

%%

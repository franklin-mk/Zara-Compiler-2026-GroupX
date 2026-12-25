#include "Lexer.hpp"

#include "Diagnostics.hpp"
#include "LexemeToSymbolTable.hpp"

Lexer::Lexer(std::string_view sourceCode)
    : yyFlexLexer(), ownedInput_(std::make_unique<std::istringstream>(
                         std::string(sourceCode))) {
  switch_streams(ownedInput_.get(), nullptr);
}

void Lexer::reportErrorAt(size_t line, size_t column,
                          std::string_view message) {
  hasError_ = true;
  zara::diagnostics::printError(line, column, message);
}

void Lexer::addToken(TokenType type) {
  const bool isStringLiteral = (type == TokenType::STRINGLIT);
  size_t tokLine = tokenLine_;
  size_t tokColumn = tokenColumn_;
  if (isStringLiteral) {
    tokLine = stringStartLine_;
    tokColumn = stringStartColumn_;
  } else if (type == TokenType::ENDOFFILE) {
    tokLine = line_;
    tokColumn = column_;
  }

  Token tok{
      .type = type,
      .index = std::nullopt,
      .line = tokLine,
      .column = tokColumn,
  };

  if (LST::storesLexemeInSymbolTable(type) || type == TokenType::BOOLLIT) {
    const std::string lexeme =
        isStringLiteral ? stringBuffer_ : std::string(YYText());
    tok.index = result_.symTable.add(lexeme);
  }

  result_.tokens.push_back(tok);
}

std::optional<LexerResult> Lexer::lex() {
  while (yylex() != 0) {
  }

  if (hasError_) {
    return std::nullopt;
  }
  return result_;
}

#ifndef LEXER_HPP
#define LEXER_HPP

#include <string_view>

#include "SymbolTable.hpp"
#include "Token.hpp"

struct LexerResult {
  std::vector<Token> tokens;
  SymbolTable symTable;
};

class Lexer {
private:
  std::string_view sourceCode_;

  size_t current_{};
  size_t start_{};
  bool hasError_ = false;

  LexerResult result_{};

private:
  [[nodiscard]] bool isAtEnd();
  void advance();

  [[nodiscard]] char current();
  [[nodiscard]] std::optional<char> next();

  void logError(const std::string &errorMessage);

  void addToken(TokenType type);
  void addToken(TokenType type, std::string str);
  [[nodiscard]] std::string substring();

public:
  Lexer(const std::string_view &sourceCode);
  [[nodiscard]] std::optional<LexerResult> lex();
};

#endif // LEXER_HPP

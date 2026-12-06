#ifndef LEXER_HPP
#define LEXER_HPP

#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if !defined(yyFlexLexerOnce)
#include <FlexLexer.h>
#endif

#include "SymbolTable.hpp"
#include "Token.hpp"

struct LexerResult {
  std::vector<Token> tokens;
  SymbolTable symTable;
};

class Lexer : public yyFlexLexer {
private:
  bool hasError_ = false;
  LexerResult result_{};
  std::unique_ptr<std::istringstream> ownedInput_;

  size_t line_{1};
  size_t column_{1};
  size_t tokenLine_{1};
  size_t tokenColumn_{1};

  std::string stringBuffer_{};
  size_t stringStartLine_{1};
  size_t stringStartColumn_{1};
  size_t commentDepth = 0;
  size_t commentStartLine_{1};
  size_t commentStartColumn_{1};

private:
  void logError(const std::string &errorMessage);
  void addToken(TokenType type);
  int yylex() override;

public:
  explicit Lexer(std::string_view sourceCode);
  [[nodiscard]] std::optional<LexerResult> lex();
};

#endif // LEXER_HPP

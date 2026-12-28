#ifndef BUPARSER_HPP
#define BUPARSER_HPP

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "Parser/AST.hpp"
#include "SymbolTable.hpp"
#include "TDParser.hpp"
#include "Token.hpp"

// Bottom-up (GNU Bison) parser producing the same AST as TDParser.
class BUParser {
public:
  BUParser(const std::vector<Token> &tokens, const SymbolTable &symbolTable);

  [[nodiscard]] ProgramPtr parse();
  [[nodiscard]] bool hasErrors() const noexcept;
  [[nodiscard]] const std::vector<ParseError> &errors() const noexcept;

  // Interface used by the generated Bison parser and its lexer adapter.
  [[nodiscard]] const Token &advanceToken();
  [[nodiscard]] std::string resolveTokenLexeme(const Token &token) const;
  void reportError(size_t line, size_t column, std::string_view message);
  void appendTopLevelStatement(zara::ast::StmtPtr statement);

  // Token context helpers (used by report_syntax_error).
  [[nodiscard]] const Token &currentToken() const;
  [[nodiscard]] const Token &previousToken() const;
  [[nodiscard]] const Token &tokenAt(size_t index) const;
  [[nodiscard]] size_t currentTokenIndex() const noexcept { return currentTokenIndex_; }
  [[nodiscard]] size_t tokenCount() const noexcept { return tokens_.size(); }

  [[nodiscard]] static bool
  isAssignableTarget(const zara::ast::Expr *expression);
  [[nodiscard]] static bool
  isCallableExpression(const zara::ast::Expr *expression);
  [[nodiscard]] static bool
  isIndexableExpression(const zara::ast::Expr *expression);
  [[nodiscard]] static bool
  supportsMemberAccess(const zara::ast::Expr *expression);

private:
  const std::vector<Token> tokens_;
  SymbolTable symbolTable_;
  size_t currentTokenIndex_{0};
  std::vector<ParseError> errors_{};
  std::vector<zara::ast::StmtPtr> topLevelStatements_{};
};

#endif // BUPARSER_HPP

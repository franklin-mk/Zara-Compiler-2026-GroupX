#ifndef TDPARSER_HPP
#define TDPARSER_HPP

#include <cstddef>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Parser/AST.hpp"
#include "SymbolTable.hpp"
#include "Token.hpp"

struct ParseError {
  size_t line{1};
  size_t column{1};
  std::string message;
};

class TDParser {
private:
  using ExprParserFn = zara::ast::ExprPtr (TDParser::*)();

  const std::vector<Token> tokens_;
  SymbolTable symbolTable_;
  size_t currentTokenIndex_{0};
  std::vector<ParseError> errors_{};

  [[nodiscard]] const Token &peekToken(size_t lookaheadOffset = 0) const;
  [[nodiscard]] const Token &previousToken() const;
  [[nodiscard]] bool isAtEnd() const;
  [[nodiscard]] bool checkToken(TokenType expectedType) const;
  [[nodiscard]] bool matchToken(TokenType expectedType);
  [[nodiscard]] bool
  matchAnyToken(std::initializer_list<TokenType> candidateTypes);
  const Token &advanceToken();

  [[nodiscard]] std::optional<Token>
  consumeToken(TokenType expectedType, std::string_view errorMessage);
  void reportError(const Token &token, std::string_view errorMessage);
  void synchronizeToTopLevel();
  void synchronizeWithinBlock();
  void synchronizeWithinClass();

  [[nodiscard]] bool isTypeKeyword(TokenType tokenType) const;
  [[nodiscard]] std::string_view typeKeywordToString(TokenType tokenType) const;
  [[nodiscard]] std::string resolveTokenLexeme(const Token &token) const;
  [[nodiscard]] bool startsVariableDeclaration() const;
  [[nodiscard]] bool isAssignableTarget(const zara::ast::Expr *expression) const;
  [[nodiscard]] bool
  isAssignableTarget(const zara::ast::Expr *expression) const;
  [[nodiscard]] bool
  isCallableExpression(const zara::ast::Expr *expression) const;
  [[nodiscard]] bool
  isIndexableExpression(const zara::ast::Expr *expression) const;
  [[nodiscard]] bool
  supportsMemberAccess(const zara::ast::Expr *expression) const;

  [[nodiscard]] std::optional<std::string> parseTypeName();
  [[nodiscard]] zara::ast::StmtPtr parseDeclaration();
  [[nodiscard]] zara::ast::StmtPtr parseClassDeclaration();
  [[nodiscard]] std::optional<zara::ast::FunctionDeclStmt>
  parseFunctionDeclaration();
  [[nodiscard]] std::optional<zara::ast::VarDeclStmt>
  parseVariableDeclaration();
  [[nodiscard]] zara::ast::StmtPtr parseBlockItem();
  [[nodiscard]] zara::ast::StmtPtr parseStatement();
  [[nodiscard]] zara::ast::StmtPtr parseIfStatement();
  [[nodiscard]] zara::ast::StmtPtr parseForStatement();
  [[nodiscard]] zara::ast::StmtPtr parseWhileStatement();
  [[nodiscard]] zara::ast::StmtPtr parseDoWhileStatement();
  [[nodiscard]] zara::ast::StmtPtr parseReturnStatement();
  [[nodiscard]] std::optional<zara::ast::BlockStmt> parseBlockStatement();
  [[nodiscard]] zara::ast::StmtPtr parseExpressionStatement();
  [[nodiscard]] zara::ast::ExprPtr parseLeftAssociativeBinary(
      ExprParserFn parseOperand, std::initializer_list<TokenType> operatorTokens);
  [[nodiscard]] bool parseCommaSeparatedExpressions(
      TokenType closingToken, std::string_view missingClosingMessage,
      std::vector<zara::ast::ExprPtr> &elements);
  [[nodiscard]] zara::ast::ExprPtr
  parseLeftAssociativeBinary(ExprParserFn parseOperand,
                             std::initializer_list<TokenType> operatorTokens);
  [[nodiscard]] bool
  parseCommaSeparatedExpressions(TokenType closingToken,
                                 std::string_view missingClosingMessage,
                                 std::vector<zara::ast::ExprPtr> &elements);
  [[nodiscard]] zara::ast::ExprPtr parseExpression();
  [[nodiscard]] zara::ast::ExprPtr parseAssignment();
  [[nodiscard]] zara::ast::ExprPtr parseEquality();
  [[nodiscard]] zara::ast::ExprPtr parseRelational();
  [[nodiscard]] zara::ast::ExprPtr parseAdditive();
  [[nodiscard]] zara::ast::ExprPtr parseMultiplicative();
  [[nodiscard]] zara::ast::ExprPtr parseUnary();
  [[nodiscard]] zara::ast::ExprPtr parsePostfix();
  [[nodiscard]] zara::ast::ExprPtr parsePrimary();
  [[nodiscard]] zara::ast::ExprPtr parseInitializerList();
  [[nodiscard]] zara::ast::ExprPtr parseNewExpression();
  [[nodiscard]] bool
  parseArgumentList(std::vector<zara::ast::ExprPtr> &arguments);

public:
  TDParser(const std::vector<Token> &tokens, const SymbolTable &symbolTable);

  [[nodiscard]] ProgramPtr parse();
  [[nodiscard]] bool hasErrors() const noexcept;
  [[nodiscard]] const std::vector<ParseError> &errors() const noexcept;
};

#endif // TDPARSER_HPP

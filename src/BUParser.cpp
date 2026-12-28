#include "BUParser.hpp"

#include <memory>
#include <utility>

#include "BUParser.tab.hh"
#include "Diagnostics.hpp"

namespace {

using namespace zara::ast;

constexpr Token kEndOfFileSentinel{
    .type = TokenType::ENDOFFILE,
    .index = std::nullopt,
    .line = 1,
    .column = 1,
};

[[nodiscard]] bool isPostfixChainBase(const Expr *expression) {
  if (expression == nullptr) {
    return false;
  }
  return std::holds_alternative<IdentifierExpr>(expression->node) ||
         std::holds_alternative<MemberAccessExpr>(expression->node) ||
         std::holds_alternative<IndexExpr>(expression->node) ||
         std::holds_alternative<CallExpr>(expression->node) ||
         std::holds_alternative<SuperExpr>(expression->node);
}

[[nodiscard]] std::string_view typeKeywordToString(TokenType tokenType) {
  switch (tokenType) {
  case TokenType::STRINGKW:
    return "string";
  case TokenType::FLOATKW:
    return "float";
  case TokenType::INTEGERKW:
    return "int";
  case TokenType::ARRAYKW:
    return "array";
  case TokenType::STACKKW:
    return "stack";
  default:
    return {};
  }
}

} // namespace

BUParser::BUParser(const std::vector<Token> &tokens,
                   const SymbolTable &symbolTable)
    : tokens_(tokens), symbolTable_(symbolTable) {}

ProgramPtr BUParser::parse() {
  currentTokenIndex_ = 0;
  errors_.clear();
  topLevelStatements_.clear();

  zara::bison::parser parser(*this);
  const int parseResult = parser.parse();
  if (parseResult != 0 || !errors_.empty()) {
    return nullptr;
  }

  const size_t programLine =
      topLevelStatements_.empty() ? 1 : topLevelStatements_.front()->line;
  const size_t programColumn =
      topLevelStatements_.empty() ? 1 : topLevelStatements_.front()->column;
  return std::make_unique<Program>(Program{
      .line = programLine,
      .column = programColumn,
      .statements = std::move(topLevelStatements_),
  });
}

bool BUParser::hasErrors() const noexcept { return !errors_.empty(); }

const std::vector<ParseError> &BUParser::errors() const noexcept {
  return errors_;
}

const Token &BUParser::advanceToken() {
  if (currentTokenIndex_ >= tokens_.size()) {
    return kEndOfFileSentinel;
  }
  const Token &token = tokens_[currentTokenIndex_];
  if (token.type != TokenType::ENDOFFILE) {
    ++currentTokenIndex_;
  }
  return token;
}

const Token &BUParser::currentToken() const {
  if (currentTokenIndex_ >= tokens_.size()) {
    return kEndOfFileSentinel;
  }
  return tokens_[currentTokenIndex_];
}

const Token &BUParser::previousToken() const {
  if (tokens_.empty() || currentTokenIndex_ == 0) {
    return kEndOfFileSentinel;
  }
  // currentTokenIndex_ points at the next token to deliver; previous delivered
  // is currentTokenIndex_-1.
  const size_t idx = currentTokenIndex_ - 1;
  return idx < tokens_.size() ? tokens_[idx] : tokens_.back();
}

const Token &BUParser::tokenAt(size_t index) const {
  if (index < tokens_.size())
    return tokens_[index];
  return kEndOfFileSentinel;
}

std::string BUParser::resolveTokenLexeme(const Token &token) const {
  if (token.index.has_value()) {
    return symbolTable_[*token.index];
  }
  return std::string(typeKeywordToString(token.type));
}

void BUParser::reportError(size_t line, size_t column,
                           std::string_view message) {
  errors_.push_back(ParseError{
      .line = line,
      .column = column,
      .message = std::string(message),
  });
  zara::diagnostics::printError(line, column, message);
}

void BUParser::appendTopLevelStatement(StmtPtr statement) {
  topLevelStatements_.push_back(std::move(statement));
}

bool BUParser::isAssignableTarget(const Expr *expression) {
  if (expression == nullptr) {
    return false;
  }
  return std::holds_alternative<IdentifierExpr>(expression->node) ||
         std::holds_alternative<MemberAccessExpr>(expression->node) ||
         std::holds_alternative<IndexExpr>(expression->node);
}

bool BUParser::isCallableExpression(const Expr *expression) {
  return isPostfixChainBase(expression);
}

bool BUParser::isIndexableExpression(const Expr *expression) {
  return isPostfixChainBase(expression);
}

bool BUParser::supportsMemberAccess(const Expr *expression) {
  if (expression == nullptr) {
    return false;
  }
  return isPostfixChainBase(expression) ||
         std::holds_alternative<ThisExpr>(expression->node) ||
         std::holds_alternative<NewExpr>(expression->node);
}

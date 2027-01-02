#include <cstdio>

#include "TDParser.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

#include "Diagnostics.hpp"
#include "Parser/AST.hpp"
#include "TokenType.hpp"

namespace {
using namespace zara::ast;

constexpr Token kEndOfFileSentinel{
    .type = TokenType::ENDOFFILE,
    .index = std::nullopt,
    .line = 1,
    .column = 1,
};

constexpr std::array<std::pair<TokenType, std::string_view>, 6>
    kTypeKeywordNames{{
        {TokenType::STRINGKW, "string"},
        {TokenType::FLOATKW, "float"},
        {TokenType::INTEGERKW, "int"},
        {TokenType::BOOLKW, "bool"},
        {TokenType::ARRAYKW, "array"},
        {TokenType::STACKKW, "stack"},
    }};

constexpr std::array kStatementStartKeywords{
    TokenType::FOR, TokenType::IF, TokenType::WHILE, TokenType::DO,
    TokenType::RETURN,
};

[[nodiscard]] OperatorType tokenToOperatorType(TokenType tokenType) {
  switch (tokenType) {
  case TokenType::ADDITION:
    return OperatorType::ADD;
  case TokenType::SUBTRACTION:
    return OperatorType::SUBTRACT;
  case TokenType::MULTIPLICATION:
    return OperatorType::MULTIPLY;
  case TokenType::DIVISION:
    return OperatorType::DIVIDE;
  case TokenType::GREATERTHAN:
    return OperatorType::GREATERTHAN;
  case TokenType::GREATEREQUAL:
    return OperatorType::GREATEREQUAL;
  case TokenType::LESSTHAN:
    return OperatorType::LESSTHAN;
  case TokenType::LESSEQUAL:
    return OperatorType::LESSEQUAL;
  case TokenType::EQUALITY:
    return OperatorType::EQUAL;
  case TokenType::NOTEQUAL:
    return OperatorType::NOTEQUAL;
  case TokenType::AND:
    return OperatorType::AND;
  case TokenType::OR:
    return OperatorType::OR;
  case TokenType::NOT:
    return OperatorType::NOT;
  default:
    throw std::invalid_argument("TokenType is not an AST operator");
  }
}

[[nodiscard]] LiteralKind tokenToLiteralKind(TokenType tokenType) {
  switch (tokenType) {
  case TokenType::INTEGERLIT:
    return LiteralKind::INT;
  case TokenType::FLOATLIT:
    return LiteralKind::FLOAT;
  case TokenType::STRINGLIT:
    return LiteralKind::STRING;
  case TokenType::BOOLLIT:
    return LiteralKind::BOOL;
  default:
    throw std::invalid_argument("TokenType is not an AST literal kind");
  }
}

template <typename StmtNodeType>
[[nodiscard]] StmtPtr
wrapOptionalStatement(std::optional<StmtNodeType> statementNode) {
  if (!statementNode) {
    return nullptr;
  }
  const size_t line = statementNode->line;
  const size_t column = statementNode->column;
  return makeStatement<StmtNodeType>(line, column, std::move(*statementNode));
}

[[nodiscard]] bool isPostfixChainBase(const Expr *expression) {
  if (expression == nullptr) {
    return false;
  }
  return std::holds_alternative<IdentifierExpr>(expression->node) ||
         std::holds_alternative<MemberAccessExpr>(expression->node) ||
         std::holds_alternative<IndexExpr>(expression->node) ||
         std::holds_alternative<CallExpr>(expression->node);
}

} // namespace

TDParser::TDParser(const std::vector<Token> &tokens,
                   const SymbolTable &symbolTable)
    : tokens_(tokens), symbolTable_(symbolTable) {}

bool TDParser::hasErrors() const noexcept { return !errors_.empty(); }

const std::vector<ParseError> &TDParser::errors() const noexcept {
  return errors_;
}

const Token &TDParser::peekToken(size_t lookaheadOffset) const {
  if (tokens_.empty()) {
    return kEndOfFileSentinel;
  }
  const size_t targetIndex = currentTokenIndex_ + lookaheadOffset;
  if (targetIndex >= tokens_.size()) {
    return tokens_.back().type == TokenType::ENDOFFILE ? tokens_.back()
                                                       : kEndOfFileSentinel;
  }
  return tokens_[targetIndex];
}

const Token &TDParser::previousToken() const {
  if (tokens_.empty() || currentTokenIndex_ == 0) {
    return kEndOfFileSentinel;
  }
  const size_t previousIndex = currentTokenIndex_ - 1;
  return previousIndex < tokens_.size() ? tokens_[previousIndex]
                                        : tokens_.back();
}

bool TDParser::isAtEnd() const {
  return peekToken().type == TokenType::ENDOFFILE;
}

bool TDParser::checkToken(TokenType expectedType) const {
  if (expectedType == TokenType::ENDOFFILE) {
    return isAtEnd();
  }
  return !isAtEnd() && peekToken().type == expectedType;
}

const Token &TDParser::advanceToken() {
  if (!isAtEnd()) {
    ++currentTokenIndex_;
  }
  return previousToken();
}

bool TDParser::matchToken(TokenType expectedType) {
  if (checkToken(expectedType)) {
    advanceToken();
    return true;
  }
  return false;
}

bool TDParser::matchAnyToken(std::initializer_list<TokenType> candidateTypes) {
  for (TokenType candidateType : candidateTypes) {
    if (checkToken(candidateType)) {
      advanceToken();
      return true;
    }
  }
  return false;
}

std::optional<Token> TDParser::consumeToken(TokenType expectedType,
                                            std::string_view errorMessage) {
  if (checkToken(expectedType)) {
    return advanceToken();
  }
  reportError(peekToken(), errorMessage);
  return std::nullopt;
}

void TDParser::reportError(const Token &token, std::string_view errorMessage) {
  const std::string formattedMessage(errorMessage);
  errors_.push_back(ParseError{
      .line = token.line,
      .column = token.column,
      .message = formattedMessage,
  });
  zara::diagnostics::printError(token.line, token.column, formattedMessage);
}

void TDParser::synchronizeToTopLevel() {
  while (!isAtEnd()) {
    if (currentTokenIndex_ > 0 &&
        previousToken().type == TokenType::SEMICOLON) {
      return;
    }
    const TokenType nextType = peekToken().type;
    if (isTypeKeyword(nextType) ||
        std::ranges::find(kStatementStartKeywords, nextType) !=
            kStatementStartKeywords.end() ||
        nextType == TokenType::CLASS || nextType == TokenType::FUNCTION) {
      return;
    }
    if (nextType == TokenType::RIGHTBRACE) {
      advanceToken();
      return;
    }
    advanceToken();
  }
}

void TDParser::synchronizeWithinBlock() {
  while (!checkToken(TokenType::RIGHTBRACE) && !isAtEnd()) {
    if (currentTokenIndex_ > 0 &&
        previousToken().type == TokenType::SEMICOLON) {
      return;
    }
    const TokenType nextType = peekToken().type;
    if (isTypeKeyword(nextType) ||
        std::ranges::find(kStatementStartKeywords, nextType) !=
            kStatementStartKeywords.end() ||
        nextType == TokenType::LEFTBRACE) {
      return;
    }
    advanceToken();
  }
}

void TDParser::synchronizeWithinClass() {
  while (!checkToken(TokenType::RIGHTBRACE) && !isAtEnd()) {
    if (currentTokenIndex_ > 0 &&
        previousToken().type == TokenType::SEMICOLON) {
      return;
    }
    const TokenType nextType = peekToken().type;
    if (isTypeKeyword(nextType) || nextType == TokenType::FUNCTION) {
      return;
    }
    advanceToken();
  }
}

bool TDParser::isTypeKeyword(TokenType tokenType) const {
  return !typeKeywordToString(tokenType).empty();
}

std::string_view TDParser::typeKeywordToString(TokenType tokenType) const {
  const auto iter =
      std::ranges::find_if(kTypeKeywordNames, [tokenType](const auto &entry) {
        return entry.first == tokenType;
      });
  return iter != kTypeKeywordNames.end() ? iter->second : std::string_view{};
}

std::string TDParser::resolveTokenLexeme(const Token &token) const {
  if (token.index.has_value()) {
    return symbolTable_[*token.index];
  }
  return std::string(typeKeywordToString(token.type));
}

bool TDParser::startsVariableDeclaration() const {
  if (isTypeKeyword(peekToken().type)) {
    return true;
  }
  return peekToken().type == TokenType::IDENTIFIER &&
         peekToken(1).type == TokenType::IDENTIFIER;
}

bool TDParser::isAssignableTarget(const Expr *expression) const {
  if (expression == nullptr) {
    return false;
  }
  return std::holds_alternative<IdentifierExpr>(expression->node) ||
         std::holds_alternative<MemberAccessExpr>(expression->node) ||
         std::holds_alternative<IndexExpr>(expression->node);
}

bool TDParser::isCallableExpression(const Expr *expression) const {
  return isPostfixChainBase(expression) ||
         (expression != nullptr &&
          std::holds_alternative<SuperExpr>(expression->node));
}

bool TDParser::isIndexableExpression(const Expr *expression) const {
  return isPostfixChainBase(expression);
}

bool TDParser::supportsMemberAccess(const Expr *expression) const {
  if (expression == nullptr) {
    return false;
  }
  return isPostfixChainBase(expression) ||
         std::holds_alternative<ThisExpr>(expression->node) ||
         std::holds_alternative<NewExpr>(expression->node);
}

std::optional<std::string> TDParser::parseTypeName() {
  std::string base;
  if (isTypeKeyword(peekToken().type)) {
    base = std::string(typeKeywordToString(advanceToken().type));
  } else if (checkToken(TokenType::IDENTIFIER)) {
    base = resolveTokenLexeme(advanceToken());
  } else {
    reportError(peekToken(), "Expected type name.");
    return std::nullopt;
  }
  if (matchToken(TokenType::ARRAY_SUFFIX)) {
    base += "[]";
  }
  return base;
}

ProgramPtr TDParser::parse() {
  currentTokenIndex_ = 0;
  errors_.clear();

  std::vector<StmtPtr> topLevelStatements;
  while (!isAtEnd()) {
    const size_t recoveryStartIndex = currentTokenIndex_;
    StmtPtr declaration = parseDeclaration();
    if (declaration) {
      topLevelStatements.push_back(std::move(declaration));
    } else {
      synchronizeToTopLevel();
      if (currentTokenIndex_ == recoveryStartIndex && !isAtEnd()) {
        advanceToken();
      }
    }
  }

  if (!errors_.empty()) {
    for (auto &e : errors_) fprintf(stderr, "TDERR: %zu:%zu %s\n", e.line, e.column, e.message.c_str());
    return nullptr;
  }

  const size_t programLine =
      topLevelStatements.empty() ? 1 : topLevelStatements.front()->line;
  const size_t programColumn =
      topLevelStatements.empty() ? 1 : topLevelStatements.front()->column;
  return std::make_unique<Program>(Program{
      .line = programLine,
      .column = programColumn,
      .statements = std::move(topLevelStatements),
  });
}

StmtPtr TDParser::parseDeclaration() {
  if (matchToken(TokenType::CLASS)) {
    return parseClassDeclaration();
  }
  if (matchToken(TokenType::EXTERN)) {
    const Token &externTok = previousToken();
    if (!matchToken(TokenType::FUNCTION)) {
      reportError(externTok, "Expected 'function' after 'extern'.");
      return nullptr;
    }
    auto fn = parseFunctionDeclaration(/*isExtern=*/true);
    if (!fn) return nullptr;
    return makeStatement<FunctionDeclStmt>(fn->line, fn->column, std::move(*fn));
  }
  if (matchToken(TokenType::FUNCTION)) {
    return wrapOptionalStatement(parseFunctionDeclaration());
  }
  return parseBlockItem();
}

StmtPtr TDParser::parseClassDeclaration() {
  const Token &classKeywordToken = previousToken();
  auto classNameToken =
      consumeToken(TokenType::IDENTIFIER, "Expected class name.");
  if (!classNameToken) {
    return nullptr;
  }

  std::optional<std::string> baseClassName;
  if (matchToken(TokenType::EXTENDS)) {
    auto baseClassToken = consumeToken(
        TokenType::IDENTIFIER, "Expected base class name after 'extends'.");
    if (!baseClassToken) {
      return nullptr;
    }
    baseClassName = resolveTokenLexeme(*baseClassToken);
  }

  if (!consumeToken(TokenType::LEFTBRACE, "Expected '{' before class body.")) {
    return nullptr;
  }

  std::vector<VarDeclStmt> fields;
  std::vector<FunctionDeclStmt> methods;

  while (!checkToken(TokenType::RIGHTBRACE) && !isAtEnd()) {
    const size_t recoveryStartIndex = currentTokenIndex_;
    if (matchToken(TokenType::FUNCTION)) {
      if (auto methodDeclaration = parseFunctionDeclaration()) {
        methods.push_back(std::move(*methodDeclaration));
      } else {
        synchronizeWithinClass();
      }
    } else if (startsVariableDeclaration()) {
      if (auto fieldDeclaration = parseVariableDeclaration()) {
        fields.push_back(std::move(*fieldDeclaration));
      } else {
        synchronizeWithinClass();
      }
    } else {
      reportError(peekToken(),
                  "Expected field or method declaration in class body.");
      synchronizeWithinClass();
    }
    if (currentTokenIndex_ == recoveryStartIndex &&
        !checkToken(TokenType::RIGHTBRACE) && !isAtEnd()) {
      advanceToken();
    }
  }

  if (!consumeToken(TokenType::RIGHTBRACE, "Expected '}' after class body.")) {
    return nullptr;
  }

  return makeStatement<ClassDeclStmt>(
      classKeywordToken.line, classKeywordToken.column,
      resolveTokenLexeme(*classNameToken), std::move(baseClassName),
      std::move(fields), std::move(methods));
}

std::optional<FunctionDeclStmt> TDParser::parseFunctionDeclaration(bool isExtern) {
  const Token &functionKeywordToken = previousToken();

  std::optional<std::string> returnTypeName;
  if (startsVariableDeclaration()) {
    returnTypeName = parseTypeName();
  }

  auto functionNameToken =
      consumeToken(TokenType::IDENTIFIER, "Expected function name.");
  if (!functionNameToken) {
    return std::nullopt;
  }

  if (!consumeToken(TokenType::LEFTPAREN,
                    "Expected '(' after function name.")) {
    return std::nullopt;
  }

  std::vector<Parameter> parameters;
  if (!checkToken(TokenType::RIGHTPAREN)) {
    do {
      const Token &parameterStartToken = peekToken();
      auto parameterTypeName = parseTypeName();
      if (!parameterTypeName) {
        return std::nullopt;
      }
      auto parameterNameToken =
          consumeToken(TokenType::IDENTIFIER, "Expected parameter name.");
      if (!parameterNameToken) {
        return std::nullopt;
      }
      parameters.push_back(Parameter{
          .typeName = std::move(*parameterTypeName),
          .name = resolveTokenLexeme(*parameterNameToken),
          .line = parameterStartToken.line,
          .column = parameterStartToken.column,
      });
    } while (matchToken(TokenType::COMMA));
  }

  if (!consumeToken(TokenType::RIGHTPAREN,
                    "Expected ')' after parameter list.")) {
    return std::nullopt;
  }

  if (isExtern) {
    if (!consumeToken(TokenType::SEMICOLON,
                      "Expected ';' after extern function declaration.")) {
      return std::nullopt;
    }
    BlockStmt emptyBody;
    emptyBody.line = functionKeywordToken.line;
    emptyBody.column = functionKeywordToken.column;
    return FunctionDeclStmt{
        .line = functionKeywordToken.line,
        .column = functionKeywordToken.column,
        .name = resolveTokenLexeme(*functionNameToken),
        .returnType = std::move(returnTypeName),
        .parameters = std::move(parameters),
        .body = std::move(emptyBody),
        .isExtern = true,
    };
  }

  if (!consumeToken(TokenType::LEFTBRACE,
                    "Expected '{' before function body.")) {
    return std::nullopt;
  }

  auto functionBody = parseBlockStatement();
  if (!functionBody) {
    return std::nullopt;
  }

  return FunctionDeclStmt{
      .line = functionKeywordToken.line,
      .column = functionKeywordToken.column,
      .name = resolveTokenLexeme(*functionNameToken),
      .returnType = std::move(returnTypeName),
      .parameters = std::move(parameters),
      .body = std::move(*functionBody),
      .isExtern = false,
  };
}

std::optional<VarDeclStmt> TDParser::parseVariableDeclaration() {
  const Token &declarationStartToken = peekToken();
  auto variableTypeName = parseTypeName();
  if (!variableTypeName) {
    return std::nullopt;
  }

  auto variableNameToken =
      consumeToken(TokenType::IDENTIFIER, "Expected variable name.");
  if (!variableNameToken) {
    return std::nullopt;
  }

  ExprPtr initializerExpression = nullptr;
  if (matchToken(TokenType::ASSIGNMENT)) {
    initializerExpression = parseExpression();
    if (!initializerExpression) {
      return std::nullopt;
    }
  }

  if (!consumeToken(TokenType::SEMICOLON,
                    "Expected ';' after variable declaration.")) {
    return std::nullopt;
  }

  return VarDeclStmt{
      .line = declarationStartToken.line,
      .column = declarationStartToken.column,
      .typeName = std::move(*variableTypeName),
      .name = resolveTokenLexeme(*variableNameToken),
      .initializer = std::move(initializerExpression),
  };
}

StmtPtr TDParser::parseBlockItem() {
  if (startsVariableDeclaration()) {
    return wrapOptionalStatement(parseVariableDeclaration());
  }
  return parseStatement();
}

StmtPtr TDParser::parseStatement() {
  if (matchToken(TokenType::IF)) {
    return parseIfStatement();
  }
  if (matchToken(TokenType::FOR)) {
    return parseForStatement();
  }
  if (matchToken(TokenType::WHILE)) {
    return parseWhileStatement();
  }
  if (matchToken(TokenType::DO)) {
    return parseDoWhileStatement();
  }
  if (matchToken(TokenType::RETURN)) {
    return parseReturnStatement();
  }
  if (matchToken(TokenType::LEFTBRACE)) {
    return wrapOptionalStatement(parseBlockStatement());
  }
  return parseExpressionStatement();
}

StmtPtr TDParser::parseIfStatement() {
  const Token &ifKeywordToken = previousToken();
  if (!consumeToken(TokenType::LEFTPAREN, "Expected '(' after 'if'.")) {
    return nullptr;
  }
  ExprPtr conditionExpression = parseExpression();
  if (!conditionExpression) {
    return nullptr;
  }
  if (!consumeToken(TokenType::RIGHTPAREN,
                    "Expected ')' after 'if' condition.")) {
    return nullptr;
  }

  StmtPtr thenBranch = parseBlockItem();
  if (!thenBranch) {
    return nullptr;
  }

  StmtPtr elseBranch = nullptr;
  if (matchToken(TokenType::ELSE)) {
    elseBranch = parseBlockItem();
    if (!elseBranch) {
      return nullptr;
    }
  }

  return makeStatement<IfStmt>(ifKeywordToken.line, ifKeywordToken.column,
                               std::move(conditionExpression),
                               std::move(thenBranch), std::move(elseBranch));
}

StmtPtr TDParser::parseForStatement() {
  const Token &forKeywordToken = previousToken();
  if (!consumeToken(TokenType::LEFTPAREN, "Expected '(' after 'for'.")) {
    return nullptr;
  }

  StmtPtr initializerStatement = nullptr;
  if (!matchToken(TokenType::SEMICOLON)) {
    initializerStatement =
        startsVariableDeclaration()
            ? wrapOptionalStatement(parseVariableDeclaration())
            : parseExpressionStatement();
    if (!initializerStatement) {
      return nullptr;
    }
  }

  ExprPtr conditionExpression = nullptr;
  if (!checkToken(TokenType::SEMICOLON)) {
    conditionExpression = parseExpression();
    if (!conditionExpression) {
      return nullptr;
    }
  }
  if (!consumeToken(TokenType::SEMICOLON,
                    "Expected ';' after loop condition.")) {
    return nullptr;
  }

  ExprPtr updateExpression = nullptr;
  if (!checkToken(TokenType::RIGHTPAREN)) {
    updateExpression = parseExpression();
    if (!updateExpression) {
      return nullptr;
    }
  }
  if (!consumeToken(TokenType::RIGHTPAREN,
                    "Expected ')' after 'for' clauses.")) {
    return nullptr;
  }

  StmtPtr loopBody = parseStatement();
  if (!loopBody) {
    return nullptr;
  }

  return makeStatement<ForStmt>(
      forKeywordToken.line, forKeywordToken.column,
      std::move(initializerStatement), std::move(conditionExpression),
      std::move(updateExpression), std::move(loopBody));
}

StmtPtr TDParser::parseWhileStatement() {
  const Token &whileKeywordToken = previousToken();
  if (!consumeToken(TokenType::LEFTPAREN, "Expected '(' after 'while'.")) {
    return nullptr;
  }
  ExprPtr conditionExpression = parseExpression();
  if (!conditionExpression) {
    return nullptr;
  }
  if (!consumeToken(TokenType::RIGHTPAREN,
                    "Expected ')' after 'while' condition.")) {
    return nullptr;
  }

  StmtPtr loopBody = parseStatement();
  if (!loopBody) {
    return nullptr;
  }

  return makeStatement<WhileStmt>(
      whileKeywordToken.line, whileKeywordToken.column,
      std::move(conditionExpression), std::move(loopBody));
}

StmtPtr TDParser::parseDoWhileStatement() {
  const Token &doKeywordToken = previousToken();
  StmtPtr loopBody = parseStatement();
  if (!loopBody) {
    return nullptr;
  }

  if (!consumeToken(TokenType::WHILE,
                    "Expected 'while' after 'do' loop body.")) {
    return nullptr;
  }
  if (!consumeToken(TokenType::LEFTPAREN, "Expected '(' after 'while'.")) {
    return nullptr;
  }
  ExprPtr conditionExpression = parseExpression();
  if (!conditionExpression) {
    return nullptr;
  }
  if (!consumeToken(TokenType::RIGHTPAREN,
                    "Expected ')' after 'do-while' condition.")) {
    return nullptr;
  }
  if (!consumeToken(TokenType::SEMICOLON,
                    "Expected ';' after 'do-while' statement.")) {
    return nullptr;
  }

  return makeStatement<DoWhileStmt>(doKeywordToken.line, doKeywordToken.column,
                                    std::move(loopBody),
                                    std::move(conditionExpression));
}

StmtPtr TDParser::parseReturnStatement() {
  const Token &returnKeywordToken = previousToken();
  ExprPtr returnValue = nullptr;
  if (!checkToken(TokenType::SEMICOLON)) {
    returnValue = parseExpression();
    if (!returnValue) {
      return nullptr;
    }
  }
  if (!consumeToken(TokenType::SEMICOLON,
                    "Expected ';' after return statement.")) {
    return nullptr;
  }
  return makeStatement<ReturnStmt>(returnKeywordToken.line,
                                   returnKeywordToken.column,
                                   std::move(returnValue));
}

std::optional<BlockStmt> TDParser::parseBlockStatement() {
  const Token &leftBraceToken = previousToken();
  std::vector<StmtPtr> blockStatements;

  while (!checkToken(TokenType::RIGHTBRACE) && !isAtEnd()) {
    const size_t recoveryStartIndex = currentTokenIndex_;
    StmtPtr blockItem = parseBlockItem();
    if (blockItem) {
      blockStatements.push_back(std::move(blockItem));
    } else {
      synchronizeWithinBlock();
      if (currentTokenIndex_ == recoveryStartIndex &&
          !checkToken(TokenType::RIGHTBRACE) && !isAtEnd()) {
        advanceToken();
      }
    }
  }

  if (!consumeToken(TokenType::RIGHTBRACE, "Expected '}' after block.")) {
    return std::nullopt;
  }

  return BlockStmt{
      .line = leftBraceToken.line,
      .column = leftBraceToken.column,
      .statements = std::move(blockStatements),
  };
}

StmtPtr TDParser::parseExpressionStatement() {
  const Token &expressionStartToken = peekToken();
  ExprPtr expression = parseExpression();
  if (!expression) {
    return nullptr;
  }
  if (!consumeToken(TokenType::SEMICOLON, "Expected ';' after expression.")) {
    return nullptr;
  }
  return makeStatement<ExprStmt>(expressionStartToken.line,
                                 expressionStartToken.column,
                                 std::move(expression));
}

ExprPtr TDParser::parseLeftAssociativeBinary(
    ExprParserFn parseOperand,
    std::initializer_list<TokenType> operatorTokens) {
  ExprPtr leftOperand = (this->*parseOperand)();
  if (!leftOperand) {
    return nullptr;
  }

  while (matchAnyToken(operatorTokens)) {
    const Token &operatorToken = previousToken();
    ExprPtr rightOperand = (this->*parseOperand)();
    if (!rightOperand) {
      return nullptr;
    }
    leftOperand = makeExpression<BinaryExpr>(
        operatorToken.line, operatorToken.column,
        tokenToOperatorType(operatorToken.type), std::move(leftOperand),
        std::move(rightOperand));
  }

  return leftOperand;
}

bool TDParser::parseCommaSeparatedExpressions(
    TokenType closingToken, std::string_view missingClosingMessage,
    std::vector<ExprPtr> &elements) {
  if (!checkToken(closingToken)) {
    do {
      ExprPtr elementExpression = parseExpression();
      if (!elementExpression) {
        return false;
      }
      elements.push_back(std::move(elementExpression));
    } while (matchToken(TokenType::COMMA));
  }
  return consumeToken(closingToken, missingClosingMessage).has_value();
}

ExprPtr TDParser::parseExpression() {
  return parseAssignment();
}

ExprPtr TDParser::parseAssignment() {
  ExprPtr targetExpression = parseLogicalOr();
  if (!targetExpression) {
    return nullptr;
  }

  if (matchToken(TokenType::ASSIGNMENT)) {
    const Token &assignmentToken = previousToken();
    ExprPtr assignedValue = parseAssignment();
    if (!assignedValue) {
      return nullptr;
    }
    if (!isAssignableTarget(targetExpression.get())) {
      reportError(assignmentToken, "Invalid assignment target.");
      return nullptr;
    }
    return makeExpression<AssignExpr>(
        assignmentToken.line, assignmentToken.column,
        std::move(targetExpression), std::move(assignedValue));
  }

  return targetExpression;
}

// Logical OR has lower precedence than logical AND.
ExprPtr TDParser::parseLogicalOr() {
  return parseLeftAssociativeBinary(
      &TDParser::parseLogicalAnd, {TokenType::OR});
}

// Logical AND has higher precedence than logical OR.
ExprPtr TDParser::parseLogicalAnd() {
  return parseLeftAssociativeBinary(
      &TDParser::parseEquality, {TokenType::AND});
}

ExprPtr TDParser::parseEquality() {
  return parseLeftAssociativeBinary(
      &TDParser::parseRelational,
      {TokenType::EQUALITY, TokenType::NOTEQUAL});
}

ExprPtr TDParser::parseRelational() {
  return parseLeftAssociativeBinary(
      &TDParser::parseAdditive,
      {TokenType::GREATERTHAN, TokenType::GREATEREQUAL,
       TokenType::LESSTHAN, TokenType::LESSEQUAL});
}

ExprPtr TDParser::parseAdditive() {
  return parseLeftAssociativeBinary(
      &TDParser::parseMultiplicative,
      {TokenType::ADDITION, TokenType::SUBTRACTION});
}

ExprPtr TDParser::parseMultiplicative() {
  return parseLeftAssociativeBinary(
      &TDParser::parseUnary,
      {TokenType::MULTIPLICATION, TokenType::DIVISION});
}

ExprPtr TDParser::parseUnary() {
  if (matchAnyToken(
          {TokenType::ADDITION, TokenType::SUBTRACTION, TokenType::NOT})) {
    const Token &operatorToken = previousToken();
    ExprPtr operand = parseUnary();
    if (!operand) {
      return nullptr;
    }
    return makeExpression<UnaryExpr>(operatorToken.line, operatorToken.column,
                                     tokenToOperatorType(operatorToken.type),
                                     std::move(operand));
  }
  return parsePostfix();
}

ExprPtr TDParser::parsePostfix() {
  ExprPtr baseExpression = parsePrimary();
  if (!baseExpression) {
    return nullptr;
  }

  for (;;) {
    if (matchToken(TokenType::LEFTPAREN)) {
      const Token &leftParenToken = previousToken();
      if (!isCallableExpression(baseExpression.get())) {
        reportError(leftParenToken, "Expression is not callable.");
        return nullptr;
      }
      std::vector<ExprPtr> arguments;
      if (!parseArgumentList(arguments)) {
        return nullptr;
      }
      baseExpression = makeExpression<CallExpr>(
          leftParenToken.line, leftParenToken.column, std::move(baseExpression),
          std::move(arguments));
    } else if (matchToken(TokenType::DOT)) {
      const Token &dotToken = previousToken();
      if (!supportsMemberAccess(baseExpression.get())) {
        reportError(dotToken, "Invalid target for member access '.'.");
        return nullptr;
      }
      auto memberNameToken = consumeToken(
          TokenType::IDENTIFIER, "Expected property or method name after '.'.");
      if (!memberNameToken) {
        return nullptr;
      }
      baseExpression = makeExpression<MemberAccessExpr>(
          dotToken.line, dotToken.column, std::move(baseExpression),
          resolveTokenLexeme(*memberNameToken));
    } else if (matchToken(TokenType::LEFTBRACKET)) {
      const Token &leftBracketToken = previousToken();
      if (!isIndexableExpression(baseExpression.get())) {
        reportError(leftBracketToken, "Expression cannot be indexed.");
        return nullptr;
      }
      ExprPtr indexExpression = parseExpression();
      if (!indexExpression) {
        return nullptr;
      }
      if (!consumeToken(TokenType::RIGHTBRACKET,
                        "Expected ']' after index expression.")) {
        return nullptr;
      }
      baseExpression = makeExpression<IndexExpr>(
          leftBracketToken.line, leftBracketToken.column,
          std::move(baseExpression), std::move(indexExpression));
    } else {
      break;
    }
  }

  return baseExpression;
}

ExprPtr TDParser::parsePrimary() {
  if (matchAnyToken({TokenType::INTEGERLIT, TokenType::FLOATLIT,
                     TokenType::STRINGLIT, TokenType::BOOLLIT})) {
    const Token &literalToken = previousToken();
    return makeExpression<LiteralExpr>(literalToken.line, literalToken.column,
                                       tokenToLiteralKind(literalToken.type),
                                       resolveTokenLexeme(literalToken));
  }

  if (matchToken(TokenType::IDENTIFIER)) {
    const Token &identifierToken = previousToken();
    return makeExpression<IdentifierExpr>(identifierToken.line,
                                          identifierToken.column,
                                          resolveTokenLexeme(identifierToken));
  }

  if (matchToken(TokenType::THIS)) {
    const Token &thisToken = previousToken();
    return makeExpression<ThisExpr>(thisToken.line, thisToken.column);
  }

  if (matchToken(TokenType::SUPERKW)) {
    const Token &superToken = previousToken();
    return makeExpression<SuperExpr>(superToken.line, superToken.column);
  }

  if (matchToken(TokenType::LEFTPAREN)) {
    ExprPtr innerExpression = parseExpression();
    if (!innerExpression) {
      return nullptr;
    }
    if (!consumeToken(TokenType::RIGHTPAREN,
                      "Expected ')' after expression.")) {
      return nullptr;
    }
    return innerExpression;
  }

  if (matchToken(TokenType::LEFTBRACE)) {
    return parseInitializerList();
  }

  if (matchToken(TokenType::NEW)) {
    return parseNewExpression();
  }

  reportError(peekToken(), "Expected expression.");
  return nullptr;
}

ExprPtr TDParser::parseInitializerList() {
  const Token &leftBraceToken = previousToken();
  std::vector<ExprPtr> elements;
  if (!parseCommaSeparatedExpressions(TokenType::RIGHTBRACE,
                                      "Expected '}' after initializer list.",
                                      elements)) {
    return nullptr;
  }

  return makeExpression<InitializerListExpr>(
      leftBraceToken.line, leftBraceToken.column, std::move(elements));
}

ExprPtr TDParser::parseNewExpression() {
  const Token &newKeywordToken = previousToken();
  auto allocatedTypeName = parseTypeName();
  if (!allocatedTypeName) {
    return nullptr;
  }

  if (matchToken(TokenType::LEFTPAREN)) {
    std::vector<ExprPtr> constructorArguments;
    if (!parseArgumentList(constructorArguments)) {
      return nullptr;
    }
    return makeExpression<NewExpr>(newKeywordToken.line, newKeywordToken.column,
                                   std::move(*allocatedTypeName),
                                   std::move(constructorArguments), nullptr,
                                   false);
  }

  if (matchToken(TokenType::LEFTBRACKET)) {
    ExprPtr arraySizeExpression = parseExpression();
    if (!arraySizeExpression) {
      return nullptr;
    }
    if (!consumeToken(TokenType::RIGHTBRACKET,
                      "Expected ']' after array size in 'new' expression.")) {
      return nullptr;
    }
    return makeExpression<NewExpr>(newKeywordToken.line, newKeywordToken.column,
                                   std::move(*allocatedTypeName),
                                   std::vector<ExprPtr>{},
                                   std::move(arraySizeExpression), true);
  }

  reportError(peekToken(),
              "Expected '(' or '[' after type name in 'new' expression.");
  return nullptr;
}

bool TDParser::parseArgumentList(std::vector<ExprPtr> &arguments) {
  return parseCommaSeparatedExpressions(
      TokenType::RIGHTPAREN, "Expected ')' after arguments.", arguments);
}

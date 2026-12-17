#include <sstream>
#include <string>
#include <variant>

#include <gtest/gtest.h>

#include "Parser/AST.hpp"
#include "ParserTestHelpers.hpp"

namespace {

using namespace zara::ast;
using zara_test::expectValidParse;
using zara_test::expressionToSExpression;

std::string statementToSExpression(const Stmt &statement);

std::string blockToSExpression(const BlockStmt &blockStmt) {
  std::ostringstream formattedStream;
  formattedStream << "(block";
  for (const auto &nestedStatement : blockStmt.statements) {
    formattedStream << " " << statementToSExpression(*nestedStatement);
  }
  formattedStream << ")";
  return formattedStream.str();
}

std::string variableDeclarationToSExpression(const VarDeclStmt &varDecl) {
  std::ostringstream formattedStream;
  formattedStream << "(var " << varDecl.typeName << " " << varDecl.name;
  if (varDecl.initializer) {
    formattedStream << " " << expressionToSExpression(*varDecl.initializer);
  }
  formattedStream << ")";
  return formattedStream.str();
}

std::string functionDeclarationToSExpression(const FunctionDeclStmt &fnDecl) {
  std::ostringstream formattedStream;
  formattedStream << "(fn " << fnDecl.name;
  if (fnDecl.returnType) {
    formattedStream << ":" << *fnDecl.returnType;
  }
  formattedStream << " (params";
  for (const auto &parameter : fnDecl.parameters) {
    formattedStream << " (" << parameter.typeName << " " << parameter.name
                    << ")";
  }
  formattedStream << ") " << blockToSExpression(fnDecl.body) << ")";
  return formattedStream.str();
}

struct StmtSExprVisitor {
  [[nodiscard]] std::string operator()(const ExprStmt &exprStmt) const {
    return "(expr " + expressionToSExpression(*exprStmt.expression) + ")";
  }

  [[nodiscard]] std::string operator()(const VarDeclStmt &varDecl) const {
    return variableDeclarationToSExpression(varDecl);
  }

  [[nodiscard]] std::string operator()(const BlockStmt &blockStmt) const {
    return blockToSExpression(blockStmt);
  }

  [[nodiscard]] std::string operator()(const IfStmt &ifStmt) const {
    std::ostringstream formattedStream;
    formattedStream << "(if " << expressionToSExpression(*ifStmt.condition)
                    << " " << statementToSExpression(*ifStmt.thenBranch);
    if (ifStmt.elseBranch) {
      formattedStream << " " << statementToSExpression(*ifStmt.elseBranch);
    }
    formattedStream << ")";
    return formattedStream.str();
  }

  [[nodiscard]] std::string operator()(const WhileStmt &whileStmt) const {
    return "(while " + expressionToSExpression(*whileStmt.condition) + " " +
           statementToSExpression(*whileStmt.body) + ")";
  }

  [[nodiscard]] std::string operator()(const DoWhileStmt &doWhileStmt) const {
    return "(do-while " + statementToSExpression(*doWhileStmt.body) + " " +
           expressionToSExpression(*doWhileStmt.condition) + ")";
  }

  [[nodiscard]] std::string operator()(const ForStmt &forStmt) const {
    std::ostringstream formattedStream;
    formattedStream << "(for ";
    formattedStream << (forStmt.initializer
                            ? statementToSExpression(*forStmt.initializer)
                            : "()");
    formattedStream << " "
                    << (forStmt.condition
                            ? expressionToSExpression(*forStmt.condition)
                            : "()");
    formattedStream << " "
                    << (forStmt.update
                            ? expressionToSExpression(*forStmt.update)
                            : "()");
    formattedStream << " " << statementToSExpression(*forStmt.body) << ")";
    return formattedStream.str();
  }

  [[nodiscard]] std::string operator()(const ReturnStmt &returnStmt) const {
    if (!returnStmt.value) {
      return "(return)";
    }
    return "(return " + expressionToSExpression(*returnStmt.value) + ")";
  }

  [[nodiscard]] std::string
  operator()(const FunctionDeclStmt &functionDecl) const {
    return functionDeclarationToSExpression(functionDecl);
  }

  [[nodiscard]] std::string operator()(const ClassDeclStmt &classDecl) const {
    std::ostringstream formattedStream;
    formattedStream << "(class " << classDecl.name;
    if (classDecl.baseClass) {
      formattedStream << "<:" << *classDecl.baseClass;
    }
    formattedStream << " (fields";
    for (const auto &field : classDecl.fields) {
      formattedStream << " " << variableDeclarationToSExpression(field);
    }
    formattedStream << ") (methods";
    for (const auto &method : classDecl.methods) {
      formattedStream << " " << functionDeclarationToSExpression(method);
    }
    formattedStream << "))";
    return formattedStream.str();
  }
};

std::string statementToSExpression(const Stmt &statement) {
  return std::visit(StmtSExprVisitor{}, statement.node);
}

TEST(ParserASTTest, BuildsExactAstForExpressionsAndLocations) {
  const std::string sourceCode =
      "int x = 1 + 2 * 3;\n"
      "x = -x + arr[0];\n";
  const std::string sourceCode = "int x = 1 + 2 * 3;\n"
                                 "x = -x + arr[0];\n";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 2u);

  const auto &firstStatement = *parsedProgram->statements[0];
  EXPECT_EQ(firstStatement.line, 1u);
  EXPECT_EQ(firstStatement.column, 1u);
  const auto *variableDeclaration =
      std::get_if<VarDeclStmt>(&firstStatement.node);
  ASSERT_NE(variableDeclaration, nullptr);
  EXPECT_EQ(variableDeclaration->typeName, "int");
  EXPECT_EQ(variableDeclaration->name, "x");
  ASSERT_NE(variableDeclaration->initializer, nullptr);

  const auto *additionExpr =
      std::get_if<BinaryExpr>(&variableDeclaration->initializer->node);
  ASSERT_NE(additionExpr, nullptr);
  EXPECT_EQ(additionExpr->operatorType, OperatorType::ADD);
  const auto *leftLiteral =
      std::get_if<LiteralExpr>(&additionExpr->left->node);
  const auto *leftLiteral = std::get_if<LiteralExpr>(&additionExpr->left->node);
  ASSERT_NE(leftLiteral, nullptr);
  EXPECT_EQ(leftLiteral->kind, LiteralKind::INT);
  EXPECT_EQ(leftLiteral->value, "1");

  const auto *multiplicationExpr =
      std::get_if<BinaryExpr>(&additionExpr->right->node);
  ASSERT_NE(multiplicationExpr, nullptr);
  EXPECT_EQ(multiplicationExpr->operatorType, OperatorType::MULTIPLY);
  const auto *multLeftLiteral =
      std::get_if<LiteralExpr>(&multiplicationExpr->left->node);
  const auto *multRightLiteral =
      std::get_if<LiteralExpr>(&multiplicationExpr->right->node);
  ASSERT_NE(multLeftLiteral, nullptr);
  ASSERT_NE(multRightLiteral, nullptr);
  EXPECT_EQ(multLeftLiteral->value, "2");
  EXPECT_EQ(multRightLiteral->value, "3");

  const auto &secondStatement = *parsedProgram->statements[1];
  EXPECT_EQ(secondStatement.line, 2u);
  EXPECT_EQ(secondStatement.column, 1u);
  const auto *expressionStatement =
      std::get_if<ExprStmt>(&secondStatement.node);
  ASSERT_NE(expressionStatement, nullptr);
  const auto *assignmentExpr =
      std::get_if<AssignExpr>(&expressionStatement->expression->node);
  ASSERT_NE(assignmentExpr, nullptr);
  const auto *targetIdentifier =
      std::get_if<IdentifierExpr>(&assignmentExpr->target->node);
  ASSERT_NE(targetIdentifier, nullptr);
  EXPECT_EQ(targetIdentifier->name, "x");

  const auto *rhsAdditionExpr =
      std::get_if<BinaryExpr>(&assignmentExpr->value->node);
  ASSERT_NE(rhsAdditionExpr, nullptr);
  EXPECT_EQ(rhsAdditionExpr->operatorType, OperatorType::ADD);
  const auto *unaryNegation =
      std::get_if<UnaryExpr>(&rhsAdditionExpr->left->node);
  ASSERT_NE(unaryNegation, nullptr);
  EXPECT_EQ(unaryNegation->operatorType, OperatorType::SUBTRACT);
  const auto *negatedIdentifier =
      std::get_if<IdentifierExpr>(&unaryNegation->operand->node);
  ASSERT_NE(negatedIdentifier, nullptr);
  EXPECT_EQ(negatedIdentifier->name, "x");

  const auto *arrayIndexExpr =
      std::get_if<IndexExpr>(&rhsAdditionExpr->right->node);
  ASSERT_NE(arrayIndexExpr, nullptr);
  const auto *arrayIdentifier =
      std::get_if<IdentifierExpr>(&arrayIndexExpr->array->node);
  const auto *indexLiteral =
      std::get_if<LiteralExpr>(&arrayIndexExpr->index->node);
  ASSERT_NE(arrayIdentifier, nullptr);
  ASSERT_NE(indexLiteral, nullptr);
  EXPECT_EQ(arrayIdentifier->name, "arr");
  EXPECT_EQ(indexLiteral->value, "0");
}

TEST(ParserASTTest, BuildsExactAstForConditionalStatements) {
  const std::string sourceCode = R"(
if (a > 10) {
  b = 1;
} else if (a == 0) {
  b = 2;
} else {
  b = 3;
}
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 1u);

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[0]),
            "(if (> a 10) "
            "(block (expr (= b 1))) "
            "(if (== a 0) "
            "(block (expr (= b 2))) "
            "(block (expr (= b 3)))))");
}

TEST(ParserASTTest, BuildsExactAstForForAndDoWhileLoops) {
  const std::string sourceCode = R"(
for (int i = 0; 5 > i; i = i + 1) {
  sum = sum + i;
}
do {
  sum = sum - 1;
} while (sum > 0);
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 2u);

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[0]),
            "(for (var int i 0) (> 5 i) (= i (+ i 1)) "
            "(block (expr (= sum (+ sum i)))))");

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[1]),
            "(do-while (block (expr (= sum (- sum 1)))) (> sum 0))");
}

TEST(ParserASTTest, BuildsExactAstForSubprogramsAndCalls) {
  const std::string sourceCode = R"(
function int clamp(int val, int maxVal) {
  if (val > maxVal) {
    return maxVal;
  }
  return val;
}
int res = clamp(15, 10);
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 2u);

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[0]),
            "(fn clamp:int (params (int val) (int maxVal)) "
            "(block "
            "(if (> val maxVal) (block (return maxVal))) "
            "(return val)))");

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[1]),
            "(var int res (call clamp 15 10))");
}

TEST(ParserASTTest, BuildsExactAstForClassesMethodsFieldsAndNew) {
  const std::string sourceCode = R"(
class Vector extends Object {
  float x;
  float y;

  function init(float px, float py) {
    this.x = px;
    this.y = py;
  }

  function float dot(Vector other) {
    return this.x * other.x + this.y * other.y;
  }
}

Vector v = new Vector(1.0, 2.0);
float d = v.dot(v);
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 3u);

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[0]),
            "(class Vector<:Object "
            "(fields (var float x) (var float y)) "
            "(methods "
            "(fn init (params (float px) (float py)) "
            "(block (expr (= (. this x) px)) (expr (= (. this y) py)))) "
            "(fn dot:float (params (Vector other)) "
            "(block (return (+ (* (. this x) (. other x)) (* (. this y) (. other y))))))))");
            "(block (return (+ (* (. this x) (. other x)) (* (. this y) (. "
            "other y))))))))");

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[1]),
            "(var Vector v (new Vector 1.0 2.0))");
  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[2]),
            "(var float d (call (. v dot) v))");
}

TEST(ParserASTTest, BuildsExactAstForNestedLoopsAndInitializers) {
  const std::string sourceCode = R"(
array nums = {10, 20, 30};
stack st = new stack();
for (int i = 0; 3 > i; i = i + 1) {
  while (nums[i] > 0) {
    nums[i] = nums[i] - 5;
  }
}
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 3u);

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[0]),
            "(var array nums (list 10 20 30))");
  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[1]),
            "(var stack st (new stack))");
  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[2]),
            "(for (var int i 0) (> 3 i) (= i (+ i 1)) "
            "(block (while (> ([ nums i) 0) "
            "(block (expr (= ([ nums i) (- ([ nums i) 5)))))))");
}

TEST(ParserASTTest, HandlesIfStatementsWithoutBracesCorrectly) {
  const std::string sourceCode = R"(
      if(1 == 2)
        int i = 1 + 2;
        if(2 == 4)
            int j = 1 + 3;
        else
            int k = 1 + 4;
  )";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 2u);

  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[0]),
            "(if (== 1 2) (var int i (+ 1 2)))");
  EXPECT_EQ(statementToSExpression(*parsedProgram->statements[1]),
            "(if (== 2 4) (var int j (+ 1 3)) (var int k (+ 1 4)))");
}

} // namespace

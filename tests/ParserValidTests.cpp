#include <gtest/gtest.h>

#include "ParserTestHelpers.hpp"

namespace {

using namespace zara::ast;
using zara_test::expectValidParse;
using zara_test::expressionToSExpression;

TEST(ParserValidTest, ParsesEmptyAndCommentOnlyPrograms) {
  auto emptyProgram = expectValidParse("");
  ASSERT_NE(emptyProgram, nullptr);
  EXPECT_TRUE(emptyProgram->statements.empty());

  auto commentOnlyProgram =
      expectValidParse("// only a comment\n// second line");
  ASSERT_NE(commentOnlyProgram, nullptr);
  EXPECT_TRUE(commentOnlyProgram->statements.empty());

  auto multilineCommentOnlyProgram = expectValidParse(
      "/* block comment\n"
      "   spanning multiple lines\n"
      "   with int x = ; inside */\n"
      "/**/");
  ASSERT_NE(multilineCommentOnlyProgram, nullptr);
  EXPECT_TRUE(multilineCommentOnlyProgram->statements.empty());
}

TEST(ParserValidTest, ParsesProgramsWithInterleavedMultilineComments) {
  const std::string sourceCode = R"(
/* header comment */
function /* return type */ int /* name */ sum(int a, /* param */ int b) {
  /* body
     comment */
  return a /* plus */ + b;
}
int res = sum(1, /* arg */ 2);
)";
  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 2u);
}

TEST(ParserValidTest, ParsesAllSupportedDataTypeDeclarations) {
  const std::string sourceCode = R"(
int a = 214;
float b = 214.623;
string c = "This is my custom \\string";
stack d = {1, 3, 456, 637};
array ef = {214, 215656, 876976};
int uninitialized;
array emptyArr = {};
stack s = new stack();
array sized = new array[10];
Point p = new Point(1, 2.5);
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 10u);

  const auto *intDeclaration =
      std::get_if<VarDeclStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(intDeclaration, nullptr);
  EXPECT_EQ(intDeclaration->typeName, "int");
  EXPECT_EQ(intDeclaration->name, "a");
  ASSERT_NE(intDeclaration->initializer, nullptr);
  EXPECT_EQ(expressionToSExpression(*intDeclaration->initializer), "214");

  const auto *uninitializedDeclaration =
      std::get_if<VarDeclStmt>(&parsedProgram->statements[5]->node);
  ASSERT_NE(uninitializedDeclaration, nullptr);
  EXPECT_EQ(uninitializedDeclaration->name, "uninitialized");
  EXPECT_EQ(uninitializedDeclaration->initializer, nullptr);

  const auto *stackDeclaration =
      std::get_if<VarDeclStmt>(&parsedProgram->statements[7]->node);
  ASSERT_NE(stackDeclaration, nullptr);
  EXPECT_EQ(stackDeclaration->typeName, "stack");
  EXPECT_EQ(expressionToSExpression(*stackDeclaration->initializer),
            "(new stack)");

  const auto *sizedArrayDeclaration =
      std::get_if<VarDeclStmt>(&parsedProgram->statements[8]->node);
  ASSERT_NE(sizedArrayDeclaration, nullptr);
  EXPECT_EQ(expressionToSExpression(*sizedArrayDeclaration->initializer),
            "(new[] array 10)");

  const auto *pointDeclaration =
      std::get_if<VarDeclStmt>(&parsedProgram->statements[9]->node);
  ASSERT_NE(pointDeclaration, nullptr);
  EXPECT_EQ(pointDeclaration->typeName, "Point");
  EXPECT_EQ(expressionToSExpression(*pointDeclaration->initializer),
            "(new Point 1 2.5)");
}

TEST(ParserValidTest, ParsesConditionalStatementsAndElseIfChains) {
  const std::string sourceCode = R"(
if (x > 10) {
  y = 1;
} else if (x > 5) {
  y = 2;
} else {
  y = 3;
}

if (flag == 1)
  count = count + 1;
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 2u);

  const auto *outerIfStmt =
      std::get_if<IfStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(outerIfStmt, nullptr);
  EXPECT_EQ(expressionToSExpression(*outerIfStmt->condition), "(> x 10)");
  EXPECT_TRUE(std::holds_alternative<BlockStmt>(outerIfStmt->thenBranch->node));

  const auto *elseIfStmt =
      std::get_if<IfStmt>(&outerIfStmt->elseBranch->node);
  ASSERT_NE(elseIfStmt, nullptr);
  EXPECT_EQ(expressionToSExpression(*elseIfStmt->condition), "(> x 5)");
  EXPECT_TRUE(std::holds_alternative<BlockStmt>(elseIfStmt->elseBranch->node));

  const auto *singleBranchIfStmt =
      std::get_if<IfStmt>(&parsedProgram->statements[1]->node);
  ASSERT_NE(singleBranchIfStmt, nullptr);
  EXPECT_EQ(singleBranchIfStmt->elseBranch, nullptr);
  EXPECT_TRUE(
      std::holds_alternative<ExprStmt>(singleBranchIfStmt->thenBranch->node));
}

TEST(ParserValidTest, BindsDanglingElseToNearestInnerIf) {
  const std::string sourceCode = R"(
if (a > 0)
  if (b > 0)
    x = 1;
  else
    x = 2;
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 1u);

  const auto *outerIfStmt =
      std::get_if<IfStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(outerIfStmt, nullptr);
  EXPECT_EQ(outerIfStmt->elseBranch, nullptr);

  const auto *innerIfStmt =
      std::get_if<IfStmt>(&outerIfStmt->thenBranch->node);
  ASSERT_NE(innerIfStmt, nullptr);
  EXPECT_NE(innerIfStmt->elseBranch, nullptr);
}

TEST(ParserValidTest, ParsesForLoopVariants) {
  const std::string sourceCode = R"(
for (int i = 0; 10 > i; i = i + 1) {
  sum = sum + i;
}

int j = 0;
for (j = 1; j > 0; j = j - 1)
  sum = sum + j;

for (; j > 0; j = j - 1) {
  sum = sum + 1;
}

for (int k = 0; ; k = k + 1) {
  sum = sum + k;
}

for (int m = 0; m > 0; ) {
  m = m - 1;
}

for (; ; ) {
  return;
}
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 7u);

  const auto *forWithVarInit =
      std::get_if<ForStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(forWithVarInit, nullptr);
  EXPECT_TRUE(
      std::holds_alternative<VarDeclStmt>(forWithVarInit->initializer->node));
  ASSERT_NE(forWithVarInit->condition, nullptr);
  ASSERT_NE(forWithVarInit->update, nullptr);

  const auto *forWithExprInit =
      std::get_if<ForStmt>(&parsedProgram->statements[2]->node);
  ASSERT_NE(forWithExprInit, nullptr);
  EXPECT_TRUE(
      std::holds_alternative<ExprStmt>(forWithExprInit->initializer->node));

  const auto *forWithoutInit =
      std::get_if<ForStmt>(&parsedProgram->statements[3]->node);
  ASSERT_NE(forWithoutInit, nullptr);
  EXPECT_EQ(forWithoutInit->initializer, nullptr);
  EXPECT_NE(forWithoutInit->condition, nullptr);
  EXPECT_NE(forWithoutInit->update, nullptr);

  const auto *forWithoutCondition =
      std::get_if<ForStmt>(&parsedProgram->statements[4]->node);
  ASSERT_NE(forWithoutCondition, nullptr);
  EXPECT_NE(forWithoutCondition->initializer, nullptr);
  EXPECT_EQ(forWithoutCondition->condition, nullptr);
  EXPECT_NE(forWithoutCondition->update, nullptr);

  const auto *forWithoutUpdate =
      std::get_if<ForStmt>(&parsedProgram->statements[5]->node);
  ASSERT_NE(forWithoutUpdate, nullptr);
  EXPECT_NE(forWithoutUpdate->initializer, nullptr);
  EXPECT_NE(forWithoutUpdate->condition, nullptr);
  EXPECT_EQ(forWithoutUpdate->update, nullptr);

  const auto *infiniteForLoop =
      std::get_if<ForStmt>(&parsedProgram->statements[6]->node);
  ASSERT_NE(infiniteForLoop, nullptr);
  EXPECT_EQ(infiniteForLoop->initializer, nullptr);
  EXPECT_EQ(infiniteForLoop->condition, nullptr);
  EXPECT_EQ(infiniteForLoop->update, nullptr);
}

TEST(ParserValidTest, ParsesDoWhileAndWhileLoopsIncludingNesting) {
  const std::string sourceCode = R"(
do {
  i = i - 1;
} while (i > 0);

do
  i = i + 1;
while (10 > i);

for (int k = 0; 5 > k; k = k + 1) {
  while (k == 0) {
    do {
      k = k + 1;
    } while (k > 0);
  }
}
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 3u);

  const auto *blockDoWhile =
      std::get_if<DoWhileStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(blockDoWhile, nullptr);
  EXPECT_TRUE(std::holds_alternative<BlockStmt>(blockDoWhile->body->node));
  EXPECT_EQ(expressionToSExpression(*blockDoWhile->condition), "(> i 0)");

  const auto *singleStmtDoWhile =
      std::get_if<DoWhileStmt>(&parsedProgram->statements[1]->node);
  ASSERT_NE(singleStmtDoWhile, nullptr);
  EXPECT_TRUE(std::holds_alternative<ExprStmt>(singleStmtDoWhile->body->node));
  EXPECT_EQ(expressionToSExpression(*singleStmtDoWhile->condition), "(> 10 i)");
}

TEST(ParserValidTest, ParsesSubprogramsWithVariousSignaturesAndBodies) {
  const std::string sourceCode = R"(
function emptyFn() {
}

function greet(string name) {
  return;
}

function int add(int a, int b) {
  return a + b;
}

function Point makePoint(float x, float y) {
  Point p = new Point(x, y);
  return p;
}

int total = add(1, 2);
int nested = add(add(1, 2), add(3, 4));
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 6u);

  const auto *emptyFunction =
      std::get_if<FunctionDeclStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(emptyFunction, nullptr);
  EXPECT_EQ(emptyFunction->name, "emptyFn");
  EXPECT_FALSE(emptyFunction->returnType.has_value());
  EXPECT_TRUE(emptyFunction->parameters.empty());
  EXPECT_TRUE(emptyFunction->body.statements.empty());

  const auto *greetFunction =
      std::get_if<FunctionDeclStmt>(&parsedProgram->statements[1]->node);
  ASSERT_NE(greetFunction, nullptr);
  EXPECT_EQ(greetFunction->name, "greet");
  ASSERT_EQ(greetFunction->parameters.size(), 1u);
  EXPECT_EQ(greetFunction->parameters[0].typeName, "string");
  EXPECT_EQ(greetFunction->parameters[0].name, "name");

  const auto *addFunction =
      std::get_if<FunctionDeclStmt>(&parsedProgram->statements[2]->node);
  ASSERT_NE(addFunction, nullptr);
  EXPECT_EQ(addFunction->name, "add");
  ASSERT_TRUE(addFunction->returnType.has_value());
  EXPECT_EQ(*addFunction->returnType, "int");
  ASSERT_EQ(addFunction->parameters.size(), 2u);

  const auto *makePointFunction =
      std::get_if<FunctionDeclStmt>(&parsedProgram->statements[3]->node);
  ASSERT_NE(makePointFunction, nullptr);
  EXPECT_EQ(makePointFunction->name, "makePoint");
  ASSERT_TRUE(makePointFunction->returnType.has_value());
  EXPECT_EQ(*makePointFunction->returnType, "Point");
}

TEST(ParserValidTest, ParsesClassesAndRealisticEndToEndZaraPrograms) {
  const std::string sourceCode = R"(
class Point extends Base {
  int x;
  float y;

  function init(int px, float py) {
    this.x = px;
    this.y = py;
    if (this.x > 0) {
      return this.x;
    } else {
      return 0;
    }
  }
}

function int compute(array items, int count) {
  int acc = 0;
  for (int i = 0; count > i; i = i + 1) {
    if (items[i] > 10) {
      acc = acc + items[i] * 2;
    } else if (items[i] == 0) {
      acc = acc + 1;
    } else {
      acc = acc - 1;
    }
  }

  int retries = 3;
  do {
    retries = retries - 1;
  } while (retries > 0);

  return acc;
}

array items = {1, 2, 3, 15};
stack s = new stack();
int result = compute(items, 4);
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 5u);

  const auto *pointClass =
      std::get_if<ClassDeclStmt>(&parsedProgram->statements[0]->node);
  ASSERT_NE(pointClass, nullptr);
  EXPECT_EQ(pointClass->name, "Point");
  ASSERT_TRUE(pointClass->baseClass.has_value());
  EXPECT_EQ(*pointClass->baseClass, "Base");
  EXPECT_EQ(pointClass->fields.size(), 2u);
  EXPECT_EQ(pointClass->methods.size(), 1u);
}

TEST(ParserValidTest, ParsesDemosMainZaraContent) {
  const std::string demoSource = R"(
int a = 214;

float b = 214.623;

string c = "This is my custom \\string";

stack d = {1, 3,456,637};

array ef = {214,215656,876976};

int sadjk1sdj = 1;
)";

  auto parsedProgram = expectValidParse(demoSource);
  ASSERT_NE(parsedProgram, nullptr);
  EXPECT_EQ(parsedProgram->statements.size(), 6u);
}

TEST(ParserValidTest, HandlesEmptyAndNoEofTokenVectorsGracefully) {
  SymbolTable symbolTable;
  TDParser emptyTokenParser({}, symbolTable);
  auto emptyProgram = emptyTokenParser.parse();
  ASSERT_NE(emptyProgram, nullptr);
  EXPECT_FALSE(emptyTokenParser.hasErrors());
  EXPECT_TRUE(emptyProgram->statements.empty());

  const size_t identifierIndex = symbolTable.add("x");
  const size_t literalIndex = symbolTable.add("42");
  const std::vector<Token> tokensWithoutEof{
      {TokenType::INTEGERKW, std::nullopt, 1, 1},
      {TokenType::IDENTIFIER, identifierIndex, 1, 5},
      {TokenType::ASSIGNMENT, std::nullopt, 1, 7},
      {TokenType::INTEGERLIT, literalIndex, 1, 9},
      {TokenType::SEMICOLON, std::nullopt, 1, 11},
  };
  TDParser parserWithoutEof(tokensWithoutEof, symbolTable);
  auto parsedProgram = parserWithoutEof.parse();
  ASSERT_NE(parsedProgram, nullptr);
  EXPECT_FALSE(parserWithoutEof.hasErrors());
  ASSERT_EQ(parsedProgram->statements.size(), 1u);
}

TEST(ParserValidTest, ParsesComplexRecursiveSubprogramsAndControlFlow) {
  const std::string sourceCode = R"(
function int binarySearch(array arr, int n, int target) {
  int low = 0;
  int high = n - 1;
  for (; high > low - 1; ) {
    int mid = (low + high) / 2;
    if (arr[mid] == target) {
      return mid;
    } else if (target > arr[mid]) {
      low = mid + 1;
    } else {
      high = mid - 1;
    }
  }
  return -1;
}

function int factorial(int n) {
  if (n == 0) {
    return 1;
  }
  return n * factorial(n - 1);
}

function runAll() {
  array nums = {2, 4, 6, 8, 10};
  int found = binarySearch(nums, 5, 8);
  int fact = factorial(5);
  do {
    fact = fact - 1;
  } while (fact > 10);
}
)";

  auto parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);
  ASSERT_EQ(parsedProgram->statements.size(), 3u);
}

} // namespace

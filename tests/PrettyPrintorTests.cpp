#include <sstream>
#include <string>

#include <gtest/gtest.h>

#include "Parser/PrettyPrintor.hpp"
#include "ParserTestHelpers.hpp"

namespace {

using zara_test::expectValidParse;

TEST(PrettyPrintorTest, HandlesNullProgramPointer) {
  PrettyPrintor prettyPrintor;
  ProgramPtr nullProgram = nullptr;
  EXPECT_EQ(prettyPrintor.format(nullProgram), "<null AST>\n");
}

TEST(PrettyPrintorTest, PrintsVariableDeclarationsAndLiterals) {
  const std::string sourceCode = R"(
int a = 214;
float b = 3.14;
string c = "hi\n\"there\"";
array arr = {1, 2};
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  std::ostringstream outputStream;
  prettyPrintor.print(parsedProgram, outputStream);
  const std::string formattedTree = outputStream.str();

  EXPECT_NE(formattedTree.find("Program (4 statements)"), std::string::npos);
  EXPECT_NE(formattedTree.find("VarDecl (type: int, name: a)"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("Literal (int: 214)"), std::string::npos);
  EXPECT_NE(formattedTree.find("Literal (float: 3.14)"), std::string::npos);
  EXPECT_NE(formattedTree.find(R"(Literal (string: "hi\n\"there\""))"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("InitializerList (2 elements)"),
            std::string::npos);
}

TEST(PrettyPrintorTest, PrintsControlFlowAndSubprogramsClearly) {
  const std::string sourceCode = R"(
class Point extends Base {
  int x;

  function int compute(int n) {
    for (int i = 0; n > i; i = i + 1) {
      if (i > 1) {
        return i;
      } else {
        i = i + 0;
      }
    }
    do {
      n = n - 1;
    } while (n > 0);
    while (n == 0) {
      return 0;
    }
    return this.x;
  }
}

stack s = new stack();
array a = new array[5];
int r = compute(a[0]);
)";

  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  const std::string formattedTree = prettyPrintor.format(parsedProgram);

  EXPECT_NE(formattedTree.find("ClassDecl (name: Point, extends: Base)"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("FunctionDecl (name: compute, returnType: int)"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("Param (type: int, name: n)"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("ForStmt"), std::string::npos);
  EXPECT_NE(formattedTree.find("IfStmt"), std::string::npos);
  EXPECT_NE(formattedTree.find("DoWhileStmt"), std::string::npos);
  EXPECT_NE(formattedTree.find("WhileStmt"), std::string::npos);
  EXPECT_NE(formattedTree.find("ReturnStmt"), std::string::npos);
  EXPECT_NE(formattedTree.find("MemberAccess (.x)"), std::string::npos);
  EXPECT_NE(formattedTree.find("This"), std::string::npos);
  EXPECT_NE(formattedTree.find("NewExpr (type: stack, 0 args)"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("NewArrayExpr (type: array)"),
            std::string::npos);
  EXPECT_NE(formattedTree.find("CallExpr (1 args)"), std::string::npos);
  EXPECT_NE(formattedTree.find("IndexExpr"), std::string::npos);
}

TEST(PrettyPrintorTest, PrintsEmptyForClausesAndUnaryAssignExpressions) {
  const std::string sourceCode = R"(
for (; ; ) {
  x = -y + 1;
}
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  const std::string formattedTree = prettyPrintor.format(*parsedProgram);

  EXPECT_NE(formattedTree.find("Initializer: <none>"), std::string::npos);
  EXPECT_NE(formattedTree.find("Condition: <none>"), std::string::npos);
  EXPECT_NE(formattedTree.find("Update: <none>"), std::string::npos);
  EXPECT_NE(formattedTree.find("AssignExpr (=)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (+)"), std::string::npos);
  EXPECT_NE(formattedTree.find("UnaryExpr (-)"), std::string::npos);
}

TEST(PrettyPrintorTest, PrintsAllOperatorTypesAndUnaryPlus) {
  const std::string sourceCode = R"(
/* print all operators */
int res = +a - b * c / d > e == f;
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  const std::string formattedTree = prettyPrintor.format(*parsedProgram);

  EXPECT_NE(formattedTree.find("UnaryExpr (+)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (-)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (*)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (/)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (>)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (==)"), std::string::npos);
}

} // namespace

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

TEST(PrettyPrintorTest, PrintsVariableDeclarationsAndLiteralsExactly) {
  const std::string sourceCode =
      "int a = 214;\n"
      "float b = 3.14;\n"
      "string c = \"hi\\n\\\"there\\\"\";\n"
      "bool d = true;\n"
      "bool e = false;\n"
      "array arr = {1, 2};\n";

  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  std::ostringstream outputStream;
  prettyPrintor.print(parsedProgram, outputStream);

  const std::string expected =
      "Program (6 statements)\n"
      "├── VarDecl (type: int, name: a) [1:1]\n"
      "│   └── Initializer\n"
      "│       └── Literal (int: 214) [1:9]\n"
      "├── VarDecl (type: float, name: b) [2:1]\n"
      "│   └── Initializer\n"
      "│       └── Literal (float: 3.14) [2:11]\n"
      "├── VarDecl (type: string, name: c) [3:1]\n"
      "│   └── Initializer\n"
      "│       └── Literal (string: \"hi\\n\\\"there\\\"\") [3:12]\n"
      "├── VarDecl (type: bool, name: d) [4:1]\n"
      "│   └── Initializer\n"
      "│       └── Literal (bool: true) [4:10]\n"
      "├── VarDecl (type: bool, name: e) [5:1]\n"
      "│   └── Initializer\n"
      "│       └── Literal (bool: false) [5:10]\n"
      "└── VarDecl (type: array, name: arr) [6:1]\n"
      "    └── Initializer\n"
      "        └── InitializerList (2 elements) [6:13]\n"
      "            ├── Literal (int: 1) [6:14]\n"
      "            └── Literal (int: 2) [6:17]\n";

  EXPECT_EQ(outputStream.str(), expected);
}

TEST(PrettyPrintorTest, PrintsEmptyForClausesAndUnaryAssignExpressionsExactly) {
  const std::string sourceCode =
      "for (; ; ) {\n"
      "  x = -y + 1;\n"
      "}\n";

  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  const std::string expected =
      "Program (1 statements)\n"
      "└── ForStmt [1:1]\n"
      "    ├── Initializer: <none>\n"
      "    ├── Condition: <none>\n"
      "    ├── Update: <none>\n"
      "    └── Body\n"
      "        └── BlockStmt (1 statements) [1:12]\n"
      "            └── ExprStmt [2:3]\n"
      "                └── AssignExpr (=) [2:5]\n"
      "                    ├── Target\n"
      "                    │   └── Identifier (x) [2:3]\n"
      "                    └── Value\n"
      "                        └── BinaryExpr (+) [2:10]\n"
      "                            ├── UnaryExpr (-) [2:7]\n"
      "                            │   └── Identifier (y) [2:8]\n"
      "                            └── Literal (int: 1) [2:12]\n";

  EXPECT_EQ(prettyPrintor.format(*parsedProgram), expected);
}

TEST(PrettyPrintorTest, PrintsAllOperatorTypesAndUnaryPlus) {
  const std::string sourceCode = R"(
/* print all operators */
int res = +a - b * c / d > e == f;
bool ok = !p && q || r < s && t <= u && v >= w && x != y;
)";
  ProgramPtr parsedProgram = expectValidParse(sourceCode);
  ASSERT_NE(parsedProgram, nullptr);

  PrettyPrintor prettyPrintor;
  const std::string formattedTree = prettyPrintor.format(*parsedProgram);

  EXPECT_NE(formattedTree.find("UnaryExpr (+)"), std::string::npos);
  EXPECT_NE(formattedTree.find("UnaryExpr (!)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (-)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (*)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (/)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (>)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (>=)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (<)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (<=)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (==)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (!=)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (&&)"), std::string::npos);
  EXPECT_NE(formattedTree.find("BinaryExpr (||)"), std::string::npos);
}

} // namespace

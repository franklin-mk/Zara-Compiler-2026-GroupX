#include <gtest/gtest.h>

#include "ParserTestHelpers.hpp"

namespace {

using zara_test::expectInvalidParse;

TEST(ParserInvalidTest, RejectsMissingSemicolons) {
  expectInvalidParse("int x = 5");
  expectInvalidParse("x = 1 + 2");
  expectInvalidParse("return 0");
  expectInvalidParse("do { x = 1; } while (x > 0)");
  expectInvalidParse("for (int i = 0 i > 0; i = i + 1) {}");
}

TEST(ParserInvalidTest, RejectsUnmatchedDelimiters) {
  expectInvalidParse("int x = (1 + 2;");
  expectInvalidParse("int x = (1 + 2));");
  expectInvalidParse("if (x > 0 { x = 1; }");
  expectInvalidParse("if x > 0) { x = 1; }");
  expectInvalidParse("if (x > 0) { x = 1;");
  expectInvalidParse("{ int x = 1;");
  expectInvalidParse("int x = 1; }");
  expectInvalidParse("int x = arr[0;");
  expectInvalidParse("int x = arr[];");
  expectInvalidParse("foo(1, 2;");
}

TEST(ParserInvalidTest, RejectsMalformedExpressions) {
  expectInvalidParse("int x = ;");
  expectInvalidParse("int x = 1 + ;");
  expectInvalidParse("int x = * 5;");
  expectInvalidParse("int x = / 5;");
  expectInvalidParse("int x = > 5;");
  expectInvalidParse("int x = == 5;");
  expectInvalidParse("int x = a + * b;");
  expectInvalidParse("int x = a == == b;");
  expectInvalidParse("int x = ();");
  expectInvalidParse("foo(1, );");
  expectInvalidParse("foo(, 1);");
  expectInvalidParse("array a = {1, };");
}

TEST(ParserInvalidTest, RejectsInvalidAssignmentTargets) {
  expectInvalidParse("1 = 2;");
  expectInvalidParse("\"hello\" = x;");
  expectInvalidParse("(a + b) = 5;");
  expectInvalidParse("foo() = 5;");
  expectInvalidParse("this = x;");
  expectInvalidParse("-a = 5;");
  expectInvalidParse("{1, 2} = x;");
}

TEST(ParserInvalidTest, RejectsInvalidMemberAccessAndNewExpressions) {
  expectInvalidParse("a.;");
  expectInvalidParse("a.123;");
  expectInvalidParse(".a;");
  expectInvalidParse("this.;");
  expectInvalidParse("{1, 2}.x;");
  expectInvalidParse("\"abc\".x;");
  expectInvalidParse("123();");
  expectInvalidParse("\"abc\"();");
  expectInvalidParse("(a + b)();");
  expectInvalidParse("123[0];");
  expectInvalidParse("new;");
  expectInvalidParse("new int;");
  expectInvalidParse("new Point(;");
  expectInvalidParse("new array[];");
}

TEST(ParserInvalidTest, RejectsInvalidConditionalStatements) {
  expectInvalidParse("if () { x = 1; }");
  expectInvalidParse("if (x > 0)");
  expectInvalidParse("else { x = 1; }");
  expectInvalidParse("if (x > 0) { } else");
  expectInvalidParse("if (x > 0) { } else { } else { }");
  expectInvalidParse("if (x > 0) int y = 1;");
}

TEST(ParserInvalidTest, RejectsIfStatementsLackingCondition) {
  {
    const auto errors = expectInvalidParse("if () { x = 1; }");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 5u);
    EXPECT_EQ(errors[0].message, "Expected expression.");
  }

  {
    const auto errors = expectInvalidParse("if (   ) x = 1;");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 8u);
    EXPECT_EQ(errors[0].message, "Expected expression.");
  }

  {
    const auto errors = expectInvalidParse("if ()");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 5u);
    EXPECT_EQ(errors[0].message, "Expected expression.");
  }

  {
    const auto errors = expectInvalidParse("if { x = 1; }");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 4u);
    EXPECT_EQ(errors[0].message, "Expected '(' after 'if'.");
  }

  {
    const auto errors = expectInvalidParse("if;");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 3u);
    EXPECT_EQ(errors[0].message, "Expected '(' after 'if'.");
  }

  {
    const auto errors = expectInvalidParse("if");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 3u);
    EXPECT_EQ(errors[0].message, "Expected '(' after 'if'.");
  }

  {
    const auto errors =
        expectInvalidParse("if (x > 0) { x = 1; } else if () { x = 2; }");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 32u);
    EXPECT_EQ(errors[0].message, "Expected expression.");
  }

  {
    const auto errors =
        expectInvalidParse("if (x > 0) { x = 1; } else if { x = 2; }");
    ASSERT_FALSE(errors.empty());
    EXPECT_EQ(errors[0].line, 1u);
    EXPECT_EQ(errors[0].column, 31u);
    EXPECT_EQ(errors[0].message, "Expected '(' after 'if'.");
  }

  expectInvalidParse("function foo() { if () { return 1; } }");
  expectInvalidParse("function foo() { if { return 1; } }");
}

TEST(ParserInvalidTest, RejectsInvalidForLoops) {
  expectInvalidParse("for () {}");
  expectInvalidParse("for (int i = 0; i > 0) {}");
  expectInvalidParse("for (int i = 0; i > 0; i = i + 1; i = i + 2) {}");
  expectInvalidParse("for int i = 0; i > 0; i = i + 1) {}");
  expectInvalidParse("for (int i = 0; i > 0; i = i + 1)");
  expectInvalidParse("for (int i = 0; i > 0; i = i + 1;) {}");
}

TEST(ParserInvalidTest, RejectsInvalidDoWhileAndWhileLoops) {
  expectInvalidParse("do { x = 1; }");
  expectInvalidParse("do { x = 1; } while;");
  expectInvalidParse("do { x = 1; } while ();");
  expectInvalidParse("do while (x > 0);");
  expectInvalidParse("while () { x = 1; }");
  expectInvalidParse("while (x > 0)");
  expectInvalidParse("while x > 0 { x = 1; }");
}

TEST(ParserInvalidTest, RejectsInvalidSubprogramsAndClasses) {
  expectInvalidParse("function () {}");
  expectInvalidParse("function 123() {}");
  expectInvalidParse("function foo(a) {}");
  expectInvalidParse("function foo(int) {}");
  expectInvalidParse("function foo(int a,) {}");
  expectInvalidParse("function foo(int a int b) {}");
  expectInvalidParse("function foo() return 1;");
  expectInvalidParse("if (x > 0) { function inner() {} }");
  expectInvalidParse("function outer() { function inner() {} }");

  expectInvalidParse("class {}");
  expectInvalidParse("class A extends {}");
  expectInvalidParse("class A { x = 1; }");
  expectInvalidParse("class A { int x;");
}

TEST(ParserInvalidTest, RejectsInvalidVariableDeclarationsAndStraySemicolons) {
  expectInvalidParse("int;");
  expectInvalidParse("int 123 = 5;");
  expectInvalidParse("int a = 5 6;");
  expectInvalidParse("int a, b;");
  expectInvalidParse(";");
}

TEST(ParserInvalidTest, RecoversAndReportsMultipleErrorsInOneProgram) {
  const std::string invalidSourceCode = R"(
int x = ;
if () {
  y = 1;
}
for (int i = 0; i > 0) {
  i = i + 1;
}
function bad(int) {
}
)";

  const auto parseErrors = expectInvalidParse(invalidSourceCode, 4);
  EXPECT_GE(parseErrors.size(), 4u);
}

TEST(ParserInvalidTest, ReportsExactErrorLineAndColumn) {
  const std::string invalidSourceCode = "int a = 1;\nint b = ;\n";
  const auto parseErrors = expectInvalidParse(invalidSourceCode, 1);
  ASSERT_FALSE(parseErrors.empty());
  EXPECT_EQ(parseErrors[0].line, 2u);
  EXPECT_EQ(parseErrors[0].column, 9u);
}

TEST(ParserInvalidTest, PreservesParseErrorLocationsAndRecoveryAcrossMultilineComments) {
  const std::string invalidSourceCode =
      "/* leading comment\n"
      "   with fake syntax error: int bad = ;\n"
      " */\n"
      "int /* mid */ x = /* before semi */ ;\n"
      "/* between errors\n"
      "   line 6 */\n"
      "if (/* empty */) {\n"
      "  y = 1;\n"
      "}\n";
  const auto parseErrors = expectInvalidParse(invalidSourceCode, 2);
  ASSERT_GE(parseErrors.size(), 2u);
  EXPECT_EQ(parseErrors[0].line, 4u);
  EXPECT_EQ(parseErrors[0].column, 37u);
  EXPECT_EQ(parseErrors[1].line, 7u);
  EXPECT_EQ(parseErrors[1].column, 16u);
}

} // namespace

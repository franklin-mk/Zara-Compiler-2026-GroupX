#include <gtest/gtest.h>

#include "ParserTestHelpers.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

zara::semantic::SemanticAnalyzer analyzeSource(std::string_view source) {
  auto parse = zara_test::parseZaraSource(source, zara_test::ParserKind::TopDown);
  EXPECT_TRUE(parse.lexSucceeded) << "Lexer failed for:\n" << source;
  EXPECT_NE(parse.program, nullptr) << "Parser failed for:\n" << source
                                    << "stderr:\n" << parse.stderrOutput;
  zara::semantic::SemanticAnalyzer analyzer;
  if (parse.program) {
    testing::internal::CaptureStderr();
    analyzer.analyze(*parse.program);
    (void)testing::internal::GetCapturedStderr();
  }
  return analyzer;
}

} // namespace

TEST(ExpressionAnalyzerTests, LiteralTypesDoNotProduceErrors) {
  auto analyzer = analyzeSource(R"(
    int a = 1;
    float b = 2.5;
    string s = "hi";
    bool t = true;
    bool f = false;
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(ExpressionAnalyzerTests, UndeclaredIdentifierReportsExpectedMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      return x;
    }
  )");
  ASSERT_TRUE(analyzer.hasErrors());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'x'.");
}

TEST(ExpressionAnalyzerTests, ArithmeticRequiresNumericOperands) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int a = 1 + "two";
      int b = true - 1;
      int c = "x" * 2;
      int d = 4 / false;
      return 0;
    }
  )");
  ASSERT_GE(analyzer.errors().size(), 4u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '+' requires numeric operands, got 'int' and 'string'.");
  EXPECT_EQ(analyzer.errors()[1].message,
            "Operator '-' requires numeric operands, got 'bool' and 'int'.");
  EXPECT_EQ(analyzer.errors()[2].message,
            "Operator '*' requires numeric operands, got 'string' and 'int'.");
  EXPECT_EQ(analyzer.errors()[3].message,
            "Operator '/' requires numeric operands, got 'int' and 'bool'.");
}

TEST(ExpressionAnalyzerTests, ComparisonProducesBoolContextAndChecksNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int a = 1;
      int b = 2;
      bool r1 = a > b;
      bool r2 = a >= b;
      bool r3 = a < b;
      bool r4 = a <= b;
      if (r1 || r2 || r3 || r4) { return 1; }
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(ExpressionAnalyzerTests, RelationalOperatorsRequireNumericOperands) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      bool r1 = "a" > "b";
      bool r2 = "a" >= "b";
      bool r3 = true < 1;
      bool r4 = 1 <= "b";
      return 0;
    }
  )");
  ASSERT_GE(analyzer.errors().size(), 4u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '>' requires numeric operands, got 'string' and 'string'.");
  EXPECT_EQ(analyzer.errors()[1].message,
            "Operator '>=' requires numeric operands, got 'string' and 'string'.");
  EXPECT_EQ(analyzer.errors()[2].message,
            "Operator '<' requires numeric operands, got 'bool' and 'int'.");
  EXPECT_EQ(analyzer.errors()[3].message,
            "Operator '<=' requires numeric operands, got 'int' and 'string'.");
}

TEST(ExpressionAnalyzerTests, EqualityRejectsIncompatibleTypes) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      if (1 == "1") { return 1; }
      if (true != "true") { return 2; }
      return 0;
    }
  )");
  ASSERT_GE(analyzer.errors().size(), 2u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '==' cannot compare 'int' and 'string'.");
  EXPECT_EQ(analyzer.errors()[1].message,
            "Operator '!=' cannot compare 'bool' and 'string'.");
}

TEST(ExpressionAnalyzerTests, EqualityAndInequalityAllowSameNonNumericTypes) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      string a = "x";
      string b = "y";
      bool p = true;
      bool q = false;
      if (a == b && a != b) { return 1; }
      if (p == q || p != q) { return 2; }
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(ExpressionAnalyzerTests, LogicalAndNotOperatorsAcceptBoolAndNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      bool a = true;
      bool b = false;
      int n = 1;
      bool c1 = a && b;
      bool c2 = a || b;
      bool c3 = !a;
      bool c4 = !n && (n || b);
      if (c1 || c2 || c3 || c4) { return 1; }
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(ExpressionAnalyzerTests, LogicalAndNotOperatorsRejectStringOperands) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      bool c1 = "a" && true;
      bool c2 = false || "b";
      bool c3 = !"nope";
      return 0;
    }
  )");
  ASSERT_GE(analyzer.errors().size(), 3u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '&&' requires boolean or numeric operands, got 'string' and 'bool'.");
  EXPECT_EQ(analyzer.errors()[1].message,
            "Operator '||' requires boolean or numeric operands, got 'bool' and 'string'.");
  EXPECT_EQ(analyzer.errors()[2].message,
            "Unary '!' requires boolean or numeric operand, got 'string'.");
}

TEST(ExpressionAnalyzerTests, UnaryMinusRequiresNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = -"hi";
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Unary '-' requires numeric operand, got 'string'.");
}

TEST(ExpressionAnalyzerTests, AssignmentTypeMismatchReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 0;
      x = "oops";
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Cannot assign 'string' to target of type 'int'.");
}

TEST(ExpressionAnalyzerTests, InvalidAssignmentTargetIsRejectedByParser) {
  auto parse = zara_test::parseZaraSource(R"(
    function int main() {
      1 = 2;
      return 0;
    }
  )", zara_test::ParserKind::TopDown);
  EXPECT_EQ(parse.program, nullptr);
  ASSERT_FALSE(parse.errors.empty());
  EXPECT_EQ(parse.errors[0].message, "Invalid assignment target.");
}

TEST(ExpressionAnalyzerTests, FunctionCallChecksArityAndArgumentTypes) {
  auto analyzer = analyzeSource(R"(
    function int add(int a, int b) { return a + b; }
    function int main() {
      add(1);
      add(1, "two");
      return 0;
    }
  )");
  ASSERT_GE(analyzer.errors().size(), 2u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Function 'add' expects 2 argument(s), got 1.");
  EXPECT_EQ(analyzer.errors()[1].message,
            "Argument 2 of 'add' expects 'int', got 'string'.");
}

TEST(ExpressionAnalyzerTests, CallToUndeclaredFunctionReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() { foo(); return 0; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Call to undeclared function 'foo'.");
}

TEST(ExpressionAnalyzerTests, CallingNonFunctionReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 5;
      x();
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "'x' is not a function.");
}

TEST(ExpressionAnalyzerTests, IndexingNonArrayReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 0;
      return x[0];
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Indexing requires an array, got 'int'.");
}

TEST(ExpressionAnalyzerTests, ArrayIndexMustBeIntReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      array a = {1, 2, 3};
      return a["oops"];
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Array index must be 'int', got 'string'.");
}

TEST(ExpressionAnalyzerTests, NewArraySizeMustBeInt) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      array a = new int["bad"];
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Array size must be 'int', got 'string'.");
}

TEST(ExpressionAnalyzerTests, TopLevelReturnMustBeInteger) {
  auto analyzer = analyzeSource(R"(
    string s = "hi";
    return s;
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Top-level return must be an integer, got 'string'.");

  auto analyzer2 = analyzeSource(R"(
    array a = {1, 2, 3};
    return a;
  )");
  ASSERT_FALSE(analyzer2.errors().empty());
  EXPECT_EQ(analyzer2.errors()[0].message,
            "Top-level return must be an integer, got 'int[]'.");

  auto analyzer3 = analyzeSource(R"(
    return 3.14;
  )");
  ASSERT_FALSE(analyzer3.errors().empty());
  EXPECT_EQ(analyzer3.errors()[0].message,
            "Top-level return must be an integer, got 'float'.");

  auto analyzer4 = analyzeSource(R"(
    return true;
  )");
  ASSERT_FALSE(analyzer4.errors().empty());
  EXPECT_EQ(analyzer4.errors()[0].message,
            "Top-level return must be an integer, got 'bool'.");

  auto analyzer5 = analyzeSource(R"(
    return 42;
  )");
  EXPECT_FALSE(analyzer5.hasErrors());
}

TEST(ExpressionAnalyzerTests, NestedArithmeticIsTyped) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 1 + 2 * 3 - 4 / 2;
      return x;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

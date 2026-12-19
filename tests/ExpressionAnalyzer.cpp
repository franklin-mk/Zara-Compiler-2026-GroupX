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
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '+' requires numeric operands, got 'int' and 'string'.");
}

TEST(ExpressionAnalyzerTests, ComparisonProducesBoolContextAndChecksNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int a = 1;
      int b = 2;
      if (a > b) { return 1; }
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(ExpressionAnalyzerTests, EqualityRejectsIncompatibleTypes) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      if (1 == "1") { return 1; }
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '==' cannot compare 'int' and 'string'.");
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
  // The parser rejects invalid assignment targets before semantic analysis.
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

TEST(ExpressionAnalyzerTests, GreaterThanRequiresNumericOperands) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      if ("a" > "b") { return 1; }
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '>' requires numeric operands, got 'string' and 'string'.");
}

TEST(ExpressionAnalyzerTests, EqualityAllowsSameNonNumericTypes) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      string a = "x";
      string b = "x";
      if (a == b) { return 1; }
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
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

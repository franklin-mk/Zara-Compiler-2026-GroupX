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

TEST(SemanticAnalyzerTests, ValidProgramProducesNoErrors) {
  auto analyzer = analyzeSource(R"(
    function int add(int a, int b) { return a + b; }
    function int main() {
      int x = add(1, 2);
      if (x > 0) { return x; }
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
  EXPECT_TRUE(analyzer.errors().empty());
}

TEST(SemanticAnalyzerTests, ReportsUndeclaredVariableWithMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() { return y; }
  )");
  ASSERT_EQ(analyzer.errors().size(), 1u);
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'y'.");
}

TEST(SemanticAnalyzerTests, ReportsTypeMismatchOnBinaryOp) {
  auto analyzer = analyzeSource(R"(
    function int main() { int x = 1 - "s"; return 0; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Operator '-' requires numeric operands, got 'int' and 'string'.");
}

TEST(SemanticAnalyzerTests, ForwardReferenceToFunctionIsAllowed) {
  auto analyzer = analyzeSource(R"(
    function int main() { return foo(); }
    function int foo() { return 42; }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(SemanticAnalyzerTests, ThisOutsideClassIsError) {
  auto analyzer = analyzeSource(R"(
    function int main() { return this; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  bool found = false;
  for (const auto &e : analyzer.errors()) {
    if (e.message == "'this' used outside of a class method.") found = true;
  }
  EXPECT_TRUE(found);
}

TEST(SemanticAnalyzerTests, NumericWideningIntToFloatAllowed) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      float f = 1;
      return 0;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(SemanticAnalyzerTests, FloatToIntAssignmentRejected) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 3.14;
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Cannot initialize 'x' of type 'int' with value of type 'float'.");
}

TEST(SemanticAnalyzerTests, NestedScopesAllowShadowing) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 1;
      {
        int x = 2;
        return x;
      }
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(SemanticAnalyzerTests, ClassRedeclarationReportsMessage) {
  auto analyzer = analyzeSource(R"(
    class C { int a; }
    class C { int b; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Redeclaration of class 'C' in the same scope.");
}

TEST(SemanticAnalyzerTests, UseBeforeDeclareInSameScopeIsError) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int y = x;
      int x = 1;
      return y;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'x'.");
}

TEST(SemanticAnalyzerTests, ReturnOutsideFunctionMessage) {
  auto analyzer = analyzeSource(R"(
    return 5;
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Return statement used outside of a function.");
}

TEST(SemanticAnalyzerTests, ArgumentTypeMismatchMessage) {
  auto analyzer = analyzeSource(R"(
    function int f(int n) { return n; }
    function int main() { f("x"); return 0; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Argument 1 of 'f' expects 'int', got 'string'.");
}

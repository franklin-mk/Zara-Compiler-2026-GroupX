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

TEST(StatementAnalyzerTests, VariableInitializationTypeMismatch) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = "hello";
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Cannot initialize 'x' of type 'int' with value of type 'string'.");
}

TEST(StatementAnalyzerTests, RedeclarationInSameScope) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      int x = 1;
      int x = 2;
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Redeclaration of 'x' in the same scope.");
}

TEST(StatementAnalyzerTests, IfConditionMustBeBoolOrNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      if ("nope") { return 1; }
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "If condition must be boolean or numeric, got 'string'.");
}

TEST(StatementAnalyzerTests, WhileConditionMustBeBoolOrNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      while ("nope") { return 1; }
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "While condition must be boolean or numeric, got 'string'.");
}

TEST(StatementAnalyzerTests, DoWhileConditionMustBeBoolOrNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      do { return 1; } while ("nope");
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Do-while condition must be boolean or numeric, got 'string'.");
}

TEST(StatementAnalyzerTests, ForConditionMustBeBoolOrNumeric) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      for (int i = 0; "nope"; i = i + 1) { return 1; }
      return 0;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "For condition must be boolean or numeric, got 'string'.");
}

TEST(StatementAnalyzerTests, ReturnOutsideFunctionReportsMessage) {
  auto analyzer = analyzeSource(R"(
    return 5;
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Return statement used outside of a function.");
}

TEST(StatementAnalyzerTests, ReturnTypeMismatchReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      return "oops";
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Return type mismatch: expected 'int', got 'string'.");
}

TEST(StatementAnalyzerTests, MissingValueInNonVoidFunctionReportsMessage) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      return;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Non-void function must return a value of type 'int'.");
}

TEST(StatementAnalyzerTests, DuplicateParametersReported) {
  auto analyzer = analyzeSource(R"(
    function int add(int a, int a) { return a; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Duplicate parameter 'a' in function 'add'.");
}

TEST(StatementAnalyzerTests, ClassMethodCanUseThisAndFields) {
  auto analyzer = analyzeSource(R"(
    class Point {
      int x;
      function int getX() {
        int y = x;
        return this.x;
      }
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(StatementAnalyzerTests, ClassMethodFieldOutsideClassIsError) {
  auto analyzer = analyzeSource(R"(
    class Point {
      int fieldOnly;
    }
    function int main() {
      return fieldOnly;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'fieldOnly'.");
}

TEST(StatementAnalyzerTests, RedeclarationOfFunctionInSameScope) {
  auto analyzer = analyzeSource(R"(
    function int foo() { return 1; }
    function int foo() { return 2; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Redeclaration of function 'foo' in the same scope.");
}

TEST(StatementAnalyzerTests, RedeclarationOfClassInSameScope) {
  auto analyzer = analyzeSource(R"(
    class A { int x; }
    class A { int y; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Redeclaration of class 'A' in the same scope.");
}

TEST(StatementAnalyzerTests, VoidFunctionCanReturnWithoutValue) {
  auto analyzer = analyzeSource(R"(
    function log() { return; }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(StatementAnalyzerTests, VoidFunctionReturningValueReportsMismatch) {
  auto analyzer = analyzeSource(R"(
    function log() { return 1; }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Return type mismatch: expected 'void', got 'int'.");
}

TEST(StatementAnalyzerTests, NestedBlockScopesAreIsolated) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      { int x = 1; }
      return x;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'x'.");
}

TEST(StatementAnalyzerTests, GlobalAndOuterScopeVariablesAreAccessible) {
  auto analyzer = analyzeSource(R"(
    int g = 10;
    function int main() {
      int outer = g + 1;
      {
        int inner = outer + g;
      }
      return outer;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(StatementAnalyzerTests, InnerBlockCanShadowOuterVariable) {
  auto analyzer = analyzeSource(R"(
    int x = 1;
    function int main() {
      int x = 2;
      {
        string x = "shadow";
        if (x == "shadow") { return 1; }
      }
      return x;
    }
  )");
  EXPECT_FALSE(analyzer.hasErrors());
}

TEST(StatementAnalyzerTests, RedeclaringParameterInFunctionBodyIsError) {
  auto analyzer = analyzeSource(R"(
    function int foo(int a) {
      int a = 5;
      return a;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Redeclaration of 'a' in the same scope.");
}

TEST(StatementAnalyzerTests, FunctionLocalScopesAreIsolated) {
  auto analyzer = analyzeSource(R"(
    function int first() {
      int secret = 42;
      return secret;
    }
    function int second() {
      return secret;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'secret'.");
}

TEST(StatementAnalyzerTests, ForLoopVariableIsScopedToLoop) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      for (int i = 0; i < 3; i = i + 1) {
        int inside = i;
      }
      return i;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'i'.");
}

TEST(StatementAnalyzerTests, ConditionalBlockScopeIsIsolated) {
  auto analyzer = analyzeSource(R"(
    function int main() {
      if (true) {
        int temp = 1;
      }
      return temp;
    }
  )");
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message, "Undeclared identifier 'temp'.");
}

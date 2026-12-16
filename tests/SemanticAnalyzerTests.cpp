#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "ParserTestHelpers.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

using zara::semantic::SemanticAnalyzer;
using zara::semantic::SemanticError;
using zara_test::ParserKind;

struct AnalysisOutcome {
  ProgramPtr program;
  std::vector<SemanticError> errors;
  std::string stderrOutput;
  bool lexSucceeded{false};
  bool parseSucceeded{false};
};

[[nodiscard]] AnalysisOutcome analyzeSource(std::string_view sourceCode,
                                            ParserKind parserKind) {
  AnalysisOutcome outcome;
  auto parsed = zara_test::parseZaraSource(sourceCode, parserKind);
  outcome.program = std::move(parsed.program);
  outcome.lexSucceeded = parsed.lexSucceeded;
  outcome.parseSucceeded = outcome.program != nullptr && parsed.errors.empty();
  if (!outcome.program) {
    outcome.stderrOutput = std::move(parsed.stderrOutput);
    return outcome;
  }

  testing::internal::CaptureStderr();
  SemanticAnalyzer analyzer;
  analyzer.analyze(*outcome.program);
  outcome.stderrOutput = std::move(parsed.stderrOutput) +
                         testing::internal::GetCapturedStderr();
  outcome.errors = analyzer.errors();
  return outcome;
}

[[nodiscard]] std::string loadFixture(const char *fileName) {
  const auto path =
      std::filesystem::path(__FILE__).parent_path() / "semantics" / fileName;
  std::ifstream input(path);
  if (!input) return {};
  return {std::istreambuf_iterator<char>{input},
          std::istreambuf_iterator<char>{}};
}

[[nodiscard]] std::string describeErrors(
    const std::vector<SemanticError> &errors) {
  std::ostringstream stream;
  for (const auto &error : errors) {
    stream << error.line << ':' << error.column << ": " << error.message
           << '\n';
  }
  return stream.str();
}

[[nodiscard]] bool containsMessage(const std::vector<SemanticError> &errors,
                                   std::string_view fragment) {
  for (const auto &error : errors) {
    if (error.message.find(fragment) != std::string::npos) return true;
  }
  return false;
}

void expectBothParsersSucceeded(const AnalysisOutcome &outcome,
                                std::string_view sourceCode) {
  EXPECT_TRUE(outcome.lexSucceeded) << "Lexer failed on:\n" << sourceCode;
  EXPECT_TRUE(outcome.parseSucceeded)
      << "Parser failed on:\n"
      << sourceCode << "\nDiagnostics:\n"
      << outcome.stderrOutput;
  EXPECT_NE(outcome.program, nullptr)
      << "Missing AST for:\n"
      << sourceCode;
}

void expectNoSemanticErrors(std::string_view sourceCode) {
  for (const ParserKind parserKind :
       {ParserKind::TopDown, ParserKind::BottomUp}) {
    SCOPED_TRACE(parserKind == ParserKind::TopDown ? "top-down" : "bottom-up");
    const auto outcome = analyzeSource(sourceCode, parserKind);
    expectBothParsersSucceeded(outcome, sourceCode);
    EXPECT_TRUE(outcome.errors.empty()) << describeErrors(outcome.errors);
  }
}

void expectSemanticError(std::string_view sourceCode,
                         std::string_view expectedFragment) {
  for (const ParserKind parserKind :
       {ParserKind::TopDown, ParserKind::BottomUp}) {
    SCOPED_TRACE(parserKind == ParserKind::TopDown ? "top-down" : "bottom-up");
    const auto outcome = analyzeSource(sourceCode, parserKind);
    expectBothParsersSucceeded(outcome, sourceCode);
    EXPECT_TRUE(containsMessage(outcome.errors, expectedFragment))
        << "Expected error containing '" << expectedFragment << "'; got:\n"
        << describeErrors(outcome.errors);
  }
}

TEST(SemanticAnalyzerTest, ValidFixturePassesWithBothParsers) {
  const std::string sourceCode = loadFixture("valid_semantics.zara");
  ASSERT_FALSE(sourceCode.empty()) << "Could not read valid_semantics.zara";

  const auto topDown = analyzeSource(sourceCode, ParserKind::TopDown);
  const auto bottomUp = analyzeSource(sourceCode, ParserKind::BottomUp);
  expectBothParsersSucceeded(topDown, sourceCode);
  expectBothParsersSucceeded(bottomUp, sourceCode);

  EXPECT_TRUE(topDown.errors.empty()) << describeErrors(topDown.errors);
  EXPECT_TRUE(bottomUp.errors.empty()) << describeErrors(bottomUp.errors);
  EXPECT_EQ(describeErrors(topDown.errors), describeErrors(bottomUp.errors));
}

TEST(SemanticAnalyzerTest, InvalidFixtureReportsAllOriginalCategories) {
  const std::string sourceCode = loadFixture("invalid_semantics.zara");
  ASSERT_FALSE(sourceCode.empty()) << "Could not read invalid_semantics.zara";

  const auto topDown = analyzeSource(sourceCode, ParserKind::TopDown);
  const auto bottomUp = analyzeSource(sourceCode, ParserKind::BottomUp);
  expectBothParsersSucceeded(topDown, sourceCode);
  expectBothParsersSucceeded(bottomUp, sourceCode);
  ASSERT_FALSE(topDown.errors.empty());
  ASSERT_FALSE(bottomUp.errors.empty());
  EXPECT_EQ(describeErrors(topDown.errors), describeErrors(bottomUp.errors));

  constexpr std::string_view expectedMessages[] = {
      "Redeclaration of 'x'",
      "Cannot initialize 'badAssign'",
      "Cannot assign 'float'",
      "Operator '*' requires numeric operands",
      "Return type mismatch",
      "Undeclared identifier 'undeclaredVar'",
      "expects 2 argument(s), got 1",
      "Argument 1 of 'addScaled' expects 'int'",
      "Array index must be 'int'",
      "Cannot assign 'string' to target of type 'int'",
      "Cannot push 'int' onto stack of 'string'",
      "Cannot initialize 'popped' of type 'float'",
      "Undeclared identifier 'innerOnly'",
      "has no return statement",
      "Unknown type 'Bogus'",
      "has no method 'nope'",
  };
  for (const auto message : expectedMessages) {
    EXPECT_TRUE(containsMessage(topDown.errors, message))
        << "Missing diagnostic containing '" << message << "'; got:\n"
        << describeErrors(topDown.errors);
  }
}

TEST(SemanticAnalyzerTest, AllowsIntToFloatWideningButRejectsNarrowing) {
  expectNoSemanticErrors("float widened = 1;");
  expectSemanticError("int narrowed = 1.5;", "Cannot initialize 'narrowed'");
}

TEST(SemanticAnalyzerTest, ScopesDeclarationsInsideUnbracedBranches) {
  expectSemanticError("if (1)\n  int branchOnly = 7;\nbranchOnly = 8;",
                      "Undeclared identifier 'branchOnly'");
}

TEST(SemanticAnalyzerTest, EnforcesReturnStatementsAndReturnTypes) {
  expectSemanticError("function int missing() { int value = 1; }",
                      "has no return statement");
  expectSemanticError("function int wrong() { return \"text\"; }",
                      "Return type mismatch");
  expectNoSemanticErrors("function empty() { return; }");
}

TEST(SemanticAnalyzerTest, ResetsStateBetweenAnalyses) {
  const std::string invalidSource = loadFixture("invalid_semantics.zara");
  const std::string validSource = loadFixture("valid_semantics.zara");
  ASSERT_FALSE(invalidSource.empty());
  ASSERT_FALSE(validSource.empty());

  auto invalidAst = zara_test::parseZaraSource(invalidSource);
  auto validAst = zara_test::parseZaraSource(validSource);
  ASSERT_NE(invalidAst.program, nullptr) << invalidAst.stderrOutput;
  ASSERT_NE(validAst.program, nullptr) << validAst.stderrOutput;

  testing::internal::CaptureStderr();
  SemanticAnalyzer analyzer;
  analyzer.analyze(*invalidAst.program);
  (void)testing::internal::GetCapturedStderr();
  EXPECT_TRUE(analyzer.hasErrors());

  testing::internal::CaptureStderr();
  analyzer.analyze(*validAst.program);
  (void)testing::internal::GetCapturedStderr();
  EXPECT_FALSE(analyzer.hasErrors());
  EXPECT_TRUE(analyzer.errors().empty());
}

} // namespace

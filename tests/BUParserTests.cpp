#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "BUParser.hpp"
#include "ParserTestHelpers.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

using zara_test::parseZaraSource;
using zara_test::ParserKind;

TEST(BUParserTest, ReportsDetailedSyntaxErrorsWithExactLocations) {
  const auto missingExpression =
      parseZaraSource("int a = 1;\nint b = ;\n", ParserKind::BottomUp);
  EXPECT_TRUE(missingExpression.lexSucceeded);
  EXPECT_EQ(missingExpression.program, nullptr);
  ASSERT_FALSE(missingExpression.errors.empty());
  EXPECT_EQ(missingExpression.errors[0].line, 2u);
  EXPECT_EQ(missingExpression.errors[0].column, 9u);
  EXPECT_EQ(missingExpression.errors[0].message, "Expected expression.");
  EXPECT_FALSE(missingExpression.stderrOutput.empty());

  const auto missingClosingParenthesis = parseZaraSource(
      "if (x > 0 { x = 1; }", ParserKind::BottomUp);
  EXPECT_EQ(missingClosingParenthesis.program, nullptr);
  ASSERT_FALSE(missingClosingParenthesis.errors.empty());
  EXPECT_EQ(missingClosingParenthesis.errors[0].line, 1u);
  EXPECT_EQ(missingClosingParenthesis.errors[0].column, 11u);
  EXPECT_EQ(missingClosingParenthesis.errors[0].message,
            "Expected ')' after 'if' condition.");
}

TEST(BUParserTest, RoutesSemanticActionErrorsToDiagnostics) {
  const auto invalidAssignment =
      parseZaraSource("(a + b) = 5;", ParserKind::BottomUp);
  EXPECT_EQ(invalidAssignment.program, nullptr);
  ASSERT_FALSE(invalidAssignment.errors.empty());
  EXPECT_EQ(invalidAssignment.errors[0].line, 1u);
  EXPECT_EQ(invalidAssignment.errors[0].column, 9u);
  EXPECT_EQ(invalidAssignment.errors[0].message, "Invalid assignment target.");

  const auto invalidCall = parseZaraSource("123();", ParserKind::BottomUp);
  EXPECT_EQ(invalidCall.program, nullptr);
  ASSERT_FALSE(invalidCall.errors.empty());
  EXPECT_EQ(invalidCall.errors[0].line, 1u);
  EXPECT_EQ(invalidCall.errors[0].column, 4u);
  EXPECT_EQ(invalidCall.errors[0].message, "Expression is not callable.");
}

TEST(BUParserTest, TreatsLeadingBraceAsBlockRatherThanInitializerList) {
  const auto leadingInitializerList =
      parseZaraSource("{1, 2};", ParserKind::BottomUp);
  EXPECT_EQ(leadingInitializerList.program, nullptr);
  ASSERT_FALSE(leadingInitializerList.errors.empty());
  EXPECT_EQ(leadingInitializerList.errors[0].line, 1u);
  EXPECT_EQ(leadingInitializerList.errors[0].column, 3u);
}

TEST(BUParserTest, HandlesEmptyAndNoEofTokenVectorsGracefully) {
  SymbolTable symbolTable;
  BUParser emptyTokenParser({}, symbolTable);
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
  BUParser parserWithoutEof(tokensWithoutEof, symbolTable);
  auto parsedProgram = parserWithoutEof.parse();
  ASSERT_NE(parsedProgram, nullptr);
  EXPECT_FALSE(parserWithoutEof.hasErrors());
  ASSERT_EQ(parsedProgram->statements.size(), 1u);
}

TEST(BUParserTest, RecoversFromMultipleInvalidAssignmentTargets) {
  const auto result = parseZaraSource(R"(
1 = 2;
1.5 = 2;
"hello" = x;
(a + b) = 5;
foo() = 5;
this = x;
-a = 5;
+a = 5;
)",
                                      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 8u);
  for (const auto &err : result.errors) {
    EXPECT_EQ(err.message, "Invalid assignment target.");
  }
  EXPECT_EQ(result.errors[0].line, 2u);
  EXPECT_EQ(result.errors[1].line, 3u);
  EXPECT_EQ(result.errors[2].line, 4u);
  EXPECT_EQ(result.errors[3].line, 5u);
  EXPECT_EQ(result.errors[4].line, 6u);
  EXPECT_EQ(result.errors[5].line, 7u);
  EXPECT_EQ(result.errors[6].line, 8u);
  EXPECT_EQ(result.errors[7].line, 9u);
}

TEST(BUParserTest, RecoversFromMixedLogicalErrorsInsideFunctionAndBlocks) {
  const auto result = parseZaraSource(R"(
function int f() {
  1 = 2;
  "hi" = 3;
  123();
  456[0];
  "a".b;
  {
    (x + y) = 9;
    this();
    "s"[1];
  }
  return 0;
}
)",
                                      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 8u);
  EXPECT_EQ(result.errors[0].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[1].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[2].message, "Expression is not callable.");
  EXPECT_EQ(result.errors[3].message, "Expression cannot be indexed.");
  EXPECT_EQ(result.errors[4].message, "Invalid target for member access '.'.");
  EXPECT_EQ(result.errors[5].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[6].message, "Expression is not callable.");
  EXPECT_EQ(result.errors[7].message, "Expression cannot be indexed.");
}

TEST(BUParserTest, RecoversAcrossValidStatementsAndControlFlow) {
  const auto result = parseZaraSource(R"(
1 = 2;
int ok = 10;
string greeting = "hello";
if (ok > 0) {
  "bad" = ok;
} else {
  this = greeting;
}
int sum = ok + 1;
123();
)",
                                      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 4u);
  EXPECT_EQ(result.errors[0].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[0].line, 2u);
  EXPECT_EQ(result.errors[1].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[1].line, 6u);
  EXPECT_EQ(result.errors[2].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[2].line, 8u);
  EXPECT_EQ(result.errors[3].message, "Expression is not callable.");
  EXPECT_EQ(result.errors[3].line, 11u);
}

TEST(BUParserTest, RecoversFromLogicalErrorsInVarInitializersAndReturns) {
  const auto result = parseZaraSource(R"(
int a = (1 = 2);
int b = ({1, 2} = 3);
int c = ({1, 2}.x);
int d = ({3, 4}[0]);
function int f() {
  return 1 = 2;
}
function int g() {
  return "nope" = 3;
}
)",
                                      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 6u);
  EXPECT_EQ(result.errors[0].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[1].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[2].message, "Invalid target for member access '.'.");
  EXPECT_EQ(result.errors[3].message, "Expression cannot be indexed.");
  EXPECT_EQ(result.errors[4].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[5].message, "Invalid assignment target.");
}

TEST(BUParserTest, RecoversFromMultipleSyntaxErrorsAcrossTopLevelConstructs) {
  const auto result = parseZaraSource(R"(
int x = ;
if () {
  y = 1;
}
for (int i = 0; i > 0) {
  i = i + 1;
}
function bad(int) {
}
function int good() {
  1 = 2;
}
)",
                                      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 7u);
  EXPECT_EQ(result.errors[0].message, "Expected expression.");
  EXPECT_EQ(result.errors[0].line, 2u);
  EXPECT_EQ(result.errors[1].message, "Expected expression.");
  EXPECT_EQ(result.errors[1].line, 3u);
  EXPECT_EQ(result.errors[2].message, "Expected expression.");
  EXPECT_EQ(result.errors[2].line, 5u);
  EXPECT_EQ(result.errors[3].message, "Expected ';' after loop condition.");
  EXPECT_EQ(result.errors[3].line, 6u);
  EXPECT_EQ(result.errors[4].message, "Expected expression.");
  EXPECT_EQ(result.errors[4].line, 8u);
  EXPECT_EQ(result.errors[5].message, "Expected parameter name.");
  EXPECT_EQ(result.errors[5].line, 9u);
  EXPECT_EQ(result.errors[6].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[6].line, 12u);
}

TEST(BUParserTest, RecoversFromErrorsWithoutTrailingSemicolonBeforeBrace) {
  const auto fnResult = parseZaraSource(
      "function int f() { int x = }\nfunction int g() { 1 = 2; }\n",
      ParserKind::BottomUp);
  EXPECT_TRUE(fnResult.lexSucceeded);
  EXPECT_EQ(fnResult.program, nullptr);
  ASSERT_EQ(fnResult.errors.size(), 2u);
  EXPECT_EQ(fnResult.errors[0].message, "Expected expression.");
  EXPECT_EQ(fnResult.errors[1].message, "Invalid assignment target.");

  const auto classResult = parseZaraSource(
      "class A { int x = }\nfunction int g() { 1 = 2; }\n",
      ParserKind::BottomUp);
  EXPECT_TRUE(classResult.lexSucceeded);
  EXPECT_EQ(classResult.program, nullptr);
  ASSERT_EQ(classResult.errors.size(), 2u);
  EXPECT_EQ(classResult.errors[0].message, "Expected expression.");
  EXPECT_EQ(classResult.errors[1].message, "Invalid assignment target.");

  const auto strayBraceResult =
      parseZaraSource("}\nfunction int g() { 1 = 2; }\n", ParserKind::BottomUp);
  EXPECT_TRUE(strayBraceResult.lexSucceeded);
  EXPECT_EQ(strayBraceResult.program, nullptr);
  ASSERT_EQ(strayBraceResult.errors.size(), 2u);
  EXPECT_EQ(strayBraceResult.errors[0].message, "Expected expression.");
  EXPECT_EQ(strayBraceResult.errors[1].message, "Invalid assignment target.");
}

TEST(BUParserTest, RecoversInsideClassBodiesWithMultipleErrors) {
  const auto result = parseZaraSource(R"(
class A {
  function int f() { 1 = 2; }
  int x = ;
  function int g() { "a" = 3; }
  int = 1;
}
)",
                                      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 4u);
  EXPECT_EQ(result.errors[0].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[1].message, "Expected expression.");
  EXPECT_EQ(result.errors[2].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[3].message, "Expected variable name.");
}

TEST(BUParserTest, RecoversWithAccurateLocationsAcrossMultilineComments) {
  const auto result = parseZaraSource(
      "/* leading comment\n"
      "   fake error: 1 = 2;\n"
      " */\n"
      "int /* mid */ x = /* before semi */ ;\n"
      "/* between errors\n"
      "   line 6 */\n"
      "1 /* bad assign */ = 2;\n"
      "/* tail */\n"
      "123();\n",
      ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 3u);
  EXPECT_EQ(result.errors[0].line, 4u);
  EXPECT_EQ(result.errors[0].column, 37u);
  EXPECT_EQ(result.errors[0].message, "Expected expression.");
  EXPECT_EQ(result.errors[1].line, 7u);
  EXPECT_EQ(result.errors[1].column, 20u);
  EXPECT_EQ(result.errors[1].message, "Invalid assignment target.");
  EXPECT_EQ(result.errors[2].line, 9u);
  EXPECT_EQ(result.errors[2].column, 4u);
  EXPECT_EQ(result.errors[2].message, "Expression is not callable.");
}

TEST(BUParserTest, ParsesTypeMismatchesSoSemanticAnalyzerReportsAllOfThem) {
  const auto parsed = parseZaraSource(R"(
function int main() {
  int x = "hello";
  string s = 42;
  float f = "nope";
  x = "again";
  s = 3.14;
  int sum = 1 + "two";
  if ("cond") {
    return "bad";
  }
  return 0;
}
)",
                                      ParserKind::BottomUp);
  ASSERT_TRUE(parsed.lexSucceeded);
  ASSERT_TRUE(parsed.errors.empty());
  ASSERT_NE(parsed.program, nullptr);

  zara::semantic::SemanticAnalyzer analyzer;
  testing::internal::CaptureStderr();
  analyzer.analyze(*parsed.program);
  (void)testing::internal::GetCapturedStderr();

  ASSERT_EQ(analyzer.errors().size(), 8u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Cannot initialize 'x' of type 'int' with value of type 'string'.");
  EXPECT_EQ(analyzer.errors()[1].message,
            "Cannot initialize 's' of type 'string' with value of type 'int'.");
  EXPECT_EQ(analyzer.errors()[2].message,
            "Cannot initialize 'f' of type 'float' with value of type 'string'.");
  EXPECT_EQ(analyzer.errors()[3].message,
            "Cannot assign 'string' to target of type 'int'.");
  EXPECT_EQ(analyzer.errors()[4].message,
            "Cannot assign 'float' to target of type 'string'.");
  EXPECT_EQ(analyzer.errors()[5].message,
            "Operator '+' requires numeric operands, got 'int' and 'string'.");
  EXPECT_EQ(analyzer.errors()[6].message,
            "If condition must be boolean or numeric, got 'string'.");
  EXPECT_EQ(analyzer.errors()[7].message,
            "Return type mismatch: expected 'int', got 'string'.");
}

TEST(BUParserTest, TrailingInvalidAssignmentWithoutSemicolonStillReportsError) {
  const auto result = parseZaraSource("1 = 2; 5 = 3", ParserKind::BottomUp);
  EXPECT_TRUE(result.lexSucceeded);
  EXPECT_EQ(result.program, nullptr);
  ASSERT_EQ(result.errors.size(), 2u);
  EXPECT_EQ(result.errors[0].line, 1u);
  EXPECT_EQ(result.errors[0].column, 3u);
  EXPECT_EQ(result.errors[0].message, "Invalid assignment target.");
  // With %define parse.lac full, Bison reports the missing ';' before reducing
  // the final assignment expression statement.
  EXPECT_EQ(result.errors[1].line, 1u);
  EXPECT_EQ(result.errors[1].column, 13u);
  EXPECT_EQ(result.errors[1].message, "Expected ';' after expression.");
}

} // namespace

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "BUParser.hpp"
#include "ParserTestHelpers.hpp"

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
  EXPECT_NE(missingExpression.errors[0].message.find("syntax error"),
            std::string::npos);
  EXPECT_FALSE(missingExpression.stderrOutput.empty());

  const auto missingClosingParenthesis = parseZaraSource(
      "if (x > 0 { x = 1; }", ParserKind::BottomUp);
  EXPECT_EQ(missingClosingParenthesis.program, nullptr);
  ASSERT_FALSE(missingClosingParenthesis.errors.empty());
  EXPECT_EQ(missingClosingParenthesis.errors[0].line, 1u);
  EXPECT_EQ(missingClosingParenthesis.errors[0].column, 11u);
  EXPECT_NE(missingClosingParenthesis.errors[0].message.find("unexpected"),
            std::string::npos)
      << missingClosingParenthesis.errors[0].message;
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

} // namespace

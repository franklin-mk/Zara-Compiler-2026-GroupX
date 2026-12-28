#ifndef PARSER_TEST_HELPERS_HPP
#define PARSER_TEST_HELPERS_HPP

#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <gtest/gtest.h>

#include "BUParser.hpp"
#include "Lexer.hpp"
#include "Parser/PrettyPrintor.hpp"
#include "TDParser.hpp"
#include "TestHelpers.hpp"

namespace zara_test {

enum class ParserKind {
  TopDown,
  BottomUp,
};

struct ParseTestOutcome {
  ProgramPtr program;
  std::vector<ParseError> errors;
  std::string prettyPrinted;
  std::string stderrOutput;
  bool lexSucceeded{false};
};

[[nodiscard]] inline ParseTestOutcome
parseZaraSource(std::string_view sourceCode, ParserKind parserKind) {
  ParseTestOutcome outcome;

  testing::internal::CaptureStderr();
  Lexer lexer(sourceCode);
  auto lexResult = lexer.lex();
  if (!lexResult.has_value()) {
    outcome.stderrOutput = testing::internal::GetCapturedStderr();
    outcome.lexSucceeded = false;
    return outcome;
  }
  outcome.lexSucceeded = true;

  if (parserKind == ParserKind::TopDown) {
    TDParser parser(lexResult->tokens, lexResult->symTable);
    outcome.program = parser.parse();
    outcome.errors = parser.errors();
  } else {
    BUParser parser(lexResult->tokens, lexResult->symTable);
    outcome.program = parser.parse();
    outcome.errors = parser.errors();
  }
  if (outcome.program) {
    PrettyPrintor prettyPrintor;
    outcome.prettyPrinted = prettyPrintor.format(*outcome.program);
  }
  outcome.stderrOutput = testing::internal::GetCapturedStderr();
  return outcome;
}

[[nodiscard]] inline ProgramPtr expectValidParse(std::string_view sourceCode) {
  auto topDownOutcome = parseZaraSource(sourceCode, ParserKind::TopDown);
  EXPECT_TRUE(topDownOutcome.lexSucceeded) << "Lexer failed on input:\n"
                                           << sourceCode;
  EXPECT_TRUE(topDownOutcome.errors.empty()) << "Unexpected parse errors:\n"
                                             << topDownOutcome.stderrOutput;
  EXPECT_TRUE(topDownOutcome.stderrOutput.empty())
      << "Unexpected stderr:\n"
      << topDownOutcome.stderrOutput;
  EXPECT_NE(topDownOutcome.program, nullptr) << "Expected non-null AST for:\n"
                                             << sourceCode;

  auto bottomUpOutcome = parseZaraSource(sourceCode, ParserKind::BottomUp);
  EXPECT_TRUE(bottomUpOutcome.lexSucceeded) << "Lexer failed on input:\n"
                                            << sourceCode;
  EXPECT_TRUE(bottomUpOutcome.errors.empty())
      << "Unexpected bottom-up parse errors:\n"
      << bottomUpOutcome.stderrOutput;
  EXPECT_TRUE(bottomUpOutcome.stderrOutput.empty())
      << "Unexpected bottom-up stderr:\n"
      << bottomUpOutcome.stderrOutput;
  EXPECT_NE(bottomUpOutcome.program, nullptr)
      << "Expected non-null bottom-up AST for:\n"
      << sourceCode;

  if (topDownOutcome.program && bottomUpOutcome.program) {
    EXPECT_EQ(topDownOutcome.prettyPrinted, bottomUpOutcome.prettyPrinted)
        << "Top-down and bottom-up ASTs differ for:\n"
        << sourceCode;
    EXPECT_EQ(topDownOutcome.program->line, bottomUpOutcome.program->line)
        << "Program line differs for:\n"
        << sourceCode;
    EXPECT_EQ(topDownOutcome.program->column, bottomUpOutcome.program->column)
        << "Program column differs for:\n"
        << sourceCode;
  }

  return std::move(topDownOutcome.program);
}

inline std::vector<ParseError> expectInvalidParse(std::string_view sourceCode) {
  auto topDownOutcome = parseZaraSource(sourceCode, ParserKind::TopDown);
  EXPECT_TRUE(topDownOutcome.lexSucceeded) << "Lexer failed unexpectedly on:\n"
                                           << sourceCode;
  EXPECT_EQ(topDownOutcome.program, nullptr)
      << "Expected parser to reject invalid input:\n"
      << sourceCode;
  EXPECT_FALSE(topDownOutcome.stderrOutput.empty())
      << "Expected diagnostic output on stderr for:\n"
      << sourceCode;

  auto bottomUpOutcome = parseZaraSource(sourceCode, ParserKind::BottomUp);
  EXPECT_TRUE(bottomUpOutcome.lexSucceeded) << "Lexer failed unexpectedly on:\n"
                                            << sourceCode;
  EXPECT_EQ(bottomUpOutcome.program, nullptr)
      << "Expected bottom-up parser to reject invalid input:\n"
      << sourceCode;
  EXPECT_GE(bottomUpOutcome.errors.size(), 1u)
      << "Expected at least one bottom-up parse error for:\n"
      << sourceCode;
  EXPECT_FALSE(bottomUpOutcome.stderrOutput.empty())
      << "Expected bottom-up diagnostic output on stderr for:\n"
      << sourceCode;

  return topDownOutcome.errors;
}

[[nodiscard]] inline std::string
expressionToSExpression(const zara::ast::Expr &expression);

namespace detail {

struct ExprSExprVisitor {
  [[nodiscard]] std::string
  operator()(const zara::ast::LiteralExpr &literalExpr) const {
    if (literalExpr.kind == zara::ast::LiteralKind::STRING) {
      return "\"" + literalExpr.value + "\"";
    }
    return literalExpr.value;
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::IdentifierExpr &identifierExpr) const {
    return identifierExpr.name;
  }

  [[nodiscard]] std::string operator()(const zara::ast::ThisExpr &) const {
    return "this";
  }

  [[nodiscard]] std::string operator()(const zara::ast::SuperExpr &) const {
    return "super";
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::UnaryExpr &unaryExpr) const {
    return "(" +
           std::string(zara::ast::operatorToString(unaryExpr.operatorType)) +
           " " + expressionToSExpression(*unaryExpr.operand) + ")";
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::BinaryExpr &binaryExpr) const {
    return "(" +
           std::string(zara::ast::operatorToString(binaryExpr.operatorType)) +
           " " + expressionToSExpression(*binaryExpr.left) + " " +
           expressionToSExpression(*binaryExpr.right) + ")";
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::AssignExpr &assignExpr) const {
    return "(= " + expressionToSExpression(*assignExpr.target) + " " +
           expressionToSExpression(*assignExpr.value) + ")";
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::CallExpr &callExpr) const {
    std::ostringstream formattedStream;
    formattedStream << "(call " << expressionToSExpression(*callExpr.callee);
    for (const auto &argument : callExpr.arguments) {
      formattedStream << " " << expressionToSExpression(*argument);
    }
    formattedStream << ")";
    return formattedStream.str();
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::MemberAccessExpr &memberAccessExpr) const {
    return "(. " + expressionToSExpression(*memberAccessExpr.object) + " " +
           memberAccessExpr.member + ")";
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::IndexExpr &indexExpr) const {
    return "([ " + expressionToSExpression(*indexExpr.array) + " " +
           expressionToSExpression(*indexExpr.index) + ")";
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::NewExpr &newExpr) const {
    std::ostringstream formattedStream;
    if (newExpr.isArrayAllocation) {
      formattedStream << "(new[] " << newExpr.typeName << " "
                      << expressionToSExpression(*newExpr.arraySize) << ")";
    } else {
      formattedStream << "(new " << newExpr.typeName;
      for (const auto &argument : newExpr.arguments) {
        formattedStream << " " << expressionToSExpression(*argument);
      }
      formattedStream << ")";
    }
    return formattedStream.str();
  }

  [[nodiscard]] std::string
  operator()(const zara::ast::InitializerListExpr &initializerListExpr) const {
    std::ostringstream formattedStream;
    formattedStream << "(list";
    for (const auto &element : initializerListExpr.elements) {
      formattedStream << " " << expressionToSExpression(*element);
    }
    formattedStream << ")";
    return formattedStream.str();
  }
};

} // namespace detail

[[nodiscard]] inline std::string
expressionToSExpression(const zara::ast::Expr &expression) {
  return std::visit(detail::ExprSExprVisitor{}, expression.node);
}

[[nodiscard]] inline std::string
parseSingleExpressionSExpr(std::string_view expressionCode) {
  const std::string programSource = std::string(expressionCode) + ";";
  ProgramPtr parsedProgram = expectValidParse(programSource);
  if (!parsedProgram) {
    return "";
  }
  EXPECT_EQ(parsedProgram->statements.size(), 1u);
  if (parsedProgram->statements.empty()) {
    return "";
  }
  const auto *expressionStatement =
      std::get_if<zara::ast::ExprStmt>(&parsedProgram->statements[0]->node);
  EXPECT_NE(expressionStatement, nullptr);
  if (!expressionStatement || !expressionStatement->expression) {
    return "";
  }
  return expressionToSExpression(*expressionStatement->expression);
}

inline std::vector<ParseError>
expectInvalidParse(std::string_view sourceCode, std::string_view errorMessage) {
  auto topDownOutcome = parseZaraSource(sourceCode, ParserKind::TopDown);
  EXPECT_TRUE(topDownOutcome.lexSucceeded) << "Lexer failed unexpectedly on:\n"
                                           << sourceCode;
  EXPECT_EQ(topDownOutcome.program, nullptr)
      << "Expected parser to reject invalid input:\n"
      << sourceCode;
  EXPECT_FALSE(topDownOutcome.stderrOutput.empty())
      << "Expected diagnostic output on stderr for:\n"
      << sourceCode;
  EXPECT_EQ(stripAnsiColorCodes(topDownOutcome.stderrOutput), errorMessage);

  auto bottomUpOutcome = parseZaraSource(sourceCode, ParserKind::BottomUp);
  EXPECT_TRUE(bottomUpOutcome.lexSucceeded) << "Lexer failed unexpectedly on:\n"
                                            << sourceCode;
  EXPECT_EQ(bottomUpOutcome.program, nullptr)
      << "Expected bottom-up parser to reject invalid input:\n"
      << sourceCode;
  EXPECT_GE(bottomUpOutcome.errors.size(), 1u)
      << "Expected at least one bottom-up parse error for:\n"
      << sourceCode;
  EXPECT_FALSE(bottomUpOutcome.stderrOutput.empty())
      << "Expected bottom-up diagnostic output on stderr for:\n"
      << sourceCode;
  EXPECT_EQ(stripAnsiColorCodes(bottomUpOutcome.stderrOutput), errorMessage);

  return topDownOutcome.errors;
}
} // namespace zara_test

#endif // PARSER_TEST_HELPERS_HPP

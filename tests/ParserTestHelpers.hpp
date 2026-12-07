#ifndef PARSER_TEST_HELPERS_HPP
#define PARSER_TEST_HELPERS_HPP

#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <gtest/gtest.h>

#include "Lexer.hpp"
#include "TDParser.hpp"

namespace zara_test {

struct ParseTestOutcome {
  ProgramPtr program;
  std::vector<ParseError> errors;
  std::string stderrOutput;
  bool lexSucceeded{false};
};

[[nodiscard]] inline ParseTestOutcome
parseZaraSource(std::string_view sourceCode) {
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

  TDParser parser(lexResult->tokens, lexResult->symTable);
  outcome.program = parser.parse();
  outcome.errors = parser.errors();
  outcome.stderrOutput = testing::internal::GetCapturedStderr();
  return outcome;
}

[[nodiscard]] inline ProgramPtr expectValidParse(std::string_view sourceCode) {
  auto outcome = parseZaraSource(sourceCode);
  EXPECT_TRUE(outcome.lexSucceeded) << "Lexer failed on input:\n" << sourceCode;
  EXPECT_TRUE(outcome.errors.empty()) << "Unexpected parse errors:\n"
                                      << outcome.stderrOutput;
  EXPECT_TRUE(outcome.stderrOutput.empty())
      << "Unexpected stderr:\n"
      << outcome.stderrOutput;
  EXPECT_NE(outcome.program, nullptr) << "Expected non-null AST for:\n"
                                      << sourceCode;
  return std::move(outcome.program);
}

inline std::vector<ParseError> expectInvalidParse(
    std::string_view sourceCode, size_t minimumExpectedErrors = 1) {
  auto outcome = parseZaraSource(sourceCode);
  EXPECT_TRUE(outcome.lexSucceeded) << "Lexer failed unexpectedly on:\n"
                                      << sourceCode;
  EXPECT_EQ(outcome.program, nullptr)
      << "Expected parser to reject invalid input:\n"
      << sourceCode;
  EXPECT_GE(outcome.errors.size(), minimumExpectedErrors)
      << "Expected at least " << minimumExpectedErrors
      << " parse error(s) for:\n"
      << sourceCode;
  EXPECT_FALSE(outcome.stderrOutput.empty())
      << "Expected diagnostic output on stderr for:\n"
      << sourceCode;
  return outcome.errors;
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

  [[nodiscard]] std::string
  operator()(const zara::ast::UnaryExpr &unaryExpr) const {
    return "(" + std::string(zara::ast::operatorToString(unaryExpr.operatorType)) +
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

} // namespace zara_test

#endif // PARSER_TEST_HELPERS_HPP

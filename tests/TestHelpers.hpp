#ifndef ZARA_TEST_HELPERS_HPP
#define ZARA_TEST_HELPERS_HPP

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "LexemeToSymbolTable.hpp"
#include "Lexer.hpp"

namespace zara_test {

struct ExpectedToken {
  TokenType type;
  std::string lexeme{};
};

struct ExpectedTokenLocation {
  TokenType type;
  std::string lexeme{};
  size_t line;
  size_t column;
};

inline bool storesLexemeInSymbolTable(TokenType type) {
  return std::ranges::find(LST::shouldAddLexemesToSymbolTable.begin(),
                           LST::shouldAddLexemesToSymbolTable.end(),
                           type) != LST::shouldAddLexemesToSymbolTable.end();
}

inline void expectLexResult(std::string_view input,
                            const std::vector<ExpectedToken> &expected) {
  testing::internal::CaptureStderr();
  Lexer lexer(input);
  const auto result = lexer.lex();
  const std::string stderrOutput = testing::internal::GetCapturedStderr();

  EXPECT_TRUE(stderrOutput.empty()) << "Unexpected stderr:\n" << stderrOutput;
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(result->tokens.size(), expected.size());

  for (size_t i = 0; i < expected.size(); ++i) {
    SCOPED_TRACE("Token index " + std::to_string(i));
    const Token &tok = result->tokens[i];
    EXPECT_EQ(tok.type, expected[i].type);

    if (storesLexemeInSymbolTable(tok.type)) {
      ASSERT_TRUE(tok.index.has_value());
      EXPECT_EQ(result->symTable[*tok.index], expected[i].lexeme);
    } else {
      EXPECT_FALSE(tok.index.has_value());
    }
  }
}

inline void expectLexLocations(
    std::string_view input,
    const std::vector<ExpectedTokenLocation> &expected) {
  testing::internal::CaptureStderr();
  Lexer lexer(input);
  const auto result = lexer.lex();
  const std::string stderrOutput = testing::internal::GetCapturedStderr();

  EXPECT_TRUE(stderrOutput.empty()) << "Unexpected stderr:\n" << stderrOutput;
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(result->tokens.size(), expected.size());

  for (size_t i = 0; i < expected.size(); ++i) {
    SCOPED_TRACE("Token index " + std::to_string(i));
    const Token &tok = result->tokens[i];
    EXPECT_EQ(tok.type, expected[i].type);
    EXPECT_EQ(tok.line, expected[i].line);
    EXPECT_EQ(tok.column, expected[i].column);

    if (storesLexemeInSymbolTable(tok.type)) {
      ASSERT_TRUE(tok.index.has_value());
      EXPECT_EQ(result->symTable[*tok.index], expected[i].lexeme);
    } else {
      EXPECT_FALSE(tok.index.has_value());
    }
  }
}

inline void expectLexError(std::string_view input,
                           std::string_view expectedStderr) {
  testing::internal::CaptureStderr();
  Lexer lexer(input);
  const auto result = lexer.lex();
  const std::string stderrOutput = testing::internal::GetCapturedStderr();

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(stderrOutput, expectedStderr);
}

} // namespace zara_test

#endif // ZARA_TEST_HELPERS_HPP

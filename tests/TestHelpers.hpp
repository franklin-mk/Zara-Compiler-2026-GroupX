#ifndef TEST_HELPERS_HPP
#define TEST_HELPERS_HPP

#include <cstddef>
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

namespace detail {

template <typename ExpectedT>
inline void verifyLexTokens(std::string_view input,
                            const std::vector<ExpectedT> &expected,
                            bool checkLocations) {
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

    if constexpr (requires { expected[i].line; expected[i].column; }) {
      if (checkLocations) {
        EXPECT_EQ(tok.line, expected[i].line);
        EXPECT_EQ(tok.column, expected[i].column);
      }
    }

    if (LST::storesLexemeInSymbolTable(tok.type)) {
      ASSERT_TRUE(tok.index.has_value());
      EXPECT_EQ(result->symTable[*tok.index], expected[i].lexeme);
    } else {
      EXPECT_FALSE(tok.index.has_value());
    }
  }
}

} // namespace detail

inline void expectLexResult(std::string_view input,
                            const std::vector<ExpectedToken> &expected) {
  detail::verifyLexTokens(input, expected, false);
}

inline void expectLexLocations(
    std::string_view input,
    const std::vector<ExpectedTokenLocation> &expected) {
  detail::verifyLexTokens(input, expected, true);
}

[[nodiscard]] inline std::string stripAnsiColorCodes(std::string_view rawText) {
  std::string cleanedText;
  cleanedText.reserve(rawText.size());
  for (size_t charIndex = 0; charIndex < rawText.size(); ++charIndex) {
    if (rawText[charIndex] == '\033' && charIndex + 1 < rawText.size() &&
        rawText[charIndex + 1] == '[') {
      const size_t sequenceEndIndex = rawText.find('m', charIndex + 2);
      if (sequenceEndIndex != std::string_view::npos) {
        charIndex = sequenceEndIndex;
        continue;
      }
    }
    cleanedText += rawText[charIndex];
  }
  return cleanedText;
}

inline void expectLexError(std::string_view input,
                           std::string_view expectedStderr) {
  testing::internal::CaptureStderr();
  Lexer lexer(input);
  const auto result = lexer.lex();
  const std::string stderrOutput = testing::internal::GetCapturedStderr();

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(stripAnsiColorCodes(stderrOutput), expectedStderr);
}

} // namespace zara_test

#endif // TEST_HELPERS_HPP

// This file is inappropriately named but oh well
// It serves as the test for symbol table and the hand written lexer

#include <string>

#include <gtest/gtest.h>

#include "LexemeToSymbolTable.hpp"
#include "Lexer.hpp"

bool operator==(LexerResult gottenResult,
                std::vector<std::pair<TokenType, std::string>> expectedResult) {
  if (gottenResult.tokens.size() != expectedResult.size()) {
    return false;
  }
  for (size_t i = 0; i < expectedResult.size(); i++) {
    if (gottenResult.tokens[i].type != expectedResult[i].first) {
      return false;
    }
    if (auto iter =
            std::ranges::find(LST::shouldAddLexemesToSymbolTable.begin(),
                              LST::shouldAddLexemesToSymbolTable.end(),
                              gottenResult.tokens[i].type);
        iter != LST::shouldAddLexemesToSymbolTable.end()) {
      if (gottenResult.tokens[i].index == std::nullopt) {
        return false;
      }
      auto index = gottenResult.tokens[i].index.value();
      std::string storedString = gottenResult.symTable[index];
      if (storedString != expectedResult[i].second) {
        return false;
      }
    }
  }
  return true;
}

TEST(SYMBOLTABLETEST, RecognizesIntegerLiterals) {
  const std::string input = "2144;214151";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_TRUE(result.has_value());
  const std::vector<std::pair<TokenType, std::string>> expectedResult = {
      {TokenType::INTEGERLIT, "2144"},
      {TokenType::SEMICOLON, ""},
      {TokenType::INTEGERLIT, "214151"},
      {TokenType::ENDOFFILE, ""}};
  ASSERT_EQ(result.value(), expectedResult);
}

TEST(SYMBOLTABLETEST, RecognizesFloatLiterals) {
  const std::string input = "213.421; 215135.12";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_TRUE(result.has_value());
  const std::vector<std::pair<TokenType, std::string>> expectedResult = {
      {TokenType::FLOATLIT, "213.421"},
      {TokenType::SEMICOLON, ""},
      {TokenType::FLOATLIT, "215135.12"},
      {TokenType::ENDOFFILE, ""},
  };
  ASSERT_EQ(result.value(), expectedResult);
}

TEST(SYMBOLTABLETEST, RecognizesIdentifiers) {
  const std::string input = "a b c;";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_TRUE(result.has_value());
  const std::vector<std::pair<TokenType, std::string>> expectedResult = {
      {TokenType::IDENTIFIER, "a"},
      {TokenType::IDENTIFIER, "b"},
      {TokenType::IDENTIFIER, "c"},
      {TokenType::SEMICOLON, ""},
      {TokenType::ENDOFFILE, ""}};
  ASSERT_EQ(result.value(), expectedResult);
}

TEST(SYMBOLTABLETEST, RecognizesStringLiterals) {
  const std::string input = R"(
  string haha = "this is my custom \\string";
  )";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_TRUE(result.has_value());
  const std::vector<std::pair<TokenType, std::string>> expectedResult = {
      {TokenType::STRINGKW, ""},
      {TokenType::IDENTIFIER, "haha"},
      {TokenType::ASSIGNMENT, ""},
      {TokenType::STRINGLIT, "this is my custom \\string"},
      {TokenType::SEMICOLON, ""},
      {TokenType::ENDOFFILE, ""}};
  ASSERT_EQ(result.value(), expectedResult);
}

TEST(SYMBOLTABLETEST, HandlesUnterminatedStringsCorrectly) {
  const std::string input = R"(
  "this is my custom string
  )";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_FALSE(result.has_value());
}

TEST(SYMBOLTABLETEST, HandlesExtraneousDotsOnFloats) {
  const std::string input = R"(
  213.21451.2145
  )";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_FALSE(result.has_value());
}

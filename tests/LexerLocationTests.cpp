#include <string>

#include <gtest/gtest.h>

#include "TestHelpers.hpp"

using zara_test::ExpectedTokenLocation;
using zara_test::expectLexLocations;

TEST(LexerLocationTest, TracksSingleLineColumnsAccurately) {
  expectLexLocations("int x == 42;",
                     {
                         {TokenType::INTEGERKW, "", 1, 1},
                         {TokenType::IDENTIFIER, "x", 1, 5},
                         {TokenType::EQUALITY, "", 1, 7},
                         {TokenType::INTEGERLIT, "42", 1, 10},
                         {TokenType::SEMICOLON, "", 1, 12},
                         {TokenType::ENDOFFILE, "", 1, 13},
                     });
}

TEST(LexerLocationTest, TracksMultiLineAndBlankLines) {
  const std::string input = "int a = 1;\n\n   float b = 2.5;\n";
  expectLexLocations(input,
                     {
                         {TokenType::INTEGERKW, "", 1, 1},
                         {TokenType::IDENTIFIER, "a", 1, 5},
                         {TokenType::ASSIGNMENT, "", 1, 7},
                         {TokenType::INTEGERLIT, "1", 1, 9},
                         {TokenType::SEMICOLON, "", 1, 10},
                         {TokenType::FLOATKW, "", 3, 4},
                         {TokenType::IDENTIFIER, "b", 3, 10},
                         {TokenType::ASSIGNMENT, "", 3, 12},
                         {TokenType::FLOATLIT, "2.5", 3, 14},
                         {TokenType::SEMICOLON, "", 3, 17},
                         {TokenType::ENDOFFILE, "", 4, 1},
                     });
}

TEST(LexerLocationTest, TracksTabsAndCrlfLineEndings) {
  const std::string input = "\tint a;\r\n\t\tfloat b;";
  expectLexLocations(input,
                     {
                         {TokenType::INTEGERKW, "", 1, 2},
                         {TokenType::IDENTIFIER, "a", 1, 6},
                         {TokenType::SEMICOLON, "", 1, 7},
                         {TokenType::FLOATKW, "", 2, 3},
                         {TokenType::IDENTIFIER, "b", 2, 9},
                         {TokenType::SEMICOLON, "", 2, 10},
                         {TokenType::ENDOFFILE, "", 2, 11},
                     });
}

TEST(LexerLocationTest, TracksPositionsAcrossComments) {
  const std::string input =
      "// first line comment\n"
      "int a = 1; // trailing comment\n"
      "  float b = 2.5;";
  expectLexLocations(input,
                     {
                         {TokenType::INTEGERKW, "", 2, 1},
                         {TokenType::IDENTIFIER, "a", 2, 5},
                         {TokenType::ASSIGNMENT, "", 2, 7},
                         {TokenType::INTEGERLIT, "1", 2, 9},
                         {TokenType::SEMICOLON, "", 2, 10},
                         {TokenType::FLOATKW, "", 3, 3},
                         {TokenType::IDENTIFIER, "b", 3, 9},
                         {TokenType::ASSIGNMENT, "", 3, 11},
                         {TokenType::FLOATLIT, "2.5", 3, 13},
                         {TokenType::SEMICOLON, "", 3, 16},
                         {TokenType::ENDOFFILE, "", 3, 17},
                     });
}

TEST(LexerLocationTest, TracksPositionsAcrossMultilineComments) {
  const std::string input =
      "/* line 1\n"
      "   line 2 * still comment\r\n"
      "   end */ int /* mid */ x = 42;/* trailing */";
  expectLexLocations(input,
                     {
                         {TokenType::INTEGERKW, "", 3, 11},
                         {TokenType::IDENTIFIER, "x", 3, 25},
                         {TokenType::ASSIGNMENT, "", 3, 27},
                         {TokenType::INTEGERLIT, "42", 3, 29},
                         {TokenType::SEMICOLON, "", 3, 31},
                         {TokenType::ENDOFFILE, "", 3, 46},
                     });
}

TEST(LexerLocationTest, TracksStringOpeningPositionAndFollowingTokens) {
  // String starts at 1:12, contains 2-char escape sequences \" and \n, ends at 1:20,
  // so ';' begins at 1:21.
  const std::string input = R"(string s = "a\"b\nc";)";
  expectLexLocations(input,
                     {
                         {TokenType::STRINGKW, "", 1, 1},
                         {TokenType::IDENTIFIER, "s", 1, 8},
                         {TokenType::ASSIGNMENT, "", 1, 10},
                         {TokenType::STRINGLIT, "a\"b\nc", 1, 12},
                         {TokenType::SEMICOLON, "", 1, 21},
                         {TokenType::ENDOFFILE, "", 1, 22},
                     });
}

TEST(LexerLocationTest, TracksEmptyStringAndMultiLineStringSequence) {
  const std::string input = "  \"\"\n    \"abc\" ;";
  expectLexLocations(input,
                     {
                         {TokenType::STRINGLIT, "", 1, 3},
                         {TokenType::STRINGLIT, "abc", 2, 5},
                         {TokenType::SEMICOLON, "", 2, 11},
                         {TokenType::ENDOFFILE, "", 2, 12},
                     });
}

TEST(LexerLocationTest, TracksEndOfFileLocation) {
  expectLexLocations("", {{TokenType::ENDOFFILE, "", 1, 1}});
  expectLexLocations("a", {
                              {TokenType::IDENTIFIER, "a", 1, 1},
                              {TokenType::ENDOFFILE, "", 1, 2},
                          });
  expectLexLocations("a\n", {
                                {TokenType::IDENTIFIER, "a", 1, 1},
                                {TokenType::ENDOFFILE, "", 2, 1},
                            });
}

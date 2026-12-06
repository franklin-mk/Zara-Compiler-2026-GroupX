#include <string>

#include <gtest/gtest.h>

#include "TestHelpers.hpp"

using zara_test::ExpectedTokenLocation;
using zara_test::expectLexLocations;

TEST(LexerLocationTest, TracksSingleLineColumnsAccurately) {
  expectLexLocations("int x == 42;", {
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
  expectLexLocations(input, {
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
  expectLexLocations(input, {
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
  const std::string input = "// first line comment\n"
                            "int a = 1; // trailing comment\n"
                            "  float b = 2.5;";
  expectLexLocations(input, {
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

TEST(LexerLocationTest, TracksStringOpeningPositionAndFollowingTokens) {
  // String starts at 1:12, contains 2-char escape sequences \" and \n, ends at
  // 1:20, so ';' begins at 1:21.
  const std::string input = R"(string s = "a\"b\nc";)";
  expectLexLocations(input, {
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
  expectLexLocations(input, {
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

TEST(LexerLocationTest, MultilineCommentsDoNotBreakLocationDetection) {
  const std::string input = R"(
  /*
   this is just something
   */  string str = "jdsadksa";
  )";
  const std::vector<ExpectedTokenLocation> expected = {
      {TokenType::STRINGKW, "", 4, 8},
      {TokenType::IDENTIFIER, "str", 4, 15},
      {TokenType::ASSIGNMENT, "", 4, 19},
      {TokenType::STRINGLIT, "jdsadksa", 4, 21},
      {TokenType::SEMICOLON, "", 4, 31},
      {TokenType::ENDOFFILE, "", 5, 3},
  };
  expectLexLocations(input, expected);
}

TEST(LexerLocationTest, TracksColumnsAroundInlineMultilineComments) {
  const std::string input = "int/*123*/x =/*ab*/5;";
  expectLexLocations(input, {
                                {TokenType::INTEGERKW, "", 1, 1},
                                {TokenType::IDENTIFIER, "x", 1, 11},
                                {TokenType::ASSIGNMENT, "", 1, 13},
                                {TokenType::INTEGERLIT, "5", 1, 20},
                                {TokenType::SEMICOLON, "", 1, 21},
                                {TokenType::ENDOFFILE, "", 1, 22},
                            });
}

TEST(LexerLocationTest, TracksLocationsAcrossNestedMultilineCommentsAndCrlf) {
  const std::string input = "int a;\r\n"
                            "/* outer\r\n"
                            "\t/* inner\r\n"
                            "   */ still comment\r\n"
                            "*/  float b = 1.5;";
  expectLexLocations(input, {
                                {TokenType::INTEGERKW, "", 1, 1},
                                {TokenType::IDENTIFIER, "a", 1, 5},
                                {TokenType::SEMICOLON, "", 1, 6},
                                {TokenType::FLOATKW, "", 5, 5},
                                {TokenType::IDENTIFIER, "b", 5, 11},
                                {TokenType::ASSIGNMENT, "", 5, 13},
                                {TokenType::FLOATLIT, "1.5", 5, 15},
                                {TokenType::SEMICOLON, "", 5, 18},
                                {TokenType::ENDOFFILE, "", 5, 19},
                            });
}

TEST(LexerLocationTest, TracksEofLocationAfterMultilineCommentOnly) {
  expectLexLocations("/* line1\nline2 */", {{TokenType::ENDOFFILE, "", 2, 9}});
  expectLexLocations("/* line1\nline2 */\n", {{TokenType::ENDOFFILE, "", 3, 1}});
}

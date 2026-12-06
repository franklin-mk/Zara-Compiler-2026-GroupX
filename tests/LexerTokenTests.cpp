#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "TestHelpers.hpp"

using zara_test::ExpectedToken;
using zara_test::expectLexResult;

TEST(LexerTokenTest, HandlesEmptyInput) {
  expectLexResult("", {{TokenType::ENDOFFILE}});
}

TEST(LexerTokenTest, HandlesWhitespaceOnlyInput) {
  expectLexResult("   \t\r\n  \n\t ", {{TokenType::ENDOFFILE}});
}

TEST(LexerTokenTest, RecognizesAllKeywords) {
  const std::string input =
      "string float int array stack if else do while for function return class "
      "new extends this";
  expectLexResult(input, {
                             {TokenType::STRINGKW},
                             {TokenType::FLOATKW},
                             {TokenType::INTEGERKW},
                             {TokenType::ARRAYKW},
                             {TokenType::STACKKW},
                             {TokenType::IF},
                             {TokenType::ELSE},
                             {TokenType::DO},
                             {TokenType::WHILE},
                             {TokenType::FOR},
                             {TokenType::FUNCTION},
                             {TokenType::RETURN},
                             {TokenType::CLASS},
                             {TokenType::NEW},
                             {TokenType::EXTENDS},
                             {TokenType::THIS},
                             {TokenType::ENDOFFILE},
                         });
}

TEST(LexerTokenTest, DistinguishesIdentifiersFromKeywordsAndPrefixes) {
  const std::string input =
      "integer string_1 ifElse for_loop _if _123 Int STRING className "
      "thisValue newItem returnVal";
  expectLexResult(input, {
                             {TokenType::IDENTIFIER, "integer"},
                             {TokenType::IDENTIFIER, "string_1"},
                             {TokenType::IDENTIFIER, "ifElse"},
                             {TokenType::IDENTIFIER, "for_loop"},
                             {TokenType::IDENTIFIER, "_if"},
                             {TokenType::IDENTIFIER, "_123"},
                             {TokenType::IDENTIFIER, "Int"},
                             {TokenType::IDENTIFIER, "STRING"},
                             {TokenType::IDENTIFIER, "className"},
                             {TokenType::IDENTIFIER, "thisValue"},
                             {TokenType::IDENTIFIER, "newItem"},
                             {TokenType::IDENTIFIER, "returnVal"},
                             {TokenType::ENDOFFILE},
                         });
}

TEST(LexerTokenTest, RecognizesAllOperatorsAndDelimiters) {
  const std::string input = "= == * / - + > ; , . ( ) { } [ ]";
  expectLexResult(input, {
                             {TokenType::ASSIGNMENT},
                             {TokenType::EQUALITY},
                             {TokenType::MULTIPLICATION},
                             {TokenType::DIVISION},
                             {TokenType::SUBTRACTION},
                             {TokenType::ADDITION},
                             {TokenType::GREATERTHAN},
                             {TokenType::SEMICOLON},
                             {TokenType::COMMA},
                             {TokenType::DOT},
                             {TokenType::LEFTPAREN},
                             {TokenType::RIGHTPAREN},
                             {TokenType::LEFTBRACE},
                             {TokenType::RIGHTBRACE},
                             {TokenType::LEFTBRACKET},
                             {TokenType::RIGHTBRACKET},
                             {TokenType::ENDOFFILE},
                         });
}

TEST(LexerTokenTest, TokenizesAdjacentOperatorsAndGreedyEquality) {
  expectLexResult("===", {
                             {TokenType::EQUALITY},
                             {TokenType::ASSIGNMENT},
                             {TokenType::ENDOFFILE},
                         });

  expectLexResult("====", {
                              {TokenType::EQUALITY},
                              {TokenType::EQUALITY},
                              {TokenType::ENDOFFILE},
                          });

  expectLexResult("arr[0].val=(a+b*c-d/e)>10;",
                  {
                      {TokenType::IDENTIFIER, "arr"},
                      {TokenType::LEFTBRACKET},
                      {TokenType::INTEGERLIT, "0"},
                      {TokenType::RIGHTBRACKET},
                      {TokenType::DOT},
                      {TokenType::IDENTIFIER, "val"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::LEFTPAREN},
                      {TokenType::IDENTIFIER, "a"},
                      {TokenType::ADDITION},
                      {TokenType::IDENTIFIER, "b"},
                      {TokenType::MULTIPLICATION},
                      {TokenType::IDENTIFIER, "c"},
                      {TokenType::SUBTRACTION},
                      {TokenType::IDENTIFIER, "d"},
                      {TokenType::DIVISION},
                      {TokenType::IDENTIFIER, "e"},
                      {TokenType::RIGHTPAREN},
                      {TokenType::GREATERTHAN},
                      {TokenType::INTEGERLIT, "10"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });
}

TEST(LexerTokenTest, RecognizesIntegerLiterals) {
  expectLexResult("0 7 2144;214151 0042", {
                                              {TokenType::INTEGERLIT, "0"},
                                              {TokenType::INTEGERLIT, "7"},
                                              {TokenType::INTEGERLIT, "2144"},
                                              {TokenType::SEMICOLON},
                                              {TokenType::INTEGERLIT, "214151"},
                                              {TokenType::INTEGERLIT, "0042"},
                                              {TokenType::ENDOFFILE},
                                          });
}

TEST(LexerTokenTest, RecognizesFloatLiteralsAndDotBoundaries) {
  expectLexResult("0.0 213.421; 215135.12 123. .5",
                  {
                      {TokenType::FLOATLIT, "0.0"},
                      {TokenType::FLOATLIT, "213.421"},
                      {TokenType::SEMICOLON},
                      {TokenType::FLOATLIT, "215135.12"},
                      {TokenType::INTEGERLIT, "123"},
                      {TokenType::DOT},
                      {TokenType::DOT},
                      {TokenType::INTEGERLIT, "5"},
                      {TokenType::ENDOFFILE},
                  });
}

TEST(LexerTokenTest, RecognizesStringLiteralsAndValidEscapes) {
  const std::string input =
      R"(string empty = ""; string escaped = "a\"b\\c\nd\te\rf // not comment";)";
  expectLexResult(input,
                  {
                      {TokenType::STRINGKW},
                      {TokenType::IDENTIFIER, "empty"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::STRINGLIT, ""},
                      {TokenType::SEMICOLON},
                      {TokenType::STRINGKW},
                      {TokenType::IDENTIFIER, "escaped"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::STRINGLIT,
                       "a\"b\\c\nd\te\rf // not comment"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });
}

TEST(LexerTokenTest, RecognizesAdjacentStringsWithoutSpaces) {
  expectLexResult(R"("first""second")", {
                                            {TokenType::STRINGLIT, "first"},
                                            {TokenType::STRINGLIT, "second"},
                                            {TokenType::ENDOFFILE},
                                        });
}

TEST(LexerTokenTest, DeduplicatesLiteralsAndIdentifiersInSymbolTable) {
  const std::string input =
      R"(int x = 42; x = 42 + x; float f = 3.5; f = 3.5; string s = "hi"; string t = "hi";)";
  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_TRUE(result.has_value());

  const auto &tokens = result->tokens;
  ASSERT_EQ(tokens.size(), 31u);

  // Identifier 'x' appears at indices 1, 5, 9
  ASSERT_TRUE(tokens[1].index.has_value());
  EXPECT_EQ(tokens[1].index, tokens[5].index);
  EXPECT_EQ(tokens[1].index, tokens[9].index);
  EXPECT_EQ(result->symTable[*tokens[1].index], "x");

  // Integer '42' appears at indices 3, 7
  ASSERT_TRUE(tokens[3].index.has_value());
  EXPECT_EQ(tokens[3].index, tokens[7].index);
  EXPECT_EQ(result->symTable[*tokens[3].index], "42");

  // Float '3.5' appears at indices 14, 18
  ASSERT_TRUE(tokens[14].index.has_value());
  EXPECT_EQ(tokens[14].index, tokens[18].index);
  EXPECT_EQ(result->symTable[*tokens[14].index], "3.5");

  // String "hi" appears at indices 23 and 28
  ASSERT_EQ(tokens[23].type, TokenType::STRINGLIT);
  ASSERT_EQ(tokens[28].type, TokenType::STRINGLIT);
  ASSERT_TRUE(tokens[23].index.has_value());
  EXPECT_EQ(tokens[23].index, tokens[28].index);
  EXPECT_EQ(result->symTable[*tokens[23].index], "hi");
}

TEST(LexerTokenTest, SkipsSingleLineCommentsIncludingAtEof) {
  const std::string input =
      "// leading comment with \"quotes\" and @#$%\n"
      "int a = 1; // trailing comment\n"
      "// comment at eof without newline";
  expectLexResult(input, {
                             {TokenType::INTEGERKW},
                             {TokenType::IDENTIFIER, "a"},
                             {TokenType::ASSIGNMENT},
                             {TokenType::INTEGERLIT, "1"},
                             {TokenType::SEMICOLON},
                             {TokenType::ENDOFFILE},
                         });
}

TEST(LexerTokenTest, SkipsEmptyAndSingleLineMultilineComments) {
  expectLexResult("/**/", {{TokenType::ENDOFFILE}});
  expectLexResult("/***/", {{TokenType::ENDOFFILE}});
  expectLexResult("/* single line block comment */", {{TokenType::ENDOFFILE}});
  expectLexResult("int/*c1*/x/*c2*/=/*c3*/42;/*eof*/",
                  {
                      {TokenType::INTEGERKW},
                      {TokenType::IDENTIFIER, "x"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::INTEGERLIT, "42"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });
}

TEST(LexerTokenTest, SkipsMultiLineAndMultipleBlockComments) {
  const std::string input = "/* leading\n"
                            " * block\n"
                            " * comment\n"
                            " */\n"
                            "int a = /* mid */ 1;\n"
                            "/* second\r\n"
                            "\tblock */\n"
                            "float b = 2.5;";
  expectLexResult(input, {
                             {TokenType::INTEGERKW},
                             {TokenType::IDENTIFIER, "a"},
                             {TokenType::ASSIGNMENT},
                             {TokenType::INTEGERLIT, "1"},
                             {TokenType::SEMICOLON},
                             {TokenType::FLOATKW},
                             {TokenType::IDENTIFIER, "b"},
                             {TokenType::ASSIGNMENT},
                             {TokenType::FLOATLIT, "2.5"},
                             {TokenType::SEMICOLON},
                             {TokenType::ENDOFFILE},
                         });
}

TEST(LexerTokenTest, SkipsNestedMultilineCommentsToArbitraryDepth) {
  expectLexResult("/*/**/*/", {{TokenType::ENDOFFILE}});
  expectLexResult("/* outer /* inner */ still outer */ int a = 1;",
                  {
                      {TokenType::INTEGERKW},
                      {TokenType::IDENTIFIER, "a"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::INTEGERLIT, "1"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });
  expectLexResult("/* 1 /* 2 /* 3 */ 2 */ 1 */ int a = 1;",
                  {
                      {TokenType::INTEGERKW},
                      {TokenType::IDENTIFIER, "a"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::INTEGERLIT, "1"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });
  const std::string sequentialNested = R"(
/* outer
   /* inner one */
   middle text
   /* inner two
      /* deepest */
   */
   still inside outer
*/
return 0;
)";
  expectLexResult(sequentialNested, {
                                        {TokenType::RETURN},
                                        {TokenType::INTEGERLIT, "0"},
                                        {TokenType::SEMICOLON},
                                        {TokenType::ENDOFFILE},
                                    });
}

TEST(LexerTokenTest, ClosesMultilineCommentOnlyWithClosingDelimiter) {
  // Single '*', '/', '* /', '/ *', newlines, and '//' do not close a multiline
  // comment; only a matching '*/' returns the lexer to INITIAL.
  expectLexResult("/* * / / * ** // \n int ignored = 99;\n */ int closed = 1;",
                  {
                      {TokenType::INTEGERKW},
                      {TokenType::IDENTIFIER, "closed"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::INTEGERLIT, "1"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });

  // Closing with '*/' immediately resumes lexing tokens with no whitespace.
  expectLexResult("/* comment */return 0;",
                  {
                      {TokenType::RETURN},
                      {TokenType::INTEGERLIT, "0"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });
}

TEST(LexerTokenTest, IgnoresSpecialCharactersAndCommentLikeTokensInsideBlockComments) {
  const std::string input =
      "/* * / ** / * \"unclosed \\q 1.2.3 @#$!&~? // not line comment\n"
      "   int if class function return */ int ok = 1;";
  expectLexResult(input, {
                             {TokenType::INTEGERKW},
                             {TokenType::IDENTIFIER, "ok"},
                             {TokenType::ASSIGNMENT},
                             {TokenType::INTEGERLIT, "1"},
                             {TokenType::SEMICOLON},
                             {TokenType::ENDOFFILE},
                         });
}

TEST(LexerTokenTest, HandlesMultilineCommentInteractionsWithStringsAndLineComments) {
  expectLexResult("// /* line comment swallows opener\nint a = 1;",
                  {
                      {TokenType::INTEGERKW},
                      {TokenType::IDENTIFIER, "a"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::INTEGERLIT, "1"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });

  expectLexResult(R"(string s = "/* not a comment */";)",
                  {
                      {TokenType::STRINGKW},
                      {TokenType::IDENTIFIER, "s"},
                      {TokenType::ASSIGNMENT},
                      {TokenType::STRINGLIT, "/* not a comment */"},
                      {TokenType::SEMICOLON},
                      {TokenType::ENDOFFILE},
                  });

  expectLexResult("a */ b",
                  {
                      {TokenType::IDENTIFIER, "a"},
                      {TokenType::MULTIPLICATION},
                      {TokenType::DIVISION},
                      {TokenType::IDENTIFIER, "b"},
                      {TokenType::ENDOFFILE},
                  });
}

TEST(LexerTokenTest, TokenizesRealisticZaraProgram) {
  const std::string input = R"(
class Point extends Base {
  int x;
  float y;

  function init(int px, float py) {
    this.x = px;
    this.y = py;
    if (this.x > 0) {
      return this.x;
    } else {
      return 0;
    }
  }
}

array items = {1, 2, 3};
stack s = new stack();
for (int i = 0; i > 0; i = i + 1) {
  while (i == 0) {
    do {
      i = i - 1;
    } while (i > 0);
  }
}
)";

  Lexer lexer(input);
  const auto result = lexer.lex();
  ASSERT_TRUE(result.has_value());
  ASSERT_FALSE(result->tokens.empty());
  EXPECT_EQ(result->tokens.front().type, TokenType::CLASS);
  EXPECT_EQ(result->tokens.back().type, TokenType::ENDOFFILE);
  EXPECT_TRUE(result->symTable.exists("Point"));
  EXPECT_TRUE(result->symTable.exists("Base"));
  EXPECT_TRUE(result->symTable.exists("init"));
  EXPECT_TRUE(result->symTable.exists("items"));
}

#include <format>
#include <string>

#include <gtest/gtest.h>

#include "TestHelpers.hpp"

using zara_test::expectLexError;

TEST(LexerErrorTest, ReportsUnclosedStringAtNewlineWithExactLocation) {
  const std::string input = R"(
  "this is my custom string
  )";
  expectLexError(input, "At line 2, column 3: Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringAtEofWithExactLocation) {
  expectLexError(R"("unterminated at eof)",
                 "At line 1, column 1: Unclosed string literal\n");
  expectLexError("int x = 1;\n    \"indented eof",
                 "At line 2, column 5: Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringEndingWithBackslashAtEof) {
  expectLexError("   \"trailing\\",
                 "At line 1, column 4: Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringEndingWithBackslashBeforeNewline) {
  expectLexError("  \"line\\",
                 "At line 1, column 3: Unclosed string literal\n");
  expectLexError("  \"line\\\nint a = 1;",
                 "At line 1, column 3: Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringContainingEscapedQuote) {
  const std::string input = "int s;\n  \"hello \\\"world\nint y = 2;";
  expectLexError(input, "At line 2, column 3: Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnsupportedEscapeSequenceWithExactLocation) {
  expectLexError(R"("bad \q escape")",
                 "At line 1, column 6: Unsupported escape sequence: \\q\n");

  const std::string multiLine = "int x = 1;\n  string s = \"ok\\n\\z\";";
  expectLexError(multiLine,
                 "At line 2, column 19: Unsupported escape sequence: \\z\n");
}

TEST(LexerErrorTest, ReportsMultipleUnsupportedEscapesInSameString) {
  const std::string input = R"(  "a\qb\wc")";
  const std::string expected =
      "At line 1, column 5: Unsupported escape sequence: \\q\n"
      "At line 1, column 8: Unsupported escape sequence: \\w\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsUnsupportedEscapeFollowedByUnclosedNewline) {
  const std::string input = "  \"bad\\q\nint a = 1;";
  const std::string expected =
      "At line 1, column 7: Unsupported escape sequence: \\q\n"
      "At line 1, column 3: Unclosed string literal\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsExtraneousDotInFloatWithExactLocation) {
  expectLexError("213.21451.2145",
                 "At line 1, column 1: Extraneous '.' used in definition of "
                 "the floating point number: 213.21451.2145\n");

  expectLexError("int a = 1;\n  float f = 1..2;",
                 "At line 2, column 13: Extraneous '.' used in definition of "
                 "the floating point number: 1..2\n");

  expectLexError("1.2.",
                 "At line 1, column 1: Extraneous '.' used in definition of "
                 "the floating point number: 1.2.\n");

  expectLexError("1..",
                 "At line 1, column 1: Extraneous '.' used in definition of "
                 "the floating point number: 1..\n");
}

TEST(LexerErrorTest, ReportsUnsupportedCharactersWithExactLocation) {
  expectLexError("int x = 1 @ 2;",
                 "At line 1, column 11: Unsupported character: @\n");
  expectLexError("int a = 1;\n    #bad\n  $more",
                 "At line 2, column 5: Unsupported character: #\n"
                 "At line 3, column 3: Unsupported character: $\n");
  expectLexError("!a & b ~ c ? d",
                 "At line 1, column 1: Unsupported character: !\n"
                 "At line 1, column 4: Unsupported character: &\n"
                 "At line 1, column 8: Unsupported character: ~\n"
                 "At line 1, column 12: Unsupported character: ?\n");
}

TEST(LexerErrorTest, ReportsMultipleErrorsAcrossLinesInOrder) {
  const std::string input =
      "int x = 1 @ 2;\n"
      "  float y = 3.4.5;\n"
      "  string s = \"bad\\q\";\n"
      "    \"unclosed";
  const std::string expected =
      "At line 1, column 11: Unsupported character: @\n"
      "At line 2, column 13: Extraneous '.' used in definition of the "
      "floating point number: 3.4.5\n"
      "At line 3, column 18: Unsupported escape sequence: \\q\n"
      "At line 4, column 5: Unclosed string literal\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, RecoversAndReportsErrorAfterUnclosedString) {
  const std::string input =
      "  \"first line unclosed\n"
      "    int x = 9.8.7;\n"
      "  \"eof unclosed";
  const std::string expected =
      "At line 1, column 3: Unclosed string literal\n"
      "At line 2, column 13: Extraneous '.' used in definition of the "
      "floating point number: 9.8.7\n"
      "At line 3, column 3: Unclosed string literal\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsUnclosedMultilineCommentWithExactLocation) {
  expectLexError("/* unterminated",
                 "At line 1, column 1: Unclosed multiline comment\n");
  expectLexError("/*/",
                 "At line 1, column 1: Unclosed multiline comment\n");
  expectLexError("  /* ends with star *",
                 "At line 1, column 3: Unclosed multiline comment\n");
  expectLexError("  /* ends with slash /",
                 "At line 1, column 3: Unclosed multiline comment\n");
  expectLexError("int a = 1;\n    /* line 2\n  line 3",
                 "At line 2, column 5: Unclosed multiline comment\n");
  expectLexError("/* first */  /* second unclosed\nstill open",
                 "At line 1, column 14: Unclosed multiline comment\n");
}

TEST(LexerErrorTest, MultilineCommentsDoNotBreakErrorLocationsOrRecovery) {
  const std::string input =
      "/* ignored @#$ and \"unclosed and 1.2.3\n"
      "   across multiple lines */\n"
      "int x = 1 @ 2;\n"
      "  \"unclosed before comment\n"
      "/* another\n"
      "   multiline comment */\n"
      "  float f = 4.5.6;\n"
      "  /* trailing unclosed";
  const std::string expected =
      "At line 3, column 11: Unsupported character: @\n"
      "At line 4, column 3: Unclosed string literal\n"
      "At line 7, column 13: Extraneous '.' used in definition of the "
      "floating point number: 4.5.6\n"
      "At line 8, column 3: Unclosed multiline comment\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsEarlierErrorBeforeUnclosedMultilineComment) {
  const std::string input =
      "int x = 1 # 2;\n"
      "  string s = \"bad\\q\";\n"
      "    /* never closed";
  const std::string expected =
      "At line 1, column 11: Unsupported character: #\n"
      "At line 2, column 18: Unsupported escape sequence: \\q\n"
      "At line 3, column 5: Unclosed multiline comment\n";
  expectLexError(input, expected);
}

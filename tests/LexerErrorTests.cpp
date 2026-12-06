#include <format>
#include <string>

#include <gtest/gtest.h>

#include "TestHelpers.hpp"

using zara_test::expectLexError;
using zara_test::formatErrorMessage;

TEST(LexerErrorTest, ReportsUnclosedStringAtNewlineWithExactLocation) {
  const std::string input = R"(
  "this is my custom string
  )";
  expectLexError(input, formatErrorMessage(
                            "At line 2, column 3: Unclosed string literal"));
}

TEST(LexerErrorTest, ReportsUnclosedStringAtEofWithExactLocation) {
  expectLexError(
      R"("unterminated at eof)",
      formatErrorMessage("At line 1, column 1: Unclosed string literal"));
  expectLexError(
      "int x = 1;\n    \"indented eof",
      formatErrorMessage("At line 2, column 5: Unclosed string literal"));
}

TEST(LexerErrorTest, ReportsUnclosedStringEndingWithBackslashAtEof) {
  expectLexError(
      "   \"trailing\\",
      formatErrorMessage("At line 1, column 4: Unclosed string literal"));
}

TEST(LexerErrorTest, ReportsUnclosedStringEndingWithBackslashBeforeNewline) {
  expectLexError(
      "  \"line\\",
      formatErrorMessage("At line 1, column 3: Unclosed string literal"));
  expectLexError(
      "  \"line\\\nint a = 1;",
      formatErrorMessage("At line 1, column 3: Unclosed string literal"));
}

TEST(LexerErrorTest, ReportsUnclosedStringContainingEscapedQuote) {
  const std::string input = "int s;\n  \"hello \\\"world\nint y = 2;";
  expectLexError(
      input,
      formatErrorMessage("At line 2, column 3: Unclosed string literal"));
}

TEST(LexerErrorTest, ReportsUnsupportedEscapeSequenceWithExactLocation) {
  expectLexError(
      R"("bad \q escape")",
      formatErrorMessage("At line 1, column 6: Unsupported escape sequence: \\q"));

  const std::string multiLine = "int x = 1;\n  string s = \"ok\\n\\z\";";
  expectLexError(
      multiLine,
      formatErrorMessage("At line 2, column 19: Unsupported escape sequence: \\z"));
}

TEST(LexerErrorTest, ReportsMultipleUnsupportedEscapesInSameString) {
  const std::string input = R"(  "a\qb\wc")";
  const std::string expected =
      formatErrorMessage("At line 1, column 5: Unsupported escape sequence: \\q") +
      formatErrorMessage("At line 1, column 8: Unsupported escape sequence: \\w");
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsUnsupportedEscapeFollowedByUnclosedNewline) {
  const std::string input = "  \"bad\\q\nint a = 1;";
  const std::string expected =
      formatErrorMessage("At line 1, column 7: Unsupported escape sequence: \\q") +
      formatErrorMessage("At line 1, column 3: Unclosed string literal");
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsExtraneousDotInFloatWithExactLocation) {
  expectLexError("213.21451.2145",
                 formatErrorMessage(
                     "At line 1, column 1: Extraneous '.' used in definition "
                     "of the floating point number: 213.21451.2145"));

  expectLexError("int a = 1;\n  float f = 1..2;",
                 formatErrorMessage(
                     "At line 2, column 13: Extraneous '.' used in definition "
                     "of the floating point number: 1..2"));

  expectLexError("1.2.",
                 formatErrorMessage(
                     "At line 1, column 1: Extraneous '.' used in definition "
                     "of the floating point number: 1.2."));

  expectLexError("1..",
                 formatErrorMessage(
                     "At line 1, column 1: Extraneous '.' used in definition "
                     "of the floating point number: 1.."));
}

TEST(LexerErrorTest, ReportsUnsupportedCharactersWithExactLocation) {
  expectLexError("int x = 1 @ 2;",
                 formatErrorMessage("At line 1, column 11: Unsupported character: @"));
  expectLexError(
      "int a = 1;\n    #bad\n  $more",
      formatErrorMessage("At line 2, column 5: Unsupported character: #") +
          formatErrorMessage("At line 3, column 3: Unsupported character: $"));
  expectLexError(
      "!a & b ~ c ? d",
      formatErrorMessage("At line 1, column 1: Unsupported character: !") +
          formatErrorMessage("At line 1, column 4: Unsupported character: &") +
          formatErrorMessage("At line 1, column 8: Unsupported character: ~") +
          formatErrorMessage("At line 1, column 12: Unsupported character: ?"));
}

TEST(LexerErrorTest, ReportsMultipleErrorsAcrossLinesInOrder) {
  const std::string input = "int x = 1 @ 2;\n"
                            "  float y = 3.4.5;\n"
                            "  string s = \"bad\\q\";\n"
                            "    \"unclosed";
  const std::string expected =
      formatErrorMessage("At line 1, column 11: Unsupported character: @") +
      formatErrorMessage("At line 2, column 13: Extraneous '.' used in "
                         "definition of the floating point number: 3.4.5") +
      formatErrorMessage(
          "At line 3, column 18: Unsupported escape sequence: \\q") +
      formatErrorMessage("At line 4, column 5: Unclosed string literal");
  expectLexError(input, expected);
}

TEST(LexerErrorTest, RecoversAndReportsErrorAfterUnclosedString) {
  const std::string input = "  \"first line unclosed\n"
                            "    int x = 9.8.7;\n"
                            "  \"eof unclosed";
  const std::string expected =
      formatErrorMessage("At line 1, column 3: Unclosed string literal") +
      formatErrorMessage("At line 2, column 13: Extraneous '.' used in "
                         "definition of the floating point number: 9.8.7") +
      formatErrorMessage("At line 3, column 3: Unclosed string literal");
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsUnterminatedMultilineCommentAtEof) {
  expectLexError("/*",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
  expectLexError("/*/",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
  expectLexError("/* unterminated",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
  expectLexError("/* line 1\n",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
  expectLexError("int a = 1;\n  /* line 2\n  line 3",
                 formatErrorMessage(
                     "At line 2, column 3: Unterminated multiline comment encountered"));
  expectLexError("/* closed */\n    /* indented unclosed\n  more",
                 formatErrorMessage(
                     "At line 2, column 5: Unterminated multiline comment encountered"));
}

TEST(LexerErrorTest, ReportsUnterminatedNestedMultilineComment) {
  expectLexError("/* outer /* inner */ still open",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
  expectLexError("/* l1 /* l2 /* l3 */",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
  expectLexError("/* /*/",
                 formatErrorMessage(
                     "At line 1, column 1: Unterminated multiline comment encountered"));
}

TEST(LexerErrorTest, ReportsErrorsBeforeUnterminatedMultilineCommentInOrder) {
  const std::string input = "int x = 1 @ 2;\n/* never closed";
  const std::string expected =
      formatErrorMessage("At line 1, column 11: Unsupported character: @") +
      formatErrorMessage(
          "At line 2, column 1: Unterminated multiline comment encountered");
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsErrorAfterValidMultilineCommentWithExactLocation) {
  const std::string input = "/* ok\ncomment */ int x = 1 @ 2;";
  expectLexError(input,
                 formatErrorMessage("At line 2, column 22: Unsupported character: @"));
}

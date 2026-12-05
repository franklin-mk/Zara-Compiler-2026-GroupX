#include <format>
#include <string>

#include <gtest/gtest.h>

#include "TestHelpers.hpp"

using zara_test::expectLexError;

TEST(LexerErrorTest, ReportsUnclosedStringAtNewlineWithExactLocation) {
  const std::string input = R"(
  "this is my custom string
  )";
  expectLexError(input, "[2:3] Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringAtEofWithExactLocation) {
  expectLexError(R"("unterminated at eof)", "[1:1] Unclosed string literal\n");
  expectLexError("int x = 1;\n    \"indented eof",
                 "[2:5] Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringEndingWithBackslashAtEof) {
  expectLexError("   \"trailing\\", "[1:4] Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringEndingWithBackslashBeforeNewline) {
  expectLexError("  \"line\\", "[1:3] Unclosed string literal\n");
  expectLexError("  \"line\\\nint a = 1;", "[1:3] Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnclosedStringContainingEscapedQuote) {
  const std::string input = "int s;\n  \"hello \\\"world\nint y = 2;";
  expectLexError(input, "[2:3] Unclosed string literal\n");
}

TEST(LexerErrorTest, ReportsUnsupportedEscapeSequenceWithExactLocation) {
  expectLexError(R"("bad \q escape")",
                 "[1:6] Unsupported escape sequence: \\q\n");

  const std::string multiLine = "int x = 1;\n  string s = \"ok\\n\\z\";";
  expectLexError(multiLine, "[2:19] Unsupported escape sequence: \\z\n");
}

TEST(LexerErrorTest, ReportsMultipleUnsupportedEscapesInSameString) {
  const std::string input = R"(  "a\qb\wc")";
  const std::string expected =
      "[1:5] Unsupported escape sequence: \\q\n"
      "[1:8] Unsupported escape sequence: \\w\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsUnsupportedEscapeFollowedByUnclosedNewline) {
  const std::string input = "  \"bad\\q\nint a = 1;";
  const std::string expected =
      "[1:7] Unsupported escape sequence: \\q\n"
      "[1:3] Unclosed string literal\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, ReportsExtraneousDotInFloatWithExactLocation) {
  expectLexError("213.21451.2145",
                 "[1:1] Extraneous '.' used in definition of the floating "
                 "point number: 213.21451.2145\n");

  expectLexError("int a = 1;\n  float f = 1..2;",
                 "[2:13] Extraneous '.' used in definition of the floating "
                 "point number: 1..2\n");

  expectLexError("1.2.",
                 "[1:1] Extraneous '.' used in definition of the floating "
                 "point number: 1.2.\n");

  expectLexError("1..",
                 "[1:1] Extraneous '.' used in definition of the floating "
                 "point number: 1..\n");
}

TEST(LexerErrorTest, ReportsUnsupportedCharactersWithExactLocation) {
  expectLexError("int x = 1 @ 2;", "[1:11] Unsupported character: @\n");
  expectLexError("int a = 1;\n    #bad\n  $more",
                 "[2:5] Unsupported character: #\n"
                 "[3:3] Unsupported character: $\n");
  expectLexError("!a & b ~ c ? d",
                 "[1:1] Unsupported character: !\n"
                 "[1:4] Unsupported character: &\n"
                 "[1:8] Unsupported character: ~\n"
                 "[1:12] Unsupported character: ?\n");
}

TEST(LexerErrorTest, ReportsMultipleErrorsAcrossLinesInOrder) {
  const std::string input =
      "int x = 1 @ 2;\n"
      "  float y = 3.4.5;\n"
      "  string s = \"bad\\q\";\n"
      "    \"unclosed";
  const std::string expected =
      "[1:11] Unsupported character: @\n"
      "[2:13] Extraneous '.' used in definition of the floating point number: 3.4.5\n"
      "[3:18] Unsupported escape sequence: \\q\n"
      "[4:5] Unclosed string literal\n";
  expectLexError(input, expected);
}

TEST(LexerErrorTest, RecoversAndReportsErrorAfterUnclosedString) {
  const std::string input =
      "  \"first line unclosed\n"
      "    int x = 9.8.7;\n"
      "  \"eof unclosed";
  const std::string expected =
      "[1:3] Unclosed string literal\n"
      "[2:13] Extraneous '.' used in definition of the floating point number: 9.8.7\n"
      "[3:3] Unclosed string literal\n";
  expectLexError(input, expected);
}

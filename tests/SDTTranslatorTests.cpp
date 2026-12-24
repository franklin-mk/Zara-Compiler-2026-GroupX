#include <gtest/gtest.h>
#include <string>

#include "BUParser.hpp"
#include "Lexer.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

std::string translateSource(const std::string &source) {
  Lexer lexer(source);
  const auto lexResult = lexer.lex();
  EXPECT_TRUE(lexResult.has_value());

  BUParser parser(lexResult->tokens, lexResult->symTable);
  const auto program = parser.parse();
  EXPECT_NE(program, nullptr);

  zara::semantic::SemanticAnalyzer analyzer;
  analyzer.analyze(*program);
  EXPECT_FALSE(analyzer.hasErrors());

  zara::sdt::SDTTranslator translator;
  const auto result = translator.translate(*program);
  return translator.dump(result);
}

} // namespace

TEST(SDTTranslatorTests, TranslatesArithmeticExpressionsWithPrecedence) {
  const std::string ir = translateSource(R"(
    int a = 2;
    int b = 3;
    int c = a + b * 4 - 1;
  )");

  const std::string expected =
      "a = 2\n"
      "b = 3\n"
      "t0 = b * 4\n"
      "t1 = a + t0\n"
      "t2 = t1 - 1\n"
      "c = t2\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesBoolAndExtendedOperatorsExactly) {
  const std::string ir = translateSource(R"(
    int a = 1;
    int b = 2;
    bool c = a < b && a <= b;
    bool d = a > b || a >= b;
    bool e = a == b;
    bool f = a != b;
    bool g = !true;
  )");

  const std::string expected =
      "a = 1\n"
      "b = 2\n"
      "t0 = a < b\n"
      "t1 = a <= b\n"
      "t2 = t0 && t1\n"
      "c = t2\n"
      "t3 = a > b\n"
      "t4 = a >= b\n"
      "t5 = t3 || t4\n"
      "d = t5\n"
      "t6 = a == b\n"
      "e = t6\n"
      "t7 = a != b\n"
      "f = t7\n"
      "t8 = !true\n"
      "g = t8\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesIfElseAndDoWhileAndForLoops) {
  const std::string ir = translateSource(R"(
    int x = 10;
    if (x > 5) {
      x = x - 1;
    } else {
      x = x + 1;
    }
    do {
      x = x - 1;
    } while (x > 0);
    for (int i = 0; i > 0; i = i - 1) {
      x = x + i;
    }
  )");

  const std::string expected =
      "x = 10\n"
      "t0 = x > 5\n"
      "ifFalse t0 goto L_else_0\n"
      "t1 = x - 1\n"
      "x = t1\n"
      "goto L_end_1\n"
      "L_else_0:\n"
      "t2 = x + 1\n"
      "x = t2\n"
      "L_end_1:\n"
      "L_do_2:\n"
      "t3 = x - 1\n"
      "x = t3\n"
      "t4 = x > 0\n"
      "ifTrue t4 goto L_do_2\n"
      "i = 0\n"
      "L_for_cond_3:\n"
      "t5 = i > 0\n"
      "ifFalse t5 goto L_for_end_4\n"
      "t6 = x + i\n"
      "x = t6\n"
      "t7 = i - 1\n"
      "i = t7\n"
      "goto L_for_cond_3\n"
      "L_for_end_4:\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesFunctionDeclarationReturnAndCall) {
  const std::string ir = translateSource(R"(
    function int compute(int a, int b) {
      int result = a * b - 2;
      return result;
    }
    int ans = compute(3, 4);
  )");

  const std::string expected =
      "begin_func compute(int a, int b)\n"
      "t0 = a * b\n"
      "t1 = t0 - 2\n"
      "result = t1\n"
      "return result\n"
      "end_func compute\n"
      "param 3\n"
      "param 4\n"
      "t2 = call compute, 2\n"
      "ans = t2\n";

  EXPECT_EQ(ir, expected);
}


TEST(SDTTranslatorTests, TranslatesWhileLoop) {
  const std::string ir = translateSource(R"(
    int x = 5;
    while (x > 0) {
      x = x - 1;
    }
  )");

  EXPECT_NE(ir.find("x = 5\n"), std::string::npos);
  EXPECT_NE(ir.find("x > 0"), std::string::npos);
  EXPECT_NE(ir.find("ifFalse"), std::string::npos);
  EXPECT_NE(ir.find("goto "), std::string::npos);
  EXPECT_NE(ir.find("x - 1"), std::string::npos);
}

TEST(SDTTranslatorTests, TranslatesNestedControlFlow) {
  const std::string ir = translateSource(R"(
    int sum = 0;
    for (int i = 0; i < 5; i = i + 1) {
      if (i > 2) {
        sum = sum + i;
      }
    }
  )");

  EXPECT_NE(ir.find("L_for_cond_"), std::string::npos);
  EXPECT_NE(ir.find("L_for_end_"), std::string::npos);
  EXPECT_NE(ir.find("ifFalse"), std::string::npos);
  EXPECT_NE(ir.find("sum + i"), std::string::npos);
}

TEST(SDTTranslatorTests, TranslatesClassMethodDeclarationAndCall) {
  const std::string ir = translateSource(R"(
    class Counter {
      int value;
      function int add(int x) {
        return this.value + x;
      }
    }
    Counter c = new Counter();
    int res = c.add(5);
  )");

  EXPECT_NE(ir.find("begin_func"), std::string::npos);
  EXPECT_NE(ir.find("add"), std::string::npos);
  EXPECT_NE(ir.find("param 5"), std::string::npos);
  EXPECT_NE(ir.find("call"), std::string::npos);
  EXPECT_NE(ir.find("end_func"), std::string::npos);
}

TEST(SDTTranslatorTests, TranslatesArrayDeclarationAndAccess) {
  const std::string ir = translateSource(R"(
    array arr = {10, 20, 30};
    arr[0] = 42;
    int y = arr[0];
  )");

  EXPECT_NE(ir.find("arr"), std::string::npos);
  EXPECT_NE(ir.find("10"), std::string::npos);
}

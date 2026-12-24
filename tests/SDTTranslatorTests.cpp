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

  EXPECT_NE(ir.find("t0 = b * 4"), std::string::npos);
  EXPECT_NE(ir.find("t1 = a + t0"), std::string::npos);
  EXPECT_NE(ir.find("t2 = t1 - 1"), std::string::npos);
  EXPECT_NE(ir.find("c = t2"), std::string::npos);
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

  EXPECT_NE(ir.find("ifFalse"), std::string::npos);
  EXPECT_NE(ir.find("L_else_"), std::string::npos);
  EXPECT_NE(ir.find("L_do_"), std::string::npos);
  EXPECT_NE(ir.find("ifTrue"), std::string::npos);
  EXPECT_NE(ir.find("L_for_cond_"), std::string::npos);
  EXPECT_NE(ir.find("L_for_end_"), std::string::npos);
}

TEST(SDTTranslatorTests, TranslatesFunctionDeclarationReturnAndCall) {
  const std::string ir = translateSource(R"(
    function int compute(int a, int b) {
      int result = a * b - 2;
      return result;
    }
    int ans = compute(3, 4);
  )");

  EXPECT_NE(ir.find("begin_func compute(int a, int b)"), std::string::npos);
  EXPECT_NE(ir.find("return result"), std::string::npos);
  EXPECT_NE(ir.find("end_func compute"), std::string::npos);
  EXPECT_NE(ir.find("param 3"), std::string::npos);
  EXPECT_NE(ir.find("param 4"), std::string::npos);
  EXPECT_NE(ir.find("call compute, 2"), std::string::npos);
}

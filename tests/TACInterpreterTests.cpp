#include <gtest/gtest.h>
#include <string>

#include "BUParser.hpp"
#include "CodeGen/TACInterpreter.hpp"
#include "Lexer.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

zara::codegen::TACInterpreter runSource(const std::string &source) {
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
  const auto ir = translator.translate(*program);

  zara::codegen::TACInterpreter vm;
  vm.execute(ir.code);
  return vm;
}

} // namespace

TEST(TACInterpreterTests, EvaluatesArithmeticAndPrecedence) {
  const auto vm = runSource(R"(
    int a = 2;
    int b = 3;
    int c = a + b * 4 - 1;
  )");
  EXPECT_EQ(vm.getInt("c"), 13);
}

TEST(TACInterpreterTests, EvaluatesBooleanAndRelationalOperators) {
  const auto vm = runSource(R"(
    int a = 1;
    int b = 2;
    bool r1 = a < b && a <= b;
    bool r2 = a > b || a >= b;
    bool r3 = a == b;
    bool r4 = a != b;
    bool r5 = !false;
  )");
  EXPECT_EQ(vm.getBool("r1"), true);
  EXPECT_EQ(vm.getBool("r2"), false);
  EXPECT_EQ(vm.getBool("r3"), false);
  EXPECT_EQ(vm.getBool("r4"), true);
  EXPECT_EQ(vm.getBool("r5"), true);
}

TEST(TACInterpreterTests, ExecutesIfElseWhileDoWhileAndForLoops) {
  const auto vm = runSource(R"(
    int x = 10;
    if (x > 5) {
      x = x - 3;
    } else {
      x = x + 3;
    }
    int sum = 0;
    for (int i = 1; i <= 5; i = i + 1) {
      sum = sum + i;
    }
    int countdown = 3;
    do {
      countdown = countdown - 1;
    } while (countdown > 0);
  )");
  EXPECT_EQ(vm.getInt("x"), 7);
  EXPECT_EQ(vm.getInt("sum"), 15);
  EXPECT_EQ(vm.getInt("countdown"), 0);
}

TEST(TACInterpreterTests, ExecutesFunctionCallsAndReturnValues) {
  const auto vm = runSource(R"(
    function int compute(int a, int b) {
      int result = a * b - 2;
      return result;
    }
    int ans = compute(3, 4);
  )");
  EXPECT_EQ(vm.getInt("ans"), 10);
}

TEST(TACInterpreterTests, ExecutesArrayDeclarationAndIndexing) {
  const auto vm = runSource(R"(
    array arr = {10, 20, 30};
    arr[1] = 42;
    int y = arr[1];
  )");
  EXPECT_EQ(vm.getInt("y"), 42);
}

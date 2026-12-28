#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#include "BUParser.hpp"
#include "CodeGen/TACInterpreter.hpp"
#include "Lexer.hpp"
#include "Opt/TACOptimizer.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

using zara::sdt::IRInstruction;

std::vector<IRInstruction> translateSource(const std::string &source) {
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
  return translator.translate(*program).code;
}

std::string dumpCode(const std::vector<IRInstruction> &code) {
  std::string out;
  for (const auto &ins : code) {
    out += ins.toString() + "\n";
  }
  return out;
}

bool isTempName(const std::string &name) {
  return name.size() >= 2 && name.front() == 't' &&
         std::all_of(name.begin() + 1, name.end(), [](unsigned char c) {
           return std::isdigit(c) != 0;
         });
}

void expectValidJumpTargets(const std::vector<IRInstruction> &code) {
  std::unordered_set<std::string> labels;
  for (const auto &ins : code) {
    if (ins.op == "LABEL") {
      labels.insert(ins.result);
    }
  }
  for (const auto &ins : code) {
    if (ins.op == "GOTO" || ins.op == "IF_FALSE" || ins.op == "IF_TRUE") {
      EXPECT_TRUE(labels.contains(ins.result))
          << "Missing jump target " << ins.result << " in:\n" << dumpCode(code);
    }
  }
}

void expectEquivalentExecution(const std::vector<IRInstruction> &raw,
                               const std::vector<IRInstruction> &optimized) {
  expectValidJumpTargets(optimized);

  zara::codegen::TACInterpreter beforeVm;
  zara::codegen::TACInterpreter afterVm;
  const auto beforeRet = beforeVm.execute(raw);
  const auto afterRet = afterVm.execute(optimized);
  ASSERT_EQ(beforeRet.has_value(), afterRet.has_value());
  if (beforeRet.has_value()) {
    EXPECT_EQ(*beforeRet, *afterRet);
  }

  // Dead assignments may remove variables that the program never reads, so
  // compare all variables that survive in the optimized TAC.
  for (const auto &ins : optimized) {
    if (ins.op == "LABEL" || ins.op == "GOTO" || ins.op == "IF_FALSE" ||
        ins.op == "IF_TRUE" || ins.op == "FUNC_BEGIN" || ins.op == "FUNC_END" ||
        ins.op == "INDEX_STORE" || ins.op == "MEMBER_STORE" ||
        isTempName(ins.result)) {
      continue;
    }
    if (beforeVm.hasVar(ins.result)) {
      ASSERT_TRUE(afterVm.hasVar(ins.result))
          << "Missing variable '" << ins.result << "' in:\n"
          << dumpCode(optimized);
      EXPECT_EQ(beforeVm.getVar(ins.result), afterVm.getVar(ins.result))
          << "Variable '" << ins.result << "' differs";
    }
  }
}

std::vector<IRInstruction> optimizeAndCheck(const std::string &source,
                                            zara::opt::OptimizationStats *stats =
                                                nullptr) {
  const auto raw = translateSource(source);
  const auto optimized =
      stats ? zara::opt::TACOptimizer::optimize(raw, *stats)
            : zara::opt::TACOptimizer::optimize(raw);
  expectEquivalentExecution(raw, optimized);
  return optimized;
}

std::vector<IRInstruction> optimizeAndCheckIR(
    const std::vector<IRInstruction> &raw) {
  const auto optimized = zara::opt::TACOptimizer::optimize(raw);
  expectEquivalentExecution(raw, optimized);
  return optimized;
}

} // namespace

TEST(TACOptimizerTests, FoldsConstantsAndUnaryExpressions) {
  const std::vector<IRInstruction> raw = {
      {"*", "2", "3", "t0"},        {"+", "t0", "4", "t1"},
      {"ASSIGN", "t1", "", "a"},    {"+", "2", "3", "t2"},
      {">", "t2", "4", "t3"},       {"UNARY", "!", "t3", "t4"},
      {"ASSIGN", "t4", "", "b"},    {"ASSIGN", "\"x\"", "", "s"},
      {"==", "s", "\"x\"", "t5"},   {"ASSIGN", "t5", "", "eq"},
      {"||", "b", "eq", "t6"},      {"IF_FALSE", "t6", "", "L_skip"},
      {"+", "a", "1", "t7"},        {"ASSIGN", "t7", "", "a"},
      {"LABEL", "", "", "L_skip"},  {"RETURN", "a", "", ""},
  };
  const auto optimized = optimizeAndCheckIR(raw);
  const std::string ir = dumpCode(optimized);
  EXPECT_NE(ir.find("t1 = 10\n"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t4 = false\n"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t5 = true\n"), std::string::npos) << ir;
  EXPECT_EQ(ir.find("2 * 3"), std::string::npos) << ir;
  zara::codegen::TACInterpreter vm;
  vm.execute(optimized);
  EXPECT_EQ(vm.getBool("b"), false);
  EXPECT_EQ(vm.getBool("eq"), true);
  EXPECT_EQ(vm.getInt("a"), 11);
}

TEST(TACOptimizerTests, FoldsConstantsInTranslatedSource) {
  const auto optimized = optimizeAndCheck(R"(
    int a = 2 * 3 + 4;
    int count = 0;
    while (a > count) {
      count = count + 1;
    }
  )");
  EXPECT_NE(dumpCode(optimized).find("t1 = 10\n"), std::string::npos);
  zara::codegen::TACInterpreter vm;
  vm.execute(optimized);
  EXPECT_EQ(vm.getInt("a"), 10);
  EXPECT_EQ(vm.getInt("count"), 10);
}

TEST(TACOptimizerTests, PreservesFloatTypeWhenFolding) {
  const std::vector<IRInstruction> raw = {
      {"ASSIGN", "1.5", "", "a"},
      {"*", "a", "2.0", "t0"},
      {"ASSIGN", "t0", "", "f"},
      {"+", "f", "0.5", "t1"},
      {"ASSIGN", "t1", "", "g"},
      {"RETURN", "g", "", ""},
  };
  const auto optimized = optimizeAndCheckIR(raw);
  EXPECT_NE(dumpCode(optimized).find("t0 = 3.0\n"), std::string::npos);
  zara::codegen::TACInterpreter vm;
  vm.execute(optimized);
  EXPECT_EQ(vm.getFloat("f"), 3.0);
  EXPECT_EQ(vm.getFloat("g"), 3.5);
}

TEST(TACOptimizerTests, SimplifiesAlgebraicIdentities) {
  // The loop barrier prevents constant propagation of `x`, while its unique
  // dominating definition keeps it provably numeric for identity simplification.
  const std::vector<IRInstruction> raw = {
      {"ASSIGN", "7", "", "x"},
      {"ASSIGN", "7", "", "i"},
      {"LABEL", "", "", "L_loop"},
      {"+", "x", "0", "t0"},        {"ASSIGN", "t0", "", "a"},
      {"+", "0", "x", "t1"},        {"ASSIGN", "t1", "", "b"},
      {"-", "x", "0", "t2"},        {"ASSIGN", "t2", "", "c"},
      {"*", "x", "1", "t3"},        {"ASSIGN", "t3", "", "d"},
      {"*", "1", "x", "t4"},        {"ASSIGN", "t4", "", "e"},
      {"/", "x", "1", "t5"},        {"ASSIGN", "t5", "", "f"},
      {"+", "a", "b", "u0"},        {"+", "u0", "c", "u1"},
      {"+", "u1", "d", "u2"},       {"+", "u2", "e", "u3"},
      {"+", "u3", "f", "u4"},       {"-", "i", "1", "t6"},
      {"ASSIGN", "t6", "", "i"},    {"IF_FALSE", "i", "", "L_end"},
      {"GOTO", "", "", "L_loop"},   {"LABEL", "", "", "L_end"},
      {"RETURN", "u4", "", ""},
  };
  const auto optimized = optimizeAndCheckIR(raw);
  const std::string ir = dumpCode(optimized);
  for (const auto *temp : {"t0", "t1", "t2", "t3", "t4", "t5"}) {
    EXPECT_NE(ir.find(std::string(temp) + " = x\n"), std::string::npos) << ir;
  }
  zara::codegen::TACInterpreter vm;
  EXPECT_EQ(vm.execute(optimized), zara::codegen::Value{int64_t{42}});
}

TEST(TACOptimizerTests, EliminatesDeadAssignments) {
  const std::vector<IRInstruction> raw = {
      {"*", "99", "99", "t0"},
      {"ASSIGN", "t0", "", "deadVar"},
      {"+", "3", "4", "t1"},
      {"ASSIGN", "t1", "", "kept"},
      {"*", "kept", "2", "t2"},
      {"ASSIGN", "t2", "", "total"},
      {"RETURN", "total", "", ""},
  };
  const auto optimized = optimizeAndCheckIR(raw);
  const std::string ir = dumpCode(optimized);
  EXPECT_EQ(ir.find("deadVar"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t1 = 7\n"), std::string::npos) << ir;
  EXPECT_NE(ir.find("kept = t1\n"), std::string::npos) << ir;
  zara::codegen::TACInterpreter vm;
  EXPECT_EQ(vm.execute(optimized), zara::codegen::Value{int64_t{14}});
}

TEST(TACOptimizerTests, EliminatesUnreachableCodeButKeepsJumpTargets) {
  const std::vector<IRInstruction> raw = {
      {"ASSIGN", "1", "", "x"},
      {"GOTO", "", "", "L_target"},
      {"ASSIGN", "2 * 3", "", "x"},
      {"LABEL", "", "", "L_target"},
      {"RETURN", "x", "", ""},
      {"ASSIGN", "4 * 5", "", "x"},
  };
  const auto optimized = optimizeAndCheckIR(raw);
  const std::string ir = dumpCode(optimized);
  EXPECT_NE(ir.find("L_target:\n"), std::string::npos) << ir;
  EXPECT_EQ(ir.find("4 * 5"), std::string::npos) << ir;
  EXPECT_EQ(ir.find("2 * 3"), std::string::npos) << ir;
}

TEST(TACOptimizerTests, PreservesSideEffectingInstructions) {
  const std::vector<IRInstruction> raw = {
      {"ASSIGN", "3", "", "n"},
      {"NEW_ARR", "array", "n", "t0"},
      {"ASSIGN", "t0", "", "arr"},
      {"ASSIGN", "1", "", "t1"},
      {"INDEX_STORE", "arr", "0", "t1"},
      {"NEW_OBJ", "Box", "0", "t2"},
      {"ASSIGN", "t2", "", "box"},
      {"ASSIGN", "5", "", "t3"},
      {"MEMBER_STORE", "box", "value", "t3"},
      {"INDEX_LOAD", "arr", "0", "t4"},
      {"MEMBER_LOAD", "box", "value", "t5"},
      {"PARAM", "t1", "", ""},
      {"CALL", "sideEffect", "1", "t6"},
      {"RETURN", "", "", ""},
  };
  const auto optimized = zara::opt::TACOptimizer::optimize(raw);
  const std::string ir = dumpCode(optimized);
  EXPECT_NE(ir.find("t0 = new array[n]"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t2 = new Box(0)"), std::string::npos) << ir;
  EXPECT_NE(ir.find("arr[0] = t1"), std::string::npos) << ir;
  EXPECT_NE(ir.find("box.value = t3"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t4 = arr[0]"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t5 = box.value"), std::string::npos) << ir;
  EXPECT_NE(ir.find("param t1"), std::string::npos) << ir;
  EXPECT_NE(ir.find("t6 = call sideEffect, 1"), std::string::npos) << ir;
}

TEST(TACOptimizerTests, DoesNotFoldDivisionByZero) {
  const std::vector<IRInstruction> raw = {
      {"ASSIGN", "10", "", "x"},
      {"/", "x", "0", "t0"},
      {"RETURN", "t0", "", ""},
  };
  const auto optimized = zara::opt::TACOptimizer::optimize(raw);
  expectValidJumpTargets(optimized);
  EXPECT_NE(dumpCode(optimized).find("x / 0"), std::string::npos);
  auto beforeVm = zara::codegen::TACInterpreter{};
  auto afterVm = zara::codegen::TACInterpreter{};
  EXPECT_THROW(beforeVm.execute(raw), std::runtime_error);
  EXPECT_THROW(afterVm.execute(optimized), std::runtime_error);
}

TEST(TACOptimizerTests, HoistsLoopInvariantComputationFromForLoop) {
  zara::opt::OptimizationStats stats;
  const auto optimized = optimizeAndCheck(R"(
    int factor = 2 * 3 + 4;
    int sum = 0;
    for (int i = 0; 5 > i; i = i + 1) {
      int offset = factor * 2;
      sum = sum + i + offset;
    }
    int probe = 0;
    while (sum > probe) {
      probe = probe + 1;
    }
  )", &stats);
  EXPECT_GT(stats.hoisted, 0U);
  const std::string ir = dumpCode(optimized);
  const auto headerPos = ir.find("L_for_cond_");
  ASSERT_NE(headerPos, std::string::npos) << ir;
  const auto hoistedPos = ir.find("factor * 2");
  ASSERT_NE(hoistedPos, std::string::npos) << ir;
  EXPECT_LT(hoistedPos, headerPos) << ir;
}

TEST(TACOptimizerTests, HoistsLoopInvariantComputationFromWhileAndDoWhile) {
  // The warmup loop prevents constant propagation of `step`, so the invariant
  // computation must actually be hoisted by LICM.
  zara::opt::OptimizationStats whileStats;
  const auto whileOptimized = optimizeAndCheck(R"(
    int step = 4;
    int warmup = 0;
    while (3 > warmup) {
      warmup = warmup + 1;
    }
    int x = 0;
    while (10 > x) {
      int delta = step + 1;
      x = x + delta;
    }
  )", &whileStats);
  EXPECT_GT(whileStats.hoisted, 0U);
  const std::string whileIr = dumpCode(whileOptimized);
  const auto whileHeader = whileIr.rfind("L_while_");
  ASSERT_NE(whileHeader, std::string::npos) << whileIr;
  EXPECT_LT(whileIr.find("step + 1"), whileHeader) << whileIr;

  zara::opt::OptimizationStats doStats;
  const auto doOptimized = optimizeAndCheck(R"(
    int step = 3;
    int warmup = 0;
    while (3 > warmup) {
      warmup = warmup + 1;
    }
    int x = 0;
    do {
      int delta = step * 2;
      x = x + delta;
    } while (10 > x);
  )", &doStats);
  EXPECT_GT(doStats.hoisted, 0U);
  const std::string doIr = dumpCode(doOptimized);
  const auto doHeader = doIr.find("L_do_");
  ASSERT_NE(doHeader, std::string::npos) << doIr;
  EXPECT_LT(doIr.find("step * 2"), doHeader) << doIr;
}

TEST(TACOptimizerTests, DoesNotHoistLoopDependentComputations) {
  const auto optimized = optimizeAndCheck(R"(
    int sum = 0;
    for (int i = 1; 5 > i; i = i + 1) {
      int term = i * 3;
      sum = sum + term;
    }
  )");
  const std::string ir = dumpCode(optimized);
  const auto headerPos = ir.find("L_for_cond_");
  ASSERT_NE(headerPos, std::string::npos) << ir;
  EXPECT_GT(ir.find("i * 3"), headerPos) << ir;
}

TEST(TACOptimizerTests, CombinedPassesMatchOriginalVMResults) {
  zara::opt::OptimizationStats stats;
  const auto optimized = optimizeAndCheck(R"(
    int factor = 2 * 3 + 4;
    int unused = 7 * 6;
    int sum = 0;
    for (int i = 0; 5 > i; i = i + 1) {
      int offset = factor * 2;
      sum = sum + i + offset;
    }
    int result = sum + 1 * 0;
    int guard = 0;
    while (result > guard) {
      guard = guard + 1;
    }
  )", &stats);
  EXPECT_GT(stats.folded, 0U);
  EXPECT_GT(stats.eliminated, 0U);
  EXPECT_GT(stats.hoisted, 0U);
  EXPECT_LT(stats.instructionsAfter, stats.instructionsBefore);

  zara::codegen::TACInterpreter vm;
  vm.execute(optimized);
  EXPECT_EQ(vm.getInt("factor"), 10);
  EXPECT_EQ(vm.getInt("sum"), 110);
  EXPECT_EQ(vm.getInt("result"), 110);
  EXPECT_EQ(vm.getInt("guard"), 110);
}

TEST(TACOptimizerTests, IsIdempotent) {
  const std::vector<IRInstruction> raw = translateSource(R"(
    int factor = 2 * 3 + 4;
    int unused = 7 * 6;
    int sum = 0;
    for (int i = 0; 5 > i; i = i + 1) {
      int offset = factor * 2;
      sum = sum + i + offset;
    }
  )");
  const auto once = zara::opt::TACOptimizer::optimize(raw);
  const auto twice = zara::opt::TACOptimizer::optimize(once);
  EXPECT_EQ(dumpCode(once), dumpCode(twice));
}

TEST(TACOptimizerTests, PreservesArrayAllocationIndexedStoresAndReads) {
  zara::opt::OptimizationStats stats;
  const auto optimized = optimizeAndCheck(R"(
    array nums = new int[3];
    nums[0] = 1 + 2;
    nums[2] = nums[0] * 4;
    int result = nums[2];
    int guard = 0;
    while (result > guard) {
      guard = guard + 1;
    }
  )", &stats);
  EXPECT_GT(stats.folded, 0U);
  const std::string ir = dumpCode(optimized);
  EXPECT_NE(ir.find("new int[3]"), std::string::npos);
  EXPECT_NE(ir.find("nums[0] = "), std::string::npos);
  EXPECT_NE(ir.find("nums[2] = "), std::string::npos);

  zara::codegen::TACInterpreter vm;
  vm.execute(optimized);
  EXPECT_EQ(vm.getInt("result"), 12);
  EXPECT_EQ(vm.getInt("guard"), 12);
}

TEST(TACOptimizerTests, ExposesGapOptimizerEliminatesUnreadTopLevelArrayRead) {
  const std::vector<IRInstruction> raw = translateSource(R"(
    array nums = {1, 2, 3};
    nums[0] = 42;
    int first = nums[0];
  )");
  const auto optimized = zara::opt::TACOptimizer::optimize(raw);
  zara::codegen::TACInterpreter beforeVm;
  zara::codegen::TACInterpreter afterVm;
  beforeVm.execute(raw);
  afterVm.execute(optimized);
  EXPECT_EQ(beforeVm.getInt("first"), 42);
  EXPECT_EQ(afterVm.getInt("first"), 42)
      << "DCE removed the observable top-level assignment 'first = nums[0]'";
}

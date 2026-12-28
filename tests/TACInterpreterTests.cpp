#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <vector>

#include "BUParser.hpp"
#include "CodeGen/TACInterpreter.hpp"
#include "Lexer.hpp"
#include "ParserTestHelpers.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"
#include "TDParser.hpp"

namespace {

struct RunResult {
  zara::codegen::TACInterpreter vm;
  zara::semantic::SemanticAnalyzer analyzer;
  std::vector<zara::sdt::IRInstruction> ir;
  ProgramPtr program;
};

RunResult runFullSource(std::string_view source,
                        zara_test::ParserKind parserKind,
                        bool executeVm = true) {
  RunResult result;
  auto parsed = zara_test::parseZaraSource(source, parserKind);
  EXPECT_TRUE(parsed.lexSucceeded) << source;
  EXPECT_NE(parsed.program, nullptr) << parsed.stderrOutput << "\n" << source;
  if (!parsed.program) {
    return result;
  }
  testing::internal::CaptureStderr();
  result.analyzer.analyze(*parsed.program);
  (void)testing::internal::GetCapturedStderr();
  zara::sdt::SDTTranslator translator;
  result.ir = translator.translate(*parsed.program).code;
  if (executeVm) {
    result.vm.execute(result.ir, result.analyzer.context().classHierarchy());
  }
  result.program = std::move(parsed.program);
  return result;
}

zara::codegen::TACInterpreter runSource(const std::string &source) {
  auto result = runFullSource(source, zara_test::ParserKind::BottomUp);
  return std::move(result.vm);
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

// ============================================================================
// Arrays: codegen + interpreter behaviour and error handling
// ============================================================================

TEST(TACInterpreterTests, ExecutesDynamicArrayAllocationAndIndexedReadsWrites) {
  constexpr std::string_view source = R"(
    array nums = new int[4];
    nums[0] = 3;
    nums[3] = nums[0] + 7;
    int result = nums[3];
    int zeroInit = nums[2];
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto run = runFullSource(source, parser);
    ASSERT_FALSE(run.analyzer.hasErrors());
    EXPECT_EQ(run.vm.getInt("result"), 10);
    EXPECT_EQ(run.vm.getInt("zeroInit"), 0);
  }
}

TEST(TACInterpreterTests, ExecutesInitializerListWithComputedElements) {
  constexpr std::string_view source = R"(
    int k = 3;
    array a = {k, k + 1, 2 * k};
    int first = a[0];
    int second = a[1];
    int third = a[2];
  )";
  auto run = runFullSource(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(run.analyzer.hasErrors());
  EXPECT_EQ(run.vm.getInt("first"), 3);
  EXPECT_EQ(run.vm.getInt("second"), 4);
  EXPECT_EQ(run.vm.getInt("third"), 6);
}

TEST(TACInterpreterTests, ArraysHaveValueCopySemanticsOnAssignment) {
  const auto vm = runSource(R"(
    array a = {1, 2, 3};
    array b = a;
    b[0] = 99;
    int fromA = a[0];
    int fromB = b[0];
  )");
  EXPECT_EQ(vm.getInt("fromA"), 1);
  EXPECT_EQ(vm.getInt("fromB"), 99);
}

TEST(TACInterpreterTests, ArrayOfClassObjectsPreservesObjectIdentity) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      function void setX(int nx) { this.x = nx; }
    }
    array pts = new Point[2];
    Point p = new Point();
    p.setX(7);
    pts[0] = p;
    Point q = pts[0];
    q.setX(9);
    int viaOriginal = p.x;
  )";
  auto run = runFullSource(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(run.analyzer.hasErrors());
  EXPECT_EQ(run.vm.getInt("viaOriginal"), 9);
}

TEST(TACInterpreterTests, ArrayIndexOutOfBoundsThrowsAtRuntime) {
  EXPECT_THROW((void)runSource(R"(
    array a = new int[2];
    a[2] = 5;
  )"),
               std::out_of_range);

  EXPECT_THROW((void)runSource(R"(
    array a = new int[2];
    int bad = a[-1];
  )"),
               std::out_of_range);
}

TEST(TACInterpreterTests, RejectsNonIntArrayIndexAndSize) {
  auto indexRun = runFullSource(R"(
    array a = {1, 2};
    int x = a[1.5];
  )",
                                zara_test::ParserKind::TopDown, false);
  ASSERT_EQ(indexRun.analyzer.errors().size(), 1u);
  EXPECT_EQ(indexRun.analyzer.errors()[0].message,
            "Array index must be 'int', got 'float'.");

  auto sizeRun = runFullSource("array a = new int[2.5];",
                               zara_test::ParserKind::BottomUp, false);
  ASSERT_EQ(sizeRun.analyzer.errors().size(), 1u);
  EXPECT_EQ(sizeRun.analyzer.errors()[0].message,
            "Array size must be 'int', got 'float'.");
}

TEST(TACInterpreterTests, RejectsIndexingNonArrayValue) {
  auto run = runFullSource("int x = 1; int y = x[0];",
                           zara_test::ParserKind::BottomUp, false);
  ASSERT_EQ(run.analyzer.errors().size(), 1u);
  EXPECT_EQ(run.analyzer.errors()[0].message,
            "Indexing requires an array, got 'int'.");
}

TEST(TACInterpreterTests, GlobalReturnStopsExecutionAndReturnsValue) {
  // A global return statement should return its value and not execute any
  // further instructions.
  const std::string source =
      "int a = 1;\nint b = 2;\nreturn a + b;\nint after = 99;\n";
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
  const auto ir = translator.translate(*program).code;
  zara::codegen::TACInterpreter vm;
  const auto ret = vm.execute(ir, {});
  ASSERT_TRUE(ret.has_value());
  EXPECT_EQ(*ret, zara::codegen::Value{int64_t{3}}); // a + b = 3
  EXPECT_FALSE(
      vm.hasVar("after")); // instructions after global return must not run
}

TEST(TACInterpreterTests, ArrayAndStackTypesAreNotInterchangeable) {
  auto run = runFullSource("array a = {1, 2}; stack s = a;",
                           zara_test::ParserKind::BottomUp, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "Assigning an array to a stack must be a type error: "
      << run.analyzer.errors().size() << " errors reported";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(
        run.analyzer.errors()[0].message,
        "Cannot initialize 's' of type 'stack' with value of type 'int[]'.");
  }
}

TEST(TACInterpreterTests, ExposesGapInitializerListAllowsMixedElementTypes) {
  auto run = runFullSource(R"(
    array a = {1, "two", true};
    int x = a[0];
  )",
                           zara_test::ParserKind::TopDown, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "Heterogeneous initializer lists are currently accepted silently";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(run.analyzer.errors()[0].message,
              "Initializer list elements must all have the same type.");
  }
}

TEST(TACInterpreterTests, ExposesGapArrayElementAssignmentTypeIsNotChecked) {
  constexpr std::string_view source = R"(
    array nums = new int[2];
    nums[0] = "hello";
    int v = nums[0];
  )";
  auto run = runFullSource(source, zara_test::ParserKind::BottomUp, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "IndexExpr returns Unknown, so element assignment type is never "
         "checked";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(run.analyzer.errors()[0].message,
              "Cannot assign 'string' to element of 'int' array.");
  }
}

TEST(TACInterpreterTests, ExposesGapNegativeArraySizeIsNotDiagnosed) {
  auto run = runFullSource("array a = new int[-1];",
                           zara_test::ParserKind::BottomUp, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "Negative array sizes pass semantic analysis and crash the VM";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(run.analyzer.errors()[0].message,
              "Array size must be non-negative.");
  }
}

TEST(TACInterpreterTests, ExposesGapConstantOutOfBoundsIndexIsNotDiagnosed) {
  auto run = runFullSource(R"(
    array a = new int[2];
    int bad = a[5];
  )",
                           zara_test::ParserKind::TopDown, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "Constant out-of-bounds indices are not checked semantically";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(run.analyzer.errors()[0].message,
              "Array index 5 is out of bounds for size 2.");
  }
}

TEST(TACInterpreterTests, ExposesGapArrayParameterMutationFailsInVm) {
  constexpr std::string_view source = R"(
    function void setFirst(array items, int v) {
      items[0] = v;
    }
    array nums = {1, 2};
    setFirst(nums, 9);
    int first = nums[0];
  )";
  try {
    auto run = runFullSource(source, zara_test::ParserKind::BottomUp);
    ASSERT_FALSE(run.analyzer.hasErrors());
    EXPECT_EQ(run.vm.getInt("first"), 9)
        << "Array parameters are passed by name, but arrays_ is keyed by the "
           "caller's name";
  } catch (const std::exception &e) {
    FAIL() << "Mutating an array parameter failed: " << e.what();
  }
}

TEST(TACInterpreterTests, ExposesGapStackInitializerListPushPopLifo) {
  constexpr std::string_view source = R"(
    stack s = {1, 2, 3};
    s.push(4);
    int top = s.pop();
    int second = s.pop();
    int third = s.pop();
    int fourth = s.pop();
  )";
  auto run = runFullSource(source, zara_test::ParserKind::BottomUp);
  EXPECT_FALSE(run.analyzer.hasErrors());
  EXPECT_EQ(run.vm.getInt("top"), 4);
  EXPECT_EQ(run.vm.getInt("second"), 3);
  EXPECT_EQ(run.vm.getInt("third"), 2);
  EXPECT_EQ(run.vm.getInt("fourth"), 1);
}

TEST(TACInterpreterTests, ExposesGapStackNewPushPopLifo) {
  constexpr std::string_view source = R"(
    stack s = new stack();
    s.push(10);
    s.push(20);
    int top = s.pop();
    int next = s.pop();
  )";
  try {
    auto run = runFullSource(source, zara_test::ParserKind::TopDown);
    EXPECT_FALSE(run.analyzer.hasErrors());
    EXPECT_EQ(run.vm.getInt("top"), 20);
    EXPECT_EQ(run.vm.getInt("next"), 10);
  } catch (const std::exception &e) {
    FAIL() << "'new stack()' emits NEW_OBJ instead of stack codegen: "
           << e.what();
  }
}

TEST(TACInterpreterTests, ExposesGapStackPopOnEmptyStackIsNotDiagnosed) {
  auto run = runFullSource("stack s = new stack(); int x = s.pop();",
                           zara_test::ParserKind::BottomUp, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "pop() on a stack gets no semantic checking at all";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(run.analyzer.errors()[0].message,
              "Cannot pop from an empty stack.");
  }
}

TEST(TACInterpreterTests, ExposesGapStackMethodCallsHaveNoArityChecking) {
  auto run = runFullSource("stack s = new stack(); s.push(1, 2);",
                           zara_test::ParserKind::TopDown, false);
  EXPECT_EQ(run.analyzer.errors().size(), 1u)
      << "Stack push() arity is never validated";
  if (!run.analyzer.errors().empty()) {
    EXPECT_EQ(run.analyzer.errors()[0].message,
              "Method 'push' expects 1 argument(s), got 2.");
  }
}

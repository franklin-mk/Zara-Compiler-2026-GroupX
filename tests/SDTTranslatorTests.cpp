#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "BUParser.hpp"
#include "CodeGen/TACInterpreter.hpp"
#include "Lexer.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"

namespace {

zara::sdt::SynthesizedAttr translateToAttr(const std::string &source) {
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
  return translator.translate(*program);
}

std::string translateSource(const std::string &source) {
  zara::sdt::SDTTranslator translator;
  return translator.dump(translateToAttr(source));
}

} // namespace

TEST(SDTTranslatorTests, TranslatesArithmeticExpressionsWithPrecedence) {
  const std::string ir = translateSource(R"(
    int a = 2;
    int b = 3;
    int c = a + b * 4 - 1;
  )");

  const std::string expected = "a = 2\n"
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

  const std::string expected = "a = 1\n"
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

  const std::string expected = "x = 10\n"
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

  const std::string expected = "begin_func compute(int a, int b)\n"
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

  const std::string expected =
      "x = 5\n"
      "L_while_0:\n"
      "t0 = x > 0\n"
      "ifFalse t0 goto L_while_end_1\n"
      "t1 = x - 1\n"
      "x = t1\n"
      "goto L_while_0\n"
      "L_while_end_1:\n";

  EXPECT_EQ(ir, expected);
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

  const std::string expected =
      "sum = 0\n"
      "i = 0\n"
      "L_for_cond_2:\n"
      "t0 = i < 5\n"
      "ifFalse t0 goto L_for_end_3\n"
      "t1 = i > 2\n"
      "ifFalse t1 goto L_end_1\n"
      "t2 = sum + i\n"
      "sum = t2\n"
      "L_end_1:\n"
      "t3 = i + 1\n"
      "i = t3\n"
      "goto L_for_cond_2\n"
      "L_for_end_3:\n";

  EXPECT_EQ(ir, expected);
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

  const std::string expected =
      "begin_func Counter.add(int x)\n"
      "t0 = this.value\n"
      "t1 = t0 + x\n"
      "return t1\n"
      "end_func Counter.add\n"
      "t2 = new Counter(0)\n"
      "c = t2\n"
      "t3 = c.add\n"
      "param 5\n"
      "t4 = call t3, 1\n"
      "res = t4\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesArrayDeclarationAndAccess) {
  const std::string ir = translateSource(R"(
    array arr = {10, 20, 30};
    arr[0] = 42;
    int y = arr[0];
  )");

  const std::string expected =
      "t0 = {10, 20, 30}\n"
      "arr = t0\n"
      "arr[0] = 42\n"
      "t1 = arr[0]\n"
      "y = t1\n";

  EXPECT_EQ(ir, expected);
}

// --- 1. Expanded IR Generation Tests (Classes, Arrays, Stacks) ---

TEST(SDTTranslatorTests,
     TranslatesClassDeclarationObjectCreationMemberAccessAndMethodCallExact) {
  const std::string ir = translateSource(R"(
    class Counter {
      int value;
      function void set(int v) {
        this.value = v;
      }
      function int add(int x) {
        return this.value + x;
      }
    }
    Counter c = new Counter();
    c.set(10);
    int current = c.value;
    int res = c.add(5);
  )");

  const std::string expected = "begin_func Counter.set(int v)\n"
                               "this.value = v\n"
                               "end_func Counter.set\n"
                               "begin_func Counter.add(int x)\n"
                               "t0 = this.value\n"
                               "t1 = t0 + x\n"
                               "return t1\n"
                               "end_func Counter.add\n"
                               "t2 = new Counter(0)\n"
                               "c = t2\n"
                               "t3 = c.set\n"
                               "param 10\n"
                               "t4 = call t3, 1\n"
                               "t5 = c.value\n"
                               "current = t5\n"
                               "t6 = c.add\n"
                               "param 5\n"
                               "t7 = call t6, 1\n"
                               "res = t7\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesClassInheritanceAndThisMemberUpdatesExact) {
  const std::string ir = translateSource(R"(
    class Shape {
      float area;
      function float getArea() {
        return this.area;
      }
    }
    class Rectangle extends Shape {
      float width;
      float height;
      function void init(float w, float h) {
        this.width = w;
        this.height = h;
        this.area = w * h;
      }
    }
    Rectangle rect = new Rectangle();
    rect.init(4.0, 2.5);
    float a = rect.getArea();
  )");

  const std::string expected = "begin_func Shape.getArea()\n"
                               "t0 = this.area\n"
                               "return t0\n"
                               "end_func Shape.getArea\n"
                               "begin_func Rectangle.init(float w, float h)\n"
                               "this.width = w\n"
                               "this.height = h\n"
                               "t1 = w * h\n"
                               "this.area = t1\n"
                               "end_func Rectangle.init\n"
                               "t2 = new Rectangle(0)\n"
                               "rect = t2\n"
                               "t3 = rect.init\n"
                               "param 4.0\n"
                               "param 2.5\n"
                               "t4 = call t3, 2\n"
                               "t5 = rect.getArea\n"
                               "t6 = call t5, 0\n"
                               "a = t6\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesCustomClassesInteractingWithArraysExact) {
  const std::string ir = translateSource(R"(
    class Point {
      int x;
      function void setX(int nx) {
        this.x = nx;
      }
      function int getX() {
        return this.x;
      }
    }
    array points = new Point[2];
    Point p0 = new Point();
    p0.setX(12);
    points[0] = p0;
    Point loaded = points[0];
    int val = loaded.getX();
  )");

  const std::string expected = "begin_func Point.setX(int nx)\n"
                               "this.x = nx\n"
                               "end_func Point.setX\n"
                               "begin_func Point.getX()\n"
                               "t0 = this.x\n"
                               "return t0\n"
                               "end_func Point.getX\n"
                               "t1 = new Point[2]\n"
                               "points = t1\n"
                               "t2 = new Point(0)\n"
                               "p0 = t2\n"
                               "t3 = p0.setX\n"
                               "param 12\n"
                               "t4 = call t3, 1\n"
                               "points[0] = p0\n"
                               "t5 = points[0]\n"
                               "loaded = t5\n"
                               "t6 = loaded.getX\n"
                               "t7 = call t6, 0\n"
                               "val = t7\n";

  EXPECT_EQ(ir, expected);
}

TEST(SDTTranslatorTests, TranslatesStackInitializationAndOperationsExact) {
  const std::string ir = translateSource(R"(
    stack s1 = {1, 2, 3};
    stack s2 = new stack();
    s2.push(42);
    int topVal = s2.pop();
  )");

  const std::string expected = "t0 = {1, 2, 3}\n"
                               "s1 = t0\n"
                               "t1 = new stack(0)\n"
                               "s2 = t1\n"
                               "t2 = s2.push\n"
                               "param 42\n"
                               "t3 = call t2, 1\n"
                               "t4 = s2.pop\n"
                               "t5 = call t4, 0\n"
                               "topVal = t5\n";

  EXPECT_EQ(ir, expected);
}

// --- 2. IR Validation and Error Handling ---

TEST(SDTTranslatorTests,
     RejectsUnsupportedBinaryAndUnaryOpcodesWithClearErrors) {
  zara::codegen::TACInterpreter vm;

  // Unsupported binary operator
  try {
    (void)vm.execute({
        {"ASSIGN", "1", "", "a"},
        {"ASSIGN", "2", "", "b"},
        {"INVALID_OP", "a", "b", "t0"},
    });
    FAIL() << "Expected std::runtime_error for unsupported binary op";
  } catch (const std::runtime_error &e) {
    EXPECT_NE(std::string(e.what()).find("unsupported binary op 'INVALID_OP'"),
              std::string::npos);
  }

  // Unsupported unary operator
  try {
    (void)vm.execute({
        {"ASSIGN", "5", "", "a"},
        {"UNARY", "~", "a", "t0"},
    });
    FAIL() << "Expected std::runtime_error for unsupported unary op";
  } catch (const std::runtime_error &e) {
    EXPECT_NE(std::string(e.what()).find("unsupported unary op '~'"),
              std::string::npos);
  }
}

TEST(SDTTranslatorTests, RejectsDivisionByZeroAndUnknownFunctionCalls) {
  zara::codegen::TACInterpreter vm;

  // Division by zero
  try {
    (void)vm.execute({
        {"ASSIGN", "10", "", "a"},
        {"ASSIGN", "0", "", "b"},
        {"/", "a", "b", "t0"},
    });
    FAIL() << "Expected std::runtime_error for division by zero";
  } catch (const std::runtime_error &e) {
    EXPECT_NE(std::string(e.what()).find("division by zero"),
              std::string::npos);
  }

  // Call to undefined function
  try {
    (void)vm.execute({
        {"PARAM", "1", "", ""},
        {"CALL", "missingFn", "1", "t0"},
    });
    FAIL() << "Expected std::runtime_error for unknown function";
  } catch (const std::runtime_error &e) {
    EXPECT_NE(std::string(e.what()).find("unknown function 'missingFn'"),
              std::string::npos);
  }
}

TEST(SDTTranslatorTests, RejectsMissingLabelAndNonNumericArithmetic) {
  zara::codegen::TACInterpreter vm;

  // GOTO referencing non-existent label
  EXPECT_THROW((void)vm.execute({
                   {"GOTO", "", "", "L_does_not_exist"},
               }),
               std::out_of_range);

  // Non-numeric operand in comparison
  try {
    (void)vm.execute({
        {"ASSIGN", "\"hello\"", "", "s"},
        {"ASSIGN", "5", "", "n"},
        {"<", "s", "n", "t0"},
    });
    FAIL() << "Expected std::runtime_error for non-numeric operand";
  } catch (const std::runtime_error &e) {
    EXPECT_NE(std::string(e.what()).find("value is not numeric"),
              std::string::npos);
  }
}

TEST(SDTTranslatorTests, ValidatesStructuredIRFieldsLabelsAndTemporaries) {
  const auto result = translateToAttr(R"(
    int x = 2;
    if (x < 5) {
      x = x + 3;
    } else {
      x = x - 1;
    }
  )");
  const auto &code = result.code;

  // Collect all defined labels
  std::unordered_map<std::string, std::size_t> labelPositions;
  for (std::size_t i = 0; i < code.size(); ++i) {
    if (code[i].op == "LABEL") {
      labelPositions[code[i].result] = i;
    }
  }

  // Every GOTO / IF_FALSE / IF_TRUE must target a defined label
  for (const auto &ins : code) {
    if (ins.op == "GOTO" || ins.op == "IF_FALSE" || ins.op == "IF_TRUE") {
      EXPECT_TRUE(labelPositions.contains(ins.result))
          << "Jump target label not defined: " << ins.result;
    }
  }

  // Verify exact instruction sequence structure (op, arg1, arg2, result)
  ASSERT_EQ(code.size(), 10u);
  EXPECT_EQ(code[0].op, "ASSIGN");
  EXPECT_EQ(code[0].result, "x");
  EXPECT_EQ(code[1].op, "<");
  EXPECT_EQ(code[1].result, "t0");
  EXPECT_EQ(code[2].op, "IF_FALSE");
  EXPECT_EQ(code[2].arg1, "t0");
  EXPECT_EQ(code[2].result, "L_else_0");
  EXPECT_EQ(code[5].op, "GOTO");
  EXPECT_EQ(code[5].result, "L_end_1");
  EXPECT_EQ(code[6].op, "LABEL");
  EXPECT_EQ(code[6].result, "L_else_0");
  EXPECT_EQ(code[9].op, "LABEL");
  EXPECT_EQ(code[9].result, "L_end_1");
}

// --- 3. Scoping and Temporary Variables ---

TEST(SDTTranslatorTests, HandlesNestedScopesAndShadowedVariables) {
  const auto result = translateToAttr(R"(
    int x = 10;
    function int shadowTest() {
      int x = 25;
      return x + 5;
    }
    int res = shadowTest();
  )");

  zara::codegen::TACInterpreter vm;
  (void)vm.execute(result.code);

  // Outer 'x' must remain untouched while 'res' gets the shadowed result
  EXPECT_EQ(vm.getInt("x"), 10);
  EXPECT_EQ(vm.getInt("res"), 30);
}

TEST(SDTTranslatorTests, IsolatesVariablesAndTemporariesAcrossFunctionScopes) {
  const auto result = translateToAttr(R"(
    int total = 100;
    function int compute(int total) {
      int bonus = total * 2;
      return bonus + 1;
    }
    int out = compute(5);
  )");

  zara::codegen::TACInterpreter vm;
  (void)vm.execute(result.code);

  // Global 'total' must be isolated from parameter 'total' inside compute()
  EXPECT_EQ(vm.getInt("total"), 100);
  EXPECT_EQ(vm.getInt("out"), 11);
  // Local variable 'bonus' must not leak into global scope
  EXPECT_FALSE(vm.hasVar("bonus"));
}

TEST(SDTTranslatorTests, GeneratesUniqueSequentialTemporaryVariables) {
  const std::string ir = translateSource(R"(
    int a = 2;
    int b = 3;
    int c = 4;
    int d = (a + b) * (c - a) + (b * c);
  )");

  const std::string expected =
      "a = 2\n"
      "b = 3\n"
      "c = 4\n"
      "t0 = a + b\n"
      "t1 = c - a\n"
      "t2 = t0 * t1\n"
      "t3 = b * c\n"
      "t4 = t2 + t3\n"
      "d = t4\n";

  EXPECT_EQ(ir, expected);
}

// --- 4. TAC Interpreter as a Sanity-Testing Tool ---

TEST(SDTTranslatorTests, SanityChecksControlFlowAndLoopsWithTACInterpreter) {
  const auto result = translateToAttr(R"(
    int sum = 0;
    for (int i = 1; i <= 5; i = i + 1) {
      if (i > 2) {
        sum = sum + i;
      }
    }
  )");
  zara::sdt::SDTTranslator translator;
  const std::string ir = translator.dump(result);

  const std::string expected =
      "sum = 0\n"
      "i = 1\n"
      "L_for_cond_2:\n"
      "t0 = i <= 5\n"
      "ifFalse t0 goto L_for_end_3\n"
      "t1 = i > 2\n"
      "ifFalse t1 goto L_end_1\n"
      "t2 = sum + i\n"
      "sum = t2\n"
      "L_end_1:\n"
      "t3 = i + 1\n"
      "i = t3\n"
      "goto L_for_cond_2\n"
      "L_for_end_3:\n";

  EXPECT_EQ(ir, expected);

  // Runtime sanity check via TACInterpreter (3 + 4 + 5 = 12)
  zara::codegen::TACInterpreter vm;
  (void)vm.execute(result.code);
  EXPECT_EQ(vm.getInt("sum"), 12);
}

TEST(SDTTranslatorTests,
     SanityChecksFunctionCallAndArithmeticWithTACInterpreter) {
  const auto result = translateToAttr(R"(
    function int compute(int a, int b) {
      return a * b - 2;
    }
    int ans = compute(3, 4);
    int scaled = (ans + 5) * 2;
  )");
  zara::sdt::SDTTranslator translator;
  const std::string ir = translator.dump(result);

  const std::string expected =
      "begin_func compute(int a, int b)\n"
      "t0 = a * b\n"
      "t1 = t0 - 2\n"
      "return t1\n"
      "end_func compute\n"
      "param 3\n"
      "param 4\n"
      "t2 = call compute, 2\n"
      "ans = t2\n"
      "t3 = ans + 5\n"
      "t4 = t3 * 2\n"
      "scaled = t4\n";

  EXPECT_EQ(ir, expected);

  // Runtime sanity check via TACInterpreter
  zara::codegen::TACInterpreter vm;
  (void)vm.execute(result.code);
  EXPECT_EQ(vm.getInt("ans"), 10);
  EXPECT_EQ(vm.getInt("scaled"), 30);
}

// ============================================================================
// Array and stack codegen, inheritance field layout, overload symbols
// ============================================================================

TEST(SDTTranslatorTests,
     TranslatesDynamicArrayAllocationAndIndexedStoreLoadExact) {
  const std::string ir = translateSource(R"(
    array nums = new int[3];
    nums[1] = 7;
    int v = nums[1];
  )");

  EXPECT_EQ(ir, "t0 = new int[3]\n"
                "nums = t0\n"
                "nums[1] = 7\n"
                "t1 = nums[1]\n"
                "v = t1\n");
}

TEST(SDTTranslatorTests, TranslatesInitializerListWithComputedElementsExact) {
  const std::string ir = translateSource(R"(
    int k = 3;
    array a = {k, k + 1, 2 * k};
    int last = a[2];
  )");

  EXPECT_EQ(ir, "k = 3\n"
                "t0 = k + 1\n"
                "t1 = 2 * k\n"
                "t2 = {k, t0, t1}\n"
                "a = t2\n"
                "t3 = a[2]\n"
                "last = t3\n");
}

TEST(SDTTranslatorTests,
     TranslatesInheritedFieldLayoutAndMethodOverridesExact) {
  const std::string ir = translateSource(R"(
    class Base {
      int a;
      int b;
      function int tag() { return 1; }
    }
    class Derived extends Base {
      float c;
      function int tag() { return 2; }
    }
    Derived d = new Derived();
    d.a = 4;
    int first = d.a;
    int t = d.tag();
  )");

  EXPECT_EQ(ir, "begin_func Base.tag()\n"
                "return 1\n"
                "end_func Base.tag\n"
                "begin_func Derived.tag()\n"
                "return 2\n"
                "end_func Derived.tag\n"
                "t0 = new Derived(0)\n"
                "d = t0\n"
                "d.a = 4\n"
                "t1 = d.a\n"
                "first = t1\n"
                "t2 = d.tag\n"
                "t3 = call t2, 0\n"
                "t = t3\n");
}

TEST(SDTTranslatorTests, StackPushPopCodegen) {
  const std::string ir = translateSource(R"(
    stack s = new stack();
    s.push(7);
    int v = s.pop();
  )");

  const std::string expected = "t0 = new stack(0)\n"
                               "s = t0\n"
                               "t1 = s.push\n"
                               "param 7\n"
                               "t2 = call t1, 1\n"
                               "t3 = s.pop\n"
                               "t4 = call t3, 0\n"
                               "v = t4\n";

  EXPECT_EQ(ir, expected) << "Generated IR:\n" << ir;
}

TEST(SDTTranslatorTests, StackInitializerListCodegenTreatsStackAsArray) {
  const std::string ir = translateSource(R"(
    stack s = {1, 2, 3};
    int top = s.pop();
  )");

  const std::string expected = "t0 = {1, 2, 3}\n"
                               "s = t0\n"
                               "t1 = s.pop\n"
                               "t2 = call t1, 0\n"
                               "top = t2\n";

  EXPECT_EQ(ir, expected) << "Generated IR:\n" << ir;
}

TEST(SDTTranslatorTests,
     ExposesGapOverloadedMethodCodegenEmitsDistinctSymbols) {
  const std::string ir = translateSource(R"(
    class Calc {
      function int add(int a) { return a + 1; }
      function int add(int a, int b) { return a + b; }
    }
  )");

  size_t addSymbols = 0;
  std::string::size_type pos = 0;
  while ((pos = ir.find("begin_func Calc.add", pos)) != std::string::npos) {
    ++addSymbols;
    pos += 1;
  }
  EXPECT_EQ(addSymbols, 2u) << "Expected one TAC function per overload:\n"
                            << ir;
}

TEST(SDTTranslatorTests, InheritedFieldShadowingHasAmbiguousMemberNames) {
  Lexer lexer(R"(
    class Base { int x; }
    class Derived extends Base { int x; }
    Derived d = new Derived();
    d.x = 2;
  )");
  const auto lexResult = lexer.lex();
  ASSERT_TRUE(lexResult.has_value());

  BUParser parser(lexResult->tokens, lexResult->symTable);
  const auto program = parser.parse();
  ASSERT_NE(program, nullptr);

  zara::semantic::SemanticAnalyzer analyzer;
  analyzer.analyze(*program);
  ASSERT_TRUE(analyzer.hasErrors());
  ASSERT_FALSE(analyzer.errors().empty());
  EXPECT_EQ(analyzer.errors()[0].message,
            "Redeclaration of inherited field 'x' in class 'Derived'.");
}
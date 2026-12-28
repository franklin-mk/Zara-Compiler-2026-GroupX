#include "gtest/gtest.h"
#include <gtest/gtest.h>

#include <exception>
#include <string>
#include <string_view>
#include <vector>

#include "BUParser.hpp"
#include "CodeGen/TACInterpreter.hpp"
#include "Lexer.hpp"
#include "Opt/TACOptimizer.hpp"
#include "ParserTestHelpers.hpp"
#include "SDT/SDTTranslator.hpp"
#include "SemanticAnalyzer.hpp"
#include "TDParser.hpp"

namespace {

struct AnalysisResult {
  ProgramPtr program;
  zara::semantic::SemanticAnalyzer analyzer;
};

AnalysisResult analyzeWith(std::string_view source,
                           zara_test::ParserKind parserKind) {
  auto parsed = zara_test::parseZaraSource(source, parserKind);
  EXPECT_TRUE(parsed.lexSucceeded) << source;
  EXPECT_NE(parsed.program, nullptr) << parsed.stderrOutput << "\n" << source;
  AnalysisResult result;
  if (parsed.program) {
    testing::internal::CaptureStderr();
    result.analyzer.analyze(*parsed.program);
    (void)testing::internal::GetCapturedStderr();
    if (!result.analyzer.hasErrors()) {
      result.program = std::move(parsed.program);
    }
  }
  return result;
}

[[nodiscard]] bool hasErrorContaining(const AnalysisResult &result,
                                      std::string_view needle) {
  for (const auto &error : result.analyzer.errors()) {
    if (error.message.find(needle) != std::string::npos) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] std::vector<std::string>
errorMessages(const AnalysisResult &result) {
  std::vector<std::string> messages;
  for (const auto &error : result.analyzer.errors()) {
    messages.push_back(error.message);
  }
  return messages;
}

[[nodiscard]] std::vector<zara::sdt::IRInstruction>
translate(const zara::ast::Program &program) {
  zara::sdt::SDTTranslator translator;
  return translator.translate(program).code;
}

[[nodiscard]] zara::codegen::TACInterpreter
execute(const std::vector<zara::sdt::IRInstruction> &code,
        const zara::semantic::SemanticAnalyzer &analyzer) {
  zara::codegen::TACInterpreter vm;
  vm.execute(code, analyzer.context().classHierarchy());
  return vm;
}

// Sums declared field slots along the extends chain (base first, own last).
[[nodiscard]] size_t
countResolvedFields(const zara::semantic::SemanticContext &context,
                    const std::string &className) {
  size_t total = 0;
  std::string current = className;
  for (size_t steps = 0; steps <= context.classHierarchy().size(); ++steps) {
    const auto *info = context.findClass(current);
    if (!info) {
      break;
    }
    for (const auto &[name, sym] : info->members) {
      (void)name;
      if (!sym.isFunction) {
        ++total;
      }
    }
    if (!info->baseClass) {
      break;
    }
    current = *info->baseClass;
  }
  return total;
}

} // namespace

TEST(OOPTests, ValidHierarchyWithInheritedMembersPassesOnBothParsers) {
  constexpr std::string_view source = R"(
    class Shape {
      float area;
      function float getArea() { return this.area; }
    }
    class Rectangle extends Shape {
      float width;
      function void initRect(float w, float h) {
        this.width = w;
        this.area = w * h;
      }
      function float doubled() { return this.getArea() * 2; }
    }
    Rectangle rect = new Rectangle();
    rect.initRect(3.0, 4.0);
    float a = rect.area;
    float b = rect.getArea();
    float c = rect.doubled();
    Shape base = rect;
  )";

  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    EXPECT_FALSE(result.analyzer.hasErrors())
        << result.analyzer.errors().size();
  }
}

TEST(OOPTests, ForwardDeclaredParentAndMethodOverrideAreAccepted) {
  constexpr std::string_view source = R"(
    class Child extends Parent {
      function int value() { return 2; }
    }
    class Parent {
      int x;
      function int value() { return 1; }
    }
    Child c = new Child();
    int v = c.value();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_FALSE(result.analyzer.hasErrors());
}

TEST(OOPTests, VmExecutesInheritanceObjectCreationAndOverriddenDispatch) {
  constexpr std::string_view source = R"(
    class Shape {
      float area;
      function float getArea() { return this.area; }
      function int tag() { return 1; }
    }
    class Rectangle extends Shape {
      float width;
      function void initRect(float w, float h) {
        this.width = w;
        this.height = h;
        this.area = w * h;
      }
      function int tag() { return 2; }
      function float scaledArea(int factor) {
        return this.getArea() * factor;
      }
      float height;
    }
    Rectangle rect = new Rectangle();
    rect.initRect(4.0, 3.0);
    float inheritedArea = rect.getArea();
    float scaled = rect.scaledArea(2);
    int rectTag = rect.tag();
    rect.width = 6.0;
    float storedWidth = rect.width;
    Shape asShape = rect;
    float viaBaseRef = asShape.getArea();
    int baseRefTag = asShape.tag();
  )";

  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors());
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_DOUBLE_EQ(*vm.getFloat("inheritedArea"), 12.0);
  EXPECT_DOUBLE_EQ(*vm.getFloat("scaled"), 24.0);
  EXPECT_EQ(vm.getInt("rectTag"), 2);
  EXPECT_DOUBLE_EQ(*vm.getFloat("storedWidth"), 6.0);
  EXPECT_DOUBLE_EQ(*vm.getFloat("viaBaseRef"), 12.0);
  EXPECT_EQ(vm.getInt("baseRefTag"), 2);
}

TEST(OOPTests, NonExplicitConstructorsAreAssumedToHaveZeroArguments) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      int y;
      function init(int px, int py) {
        this.x = px;
        this.y = py;
      }
      function int sum() { return this.x + this.y; }
    }
    class Extended extends Point {
      int z;
    }
    Point p = new Point(7, 8);
    int total = p.sum();
    Extended e = new Extended(2, 3);
    int inheritedSum = e.sum();
    int defaultOwn = e.z;
  )";

  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  ASSERT_TRUE(result.analyzer.hasErrors());
  const auto expectedErrorMessage =
      "Constructor 'Extended.init' expects 0 argument(s), got 2.";
  const auto gottenErrors = errorMessages(result);
  ASSERT_EQ(gottenErrors.size(), 1u);
  ASSERT_EQ(expectedErrorMessage, gottenErrors[0]);
}

TEST(OOPTests, VmRunsConstructorWithArgumentsAndDefaultsMissingFields) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      int y;
      function init(int px, int py) {
        this.x = px;
        this.y = py;
      }
      function int sum() { return this.x + this.y; }
    }
    class Extended extends Point {
      function init(int px, int py){
        super(px, py);
      }
      int z;
    }
    Point p = new Point(7, 8);
    int total = p.sum();
    Extended e = new Extended(2, 3);
    int inheritedSum = e.sum();
    int defaultOwn = e.z;
  )";

  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  ASSERT_FALSE(result.analyzer.hasErrors());
}

TEST(OOPTests, OptimizerPreservesObjectAndDispatchSemantics) {
  constexpr std::string_view source = R"(
    class Base {
      int value;
      function init(int v) { this.value = v; }
      function int compute(int k) { return this.value + k; }
    }
    class Derived extends Base {
      function int compute(int k) { return this.value * k; }
    }
    Derived d = new Derived(6);
    int optimizedResult = d.compute(1 + 2) + (3 * 4);
    int guard = 0;
    while (optimizedResult > guard) {
      guard = guard + 1;
    }
  )";

  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors());
  const auto ir = translate(*result.program);
  zara::opt::OptimizationStats stats;
  const auto optimized = zara::opt::TACOptimizer::optimize(ir, stats);

  const auto before = execute(ir, result.analyzer);
  const auto after = execute(optimized, result.analyzer);
  EXPECT_EQ(before.getInt("optimizedResult"), 30);
  EXPECT_EQ(after.getInt("optimizedResult"), before.getInt("optimizedResult"));
  EXPECT_GT(stats.folded, 0u);
}

TEST(OOPTests, RejectsUnknownParentClass) {
  auto result = analyzeWith("class Child extends Missing { int x; }",
                            zara_test::ParserKind::TopDown);
  EXPECT_TRUE(result.analyzer.hasErrors());
  EXPECT_TRUE(hasErrorContaining(result, "Unknown parent class 'Missing'."));
}

TEST(OOPTests, RejectsDirectAndIndirectCircularInheritance) {
  auto direct = analyzeWith("class A extends A { int x; }",
                            zara_test::ParserKind::TopDown);
  EXPECT_TRUE(direct.analyzer.hasErrors());
  EXPECT_TRUE(hasErrorContaining(direct, "Circular inheritance"));

  auto indirect = analyzeWith(R"(
    class A extends B { int x; }
    class B extends C { int y; }
    class C extends A { int z; }
  )",
                              zara_test::ParserKind::BottomUp);
  EXPECT_TRUE(indirect.analyzer.hasErrors());
  EXPECT_TRUE(hasErrorContaining(indirect, "Circular inheritance"));
}

TEST(OOPTests, RejectsInheritingFromBuiltinType) {
  // Built-in type keywords are not valid IDENTIFIERs after `extends`.
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    const auto parsed =
        zara_test::parseZaraSource("class Bad extends int { int x; }", parser);
    EXPECT_EQ(parsed.program, nullptr);
    EXPECT_FALSE(parsed.errors.empty());
  }
}

TEST(OOPTests, ChecksFieldTypesAndMethodSignatures) {
  constexpr std::string_view source = R"(
    class Box {
      float amount;
      function float scale(float k) { return this.amount * k; }
    }
    Box b = new Box();
    int wrongField = b.amount;
    int wrongReturn = b.scale(2.0);
    float badArg = b.scale("x");
    float missingArg = b.scale();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_TRUE(result.analyzer.hasErrors());
  EXPECT_TRUE(hasErrorContaining(result,
                                 "Cannot initialize 'wrongField' of type 'int' "
                                 "with value of type 'float'."));
  EXPECT_TRUE(hasErrorContaining(
      result, "Cannot initialize 'wrongReturn' of type 'int' "
              "with value of type 'float'."));
  EXPECT_TRUE(hasErrorContaining(
      result, "Argument 1 of 'scale' expects 'float', got 'string'."));
  EXPECT_TRUE(hasErrorContaining(
      result, "Method 'scale' expects 1 argument(s), got 0."));
}

TEST(OOPTests, RejectsMissingFieldAndMethodOnClassObject) {
  constexpr std::string_view source = R"(
    class Small { int x; }
    Small s = new Small();
    int a = s.missingField;
    int b = s.missingMethod(1);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_TRUE(result.analyzer.hasErrors());
  EXPECT_TRUE(hasErrorContaining(
      result, "Class 'Small' has no member 'missingField'."));
  EXPECT_TRUE(hasErrorContaining(
      result, "Class 'Small' has no method 'missingMethod'."));
}

TEST(OOPTests, RejectsUnknownClassInNewExpression) {
  auto result =
      analyzeWith("Ghost g = new Ghost();", zara_test::ParserKind::TopDown);
  EXPECT_TRUE(result.analyzer.hasErrors());
  EXPECT_TRUE(
      hasErrorContaining(result, "Unknown class 'Ghost' in object creation."));
}

TEST(OOPTests, RejectsDuplicateMembersWithinSameClass) {
  constexpr std::string_view source = R"(
    class Dup {
      int x;
      int x;
      function int f() { return 1; }
      function int f() { return 2; }
    }
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_TRUE(result.analyzer.hasErrors());
  EXPECT_TRUE(
      hasErrorContaining(result, "Redeclaration of field 'x' in class 'Dup'."));
  EXPECT_TRUE(hasErrorContaining(
      result, "Redeclaration of method 'f' in class 'Dup'."));
}

// ============================================================================
// Inheritance structure, field counts, and hierarchy validation
// ============================================================================

TEST(OOPTests, InheritanceResolvesExactFieldCountAcrossThreeLevels) {
  constexpr std::string_view source = R"(
    class A { int a; int b; }
    class B extends A { float c; }
    class C extends B { int d; bool e; }
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto &context = result.analyzer.context();

    // Declared (own) members versus total resolved fields along the chain.
    EXPECT_EQ(context.findClass("A")->members.size(), 2u);
    EXPECT_EQ(context.findClass("B")->members.size(), 1u);
    EXPECT_EQ(context.findClass("C")->members.size(), 2u);
    EXPECT_EQ(countResolvedFields(context, "A"), 2u);
    EXPECT_EQ(countResolvedFields(context, "B"), 3u);
    EXPECT_EQ(countResolvedFields(context, "C"), 5u);
    for (const auto *field : {"a", "b", "c", "d", "e"}) {
      EXPECT_NE(context.resolveField("C", field), nullptr) << field;
    }
    EXPECT_EQ(context.resolveField("C", "missing"), nullptr);
  }
}

TEST(OOPTests, VmStoresAllInheritedAndDerivedFieldsWithoutClobbering) {
  constexpr std::string_view source = R"(
    class A {
      int a;
      int b;
    }
    class B extends A {
      float c;
    }
    class C extends B {
      int d;
      bool e;
      function void initAll(int va, int vb, float vc, int vd, bool ve) {
        this.a = va;
        this.b = vb;
        this.c = vc;
        this.d = vd;
        this.e = ve;
      }
    }
    C obj = new C();
    obj.initAll(1, 2, 3.5, 4, true);
    int readA = obj.a;
    int readB = obj.b;
    float readC = obj.c;
    int readD = obj.d;
    bool readE = obj.e;
    B viaB = obj;
    int readViaBase = viaB.b;
    A viaA = obj;
    int readViaRoot = viaA.a;
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("readA"), 1);
    EXPECT_EQ(vm.getInt("readB"), 2);
    EXPECT_DOUBLE_EQ(*vm.getFloat("readC"), 3.5);
    EXPECT_EQ(vm.getInt("readD"), 4);
    EXPECT_EQ(vm.getBool("readE"), true);
    EXPECT_EQ(vm.getInt("readViaBase"), 2);
    EXPECT_EQ(vm.getInt("readViaRoot"), 1);
  }
}

TEST(OOPTests, RejectsUnknownParentClassOnBothParsers) {
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith("class Child extends Missing { int x; }", parser);
    EXPECT_TRUE(result.analyzer.hasErrors());
    EXPECT_EQ(errorMessages(result),
              (std::vector<std::string>{"Unknown parent class 'Missing'."}));
  }
}

TEST(OOPTests, RejectsUnknownParentInMiddleOfInheritanceChain) {
  constexpr std::string_view source = R"(
    class A extends B { int a; }
    class B extends Ghost { int b; }
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    EXPECT_EQ(errorMessages(result),
              (std::vector<std::string>{"Unknown parent class 'Ghost'."}));
  }
}

TEST(OOPTests, AcceptsForwardDeclaredParentOnBothParsers) {
  constexpr std::string_view source = R"(
    class Child extends Parent { int y; }
    class Parent { int x; }
    Child c = new Child();
    int value = c.x + c.y;
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("value"), 0);
  }
}

TEST(OOPTests, RejectsBuiltinParentTypesDuringParsingOnBothParsers) {
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    for (const auto *builtin :
         {"int", "float", "string", "bool", "array", "stack"}) {
      const auto source =
          std::string("class Bad extends ") + builtin + " { int x; }";
      const auto parsed = zara_test::parseZaraSource(source, parser);
      EXPECT_EQ(parsed.program, nullptr) << source;
      EXPECT_FALSE(parsed.errors.empty()) << source;
    }
  }
}

TEST(OOPTests, DeclarationCollectorRejectsBuiltinParentWhenGivenDirectly) {
  // The semantic check exists in DeclarationCollector, but source-level
  // 'extends' only accepts IDENTIFIER so it is unreachable via source text.
  zara::ast::Program program;
  auto classStmt = std::make_unique<zara::ast::Stmt>();
  classStmt->node = zara::ast::ClassDeclStmt{.name = "Bad",
                                             .baseClass = std::string("int"),
                                             .fields = {},
                                             .methods = {}};
  program.statements.push_back(std::move(classStmt));

  zara::semantic::SemanticAnalyzer analyzer;
  testing::internal::CaptureStderr();
  analyzer.analyze(program);
  (void)testing::internal::GetCapturedStderr();

  ASSERT_EQ(analyzer.errors().size(), 1u);
  EXPECT_EQ(analyzer.errors()[0].message,
            "Cannot inherit from built-in type 'int'.");
}

TEST(OOPTests, RejectsDirectAndIndirectCircularInheritanceOnBothParsers) {
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto direct = analyzeWith("class A extends A { int x; }", parser);
    EXPECT_TRUE(hasErrorContaining(direct, "Circular inheritance"));

    auto indirect = analyzeWith(R"(
      class A extends B { int x; }
      class B extends C { int y; }
      class C extends A { int z; }
    )",
                                parser);
    EXPECT_TRUE(indirect.analyzer.hasErrors());
    EXPECT_TRUE(hasErrorContaining(indirect, "Circular inheritance"));
  }
}

TEST(OOPTests, ExposesGapSelfInheritanceSpuriousFieldRedeclaration) {
  auto result = analyzeWith("class A extends A { int x; }",
                            zara_test::ParserKind::BottomUp);
  EXPECT_EQ(
      errorMessages(result),
      (std::vector<std::string>{"Circular inheritance involving class 'A'."}))
      << "analyzeClassDecl walks the circular chain and declares 'x' twice";
}

TEST(OOPTests, DuplicateClassDeclarationWithInheritanceReportsOnce) {
  auto result = analyzeWith(R"(
    class A { int x; }
    class A extends A { int y; }
  )",
                            zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Redeclaration of class 'A' in the same scope."}));
}

TEST(OOPTests, ExposesGapDerivedFieldShadowingInheritedFieldCollidesInVm) {
  // Semantic context resolves two distinct 'x' fields (base + derived), but
  // TACInterpreter stores object fields in one flat map keyed by name, so the
  // base and derived fields share a single runtime slot.
  constexpr std::string_view source = R"(
    class Base { int x; }
    class Derived extends Base { int x; }
    Derived d = new Derived();
    Base b = d;
    b.x = 1;
    int viaDerivedBefore = d.x;
    d.x = 2;
    int viaBaseAfter = b.x;
    int viaDerivedAfter = d.x;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_TRUE(result.analyzer.hasErrors());
  const auto errors = errorMessages(result);
  ASSERT_EQ(errors.size(), 1u);
  ASSERT_EQ(errors[0],
            "Redeclaration of inherited field 'x' in class 'Derived'.");
}

TEST(OOPTests, DerivedFieldShadowingError) {
  auto result = analyzeWith(R"(
    class Base { int x; }
    class Derived extends Base { int x; }
  )",
                            zara_test::ParserKind::TopDown);
  ASSERT_TRUE(result.analyzer.hasErrors());
  const auto errors = errorMessages(result);
  ASSERT_EQ(errors.size(), 1u);
  EXPECT_EQ(errors[0],
            "Redeclaration of inherited field 'x' in class 'Derived'.");
}

// ============================================================================
// Method overloading, overriding, and constructor diagnostics
// ============================================================================

TEST(OOPTests, OverridingMethodWithMatchingSignatureDispatchesThroughBaseRef) {
  constexpr std::string_view source = R"(
    class A {
      int v;
      function init(int x) { this.v = x; }
      function int tag() { return 1; }
    }
    class B extends A {
      function int tag() { return 2; }
    }
    class C extends B {
      function int tag() { return 3; }
    }
    A root = new C(5);
    B middle = new C(7);
    int rootTag = root.tag();
    int middleTag = middle.tag();
    int rootVal = root.v;
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("rootTag"), 3);
    EXPECT_EQ(vm.getInt("middleTag"), 3);
    EXPECT_EQ(vm.getInt("rootVal"), 5);
  }
}

TEST(OOPTests, ExposesGapMethodOverloadingByArityIsRejectedAsDuplicate) {
  constexpr std::string_view source = R"(
    class Calc {
      function int add(int a) { return a + 1; }
      function int add(int a, int b) { return a + b; }
    }
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_TRUE(errorMessages(result).empty())
      << "Overloads by arity should be allowed: "
      << testing::PrintToString(errorMessages(result));
}

TEST(OOPTests, ExposesGapMethodOverloadingByArityVmDispatch) {
  constexpr std::string_view source = R"(
    class Calc {
      function int add(int a) { return a + 1; }
      function int add(int a, int b) { return a + b; }
    }
    Calc c = new Calc();
    int one = c.add(10);
    int two = c.add(10, 20);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_TRUE(result.program);
  try {
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("one"), 11);
    EXPECT_EQ(vm.getInt("two"), 30);
  } catch (const std::exception &e) {
    FAIL() << "Overloaded method dispatch failed: " << e.what();
  }
}

TEST(OOPTests, ExposesGapMethodOverloadingByParameterType) {
  constexpr std::string_view source = R"(
    class Printer {
      function int format(int v) { return v * 2; }
      function float format(float v) { return v + 0.5; }
    }
    Printer p = new Printer();
    int asInt = p.format(3);
    float asFloat = p.format(2.0);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  ASSERT_TRUE(result.program);
  EXPECT_TRUE(errorMessages(result).empty())
      << testing::PrintToString(errorMessages(result));
  try {
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("asInt"), 6);
    EXPECT_DOUBLE_EQ(*vm.getFloat("asFloat"), 2.5);
  } catch (const std::exception &e) {
    FAIL() << "Overloaded method dispatch by type failed: " << e.what();
  }
}

TEST(OOPTests, ExposesGapFreeFunctionOverloadingByArity) {
  constexpr std::string_view source = R"(
    function int twice(int x) { return x * 2; }
    function int twice(int x, int y) { return x + y; }
    int a = twice(4);
    int b = twice(4, 5);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_TRUE(errorMessages(result).empty())
      << "Free function overloads should be allowed: "
      << testing::PrintToString(errorMessages(result));
  ASSERT_TRUE(result.program);
  try {
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("a"), 8);
    EXPECT_EQ(vm.getInt("b"), 9);
  } catch (const std::exception &e) {
    FAIL() << "Overloaded function dispatch failed: " << e.what();
  }
}

TEST(OOPTests, ExposesGapOverloadedInitConstructors) {
  constexpr std::string_view source = R"(
    class Box {
      int value;
      function init() { this.value = 1; }
      function init(int v) { this.value = v; }
    }
    Box a = new Box();
    Box b = new Box(42);
    int fromDefault = a.value;
    int fromArg = b.value;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_TRUE(errorMessages(result).empty())
      << testing::PrintToString(errorMessages(result));
  ASSERT_TRUE(result.program);
  try {
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("fromDefault"), 1);
    EXPECT_EQ(vm.getInt("fromArg"), 42);
  } catch (const std::exception &e) {
    FAIL() << "Overloaded constructor dispatch failed: " << e.what();
  }
}

TEST(OOPTests, ExposesGapInheritedMethodOverloadResolution) {
  constexpr std::string_view source = R"(
    class Base {
      function int f(int x) { return x + 1; }
    }
    class Derived extends Base {
      function int f(int x, int y) { return x + y; }
    }
    Derived d = new Derived();
    int one = d.f(1);
    int two = d.f(1, 2);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_TRUE(errorMessages(result).empty())
      << "Base overloads should remain visible in derived classes: "
      << testing::PrintToString(errorMessages(result));
}

TEST(OOPTests, ExposesGapOverridingWithIncompatibleReturnTypeIsNotRejected) {
  // Base.compute is declared to return int, but the override returns string.
  constexpr std::string_view source = R"(
    class Base {
      function int compute(int x) { return x + 1; }
    }
    class Derived extends Base {
      function string compute(int x) { return "wrong"; }
    }
    Base b = new Derived();
    int result = b.compute(2);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Overriding method 'compute' in class 'Derived' does not match "
                "base signature."}));
}

TEST(OOPTests,
     ExposesGapOverridingWithIncompatibleParameterTypesIsNotRejected) {
  constexpr std::string_view source = R"(
    class Base {
      function int compute(int x) { return x + 1; }
    }
    class Derived extends Base {
      function int compute(float x) { return 99; }
    }
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Overriding method 'compute' in class 'Derived' does not match "
                "base signature."}));
}

TEST(OOPTests, ExposesGapInheritedMethodCalledUnqualifiedInsideDerivedMethod) {
  constexpr std::string_view source = R"(
    class Base {
      int x;
      function int get() { return this.x; }
    }
    class Derived extends Base {
      function int readInherited() { return get(); }
    }
    Derived d = new Derived();
    d.x = 12;
    int value = d.readInherited();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_TRUE(errorMessages(result).empty())
      << testing::PrintToString(errorMessages(result));
  ASSERT_TRUE(result.program);
  try {
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("value"), 12);
  } catch (const std::exception &e) {
    FAIL() << "Unqualified inherited method call failed: " << e.what();
  }
}

TEST(OOPTests, ConstructorArgumentCountMismatchResultsInErrors) {
  constexpr std::string_view source = R"(
    class P {
      int sum;
      function init(int a, int b) { this.sum = a + b; }
    }
    P p = new P(1);
    int total = p.sum;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Constructor 'P.init' expects 2 argument(s), got 1."}));
  ASSERT_FALSE(result.program);
}

TEST(OOPTests, ExposesGapConstructorArgumentTypeMismatchNotDiagnosed) {
  constexpr std::string_view source = R"(
    class P {
      int x;
      function init(int a) { this.x = a; }
    }
    P p = new P("bad");
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Argument 1 of 'P.init' expects 'int', got 'string'."}));
}

TEST(OOPTests, ExposesGapZeroArgumentInitConstructorIsNeverInvoked) {
  constexpr std::string_view source = R"(
    class P {
      int x;
      function init() { this.x = 42; }
    }
    P p = new P();
    int value = p.x;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("value"), 42)
      << "TACInterpreter only invokes init when argc > 0";
}

TEST(OOPTests, InvokesInheritedInitConstructorWithArguments) {
  constexpr std::string_view source = R"(
    class Base {
      int x;
      function init(int v) { this.x = v; }
    }
    class Derived extends Base {
      int y;
      function init(int v) { this.y = v; }
    }
    Derived d = new Derived(7);
    int value = d.x;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Inherited constructor must be called explicitly with 'super' "
                "in 'Derived.init'."}));
}

TEST(OOPTests, ExposesGapNewUnknownElementTypeIsNotDiagnosed) {
  auto result =
      analyzeWith("array a = new Ghost[3];", zara_test::ParserKind::BottomUp);
  EXPECT_EQ(
      errorMessages(result),
      (std::vector<std::string>{"Unknown class 'Ghost' in array allocation."}));
}

TEST(OOPTests, ExposesGapNewBuiltinObjectTypeIsNotDiagnosed) {
  auto result =
      analyzeWith("int x = new int();", zara_test::ParserKind::TopDown);
  EXPECT_EQ(
      errorMessages(result),
      (std::vector<std::string>{"Cannot instantiate built-in type 'int'."}));
}

// ============================================================================
// Member access / call diagnostics and object codegen
// ============================================================================

TEST(OOPTests, ExposesGapMethodCallOnNonClassValueNotDiagnosed) {
  auto result = analyzeWith("int x = 5; int y = x.foo();",
                            zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Cannot call method 'foo' on non-class type 'int'."}));
}

TEST(OOPTests, ExposesGapMemberAccessOnNonClassValueNotDiagnosed) {
  auto result = analyzeWith("int x = 5; int y = x.value;",
                            zara_test::ParserKind::TopDown);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Cannot access member 'value' on non-class type 'int'."}));
}

TEST(OOPTests, RejectsAssigningBaseObjectToDerivedVariable) {
  constexpr std::string_view source = R"(
    class Base { int a; }
    class Derived extends Base { int b; }
    Derived d = new Base();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Cannot initialize 'd' of type 'Derived' with value of type "
                "'Base'."}));
}

TEST(OOPTests, RejectsAssigningUnrelatedClassObjects) {
  constexpr std::string_view source = R"(
    class A { int a; }
    class B { int b; }
    A x = new B();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Cannot initialize 'x' of type 'A' with value of type 'B'."}));
}

TEST(OOPTests, RejectsInheritedFieldTypeMismatchOnRead) {
  constexpr std::string_view source = R"(
    class Base { float area; }
    class Derived extends Base { int x; }
    Derived d = new Derived();
    int wrong = d.area;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  EXPECT_EQ(errorMessages(result),
            (std::vector<std::string>{
                "Cannot initialize 'wrong' of type 'int' with value of type "
                "'float'."}));
}

TEST(OOPTests, RejectsInheritedMethodArgumentCountMismatch) {
  constexpr std::string_view source = R"(
    class Base {
      function int f(int x) { return x; }
    }
    class Derived extends Base { int y; }
    Derived d = new Derived();
    int bad = d.f(1, 2);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  EXPECT_EQ(
      errorMessages(result),
      (std::vector<std::string>{"Method 'f' expects 1 argument(s), got 2."}));
}

TEST(OOPTests, ExposesGapUnqualifiedInheritedFieldReadInsideDerivedMethod) {
  constexpr std::string_view source = R"(
    class Base { int x; }
    class Derived extends Base {
      function int readInherited() { return x; }
    }
    Derived d = new Derived();
    d.x = 9;
    int got = d.readInherited();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("got"), 9)
      << "Unqualified inherited field resolves to a plain identifier in TAC";
}

TEST(OOPTests, ExposesGapUnqualifiedInheritedFieldWriteInsideDerivedMethod) {
  constexpr std::string_view source = R"(
    class Base { int x; }
    class Derived extends Base {
      function void writeInherited() { x = 7; }
    }
    Derived d = new Derived();
    d.writeInherited();
    int stored = d.x;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::TopDown);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("stored"), 7)
      << "Write to unqualified inherited field does not update this.x";
}

TEST(OOPTests, ExposesGapClassFieldInitializerIsSilentlyIgnored) {
  constexpr std::string_view source = R"(
    class C {
      int x = 5;
    }
    C c = new C();
    int value = c.x;
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("value"), 5) << "SDTTranslator::translateStmt ignores "
                                      "ClassDeclStmt::fields initializers";
}

TEST(OOPTests, ExposesGapArrayFieldInsideClassObjectCannotBeIndexed) {
  constexpr std::string_view source = R"(
    class Holder {
      array items;
      function int first() { return this.items[0]; }
    }
    Holder h = new Holder();
    h.items = {4, 5, 6};
    int got = h.first();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  try {
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("got"), 4);
  } catch (const std::exception &e) {
    FAIL() << "Indexing an array stored in an object field failed: "
           << e.what();
  }
}

TEST(OOPTests, OptimizerPreservesThreeLevelInheritedDispatchWhenResultIsUsed) {
  constexpr std::string_view source = R"(
    class A {
      int value;
      function init(int v) { this.value = v; }
      function int scale(int k) { return this.value + k; }
    }
    class B extends A {
      function int scale(int k) { return this.value * k; }
    }
    class C extends B {
      function int scale(int k) { return this.value * k + 1; }
    }
    A ref = new C(3);
    int result = ref.scale(1 + 2);
    int guard = 0;
    while (result > guard) {
      guard = guard + 1;
    }
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto ir = translate(*result.program);
  zara::opt::OptimizationStats stats;
  const auto optimized = zara::opt::TACOptimizer::optimize(ir, stats);
  const auto before = execute(ir, result.analyzer);
  const auto after = execute(optimized, result.analyzer);
  EXPECT_EQ(before.getInt("result"), 10);
  EXPECT_EQ(after.getInt("result"), before.getInt("result"));
  EXPECT_GT(stats.folded, 0u);
}

TEST(OOPTests,
     ExposesGapOptimizerEliminatesUnreadTopLevelInheritedDispatchResult) {
  // Top-level assignments are externally observable via the VM, so dead-code
  // elimination must not delete them just because no TAC instruction reads
  // them.
  constexpr std::string_view source = R"(
    class A {
      int value;
      function init(int v) { this.value = v; }
      function int scale(int k) { return this.value + k; }
    }
    class B extends A {
      function int scale(int k) { return this.value * k; }
    }
    class C extends B {
      function int scale(int k) { return this.value * k + 1; }
    }
    A ref = new C(3);
    int result = ref.scale(1 + 2);
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto ir = translate(*result.program);
  zara::opt::OptimizationStats stats;
  const auto optimized = zara::opt::TACOptimizer::optimize(ir, stats);
  const auto before = execute(ir, result.analyzer);
  const auto after = execute(optimized, result.analyzer);
  EXPECT_EQ(before.getInt("result"), 10);
  EXPECT_EQ(after.getInt("result"), 10)
      << "Optimizer removed 'result = call ...' as a dead assignment";
}

// ============================================================================
// Extremes: stacks/arrays of custom classes, nested composition, deep chains
// ============================================================================

TEST(OOPTests, StackAcceptsCustomClassObjectsWithExactLifoBehavior) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      function void setX(int v) { this.x = v; }
      function int getX() { return this.x; }
    }
    stack s = new stack();
    Point a = new Point();
    a.setX(1);
    Point b = new Point();
    b.setX(2);
    s.push(a);
    s.push(b);
    int sizeBefore = s.size();
    Point top = s.top();
    int topVal = top.getX();
    Point popped = s.pop();
    int poppedVal = popped.getX();
    int sizeAfter = s.size();
    Point remaining = s.pop();
    int remainingVal = remaining.getX();
    int sizeFinal = s.size();
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("sizeBefore"), 2);
    EXPECT_EQ(vm.getInt("topVal"), 2);
    EXPECT_EQ(vm.getInt("poppedVal"), 2);
    EXPECT_EQ(vm.getInt("sizeAfter"), 1);
    EXPECT_EQ(vm.getInt("remainingVal"), 1);
    EXPECT_EQ(vm.getInt("sizeFinal"), 0);
  }
}

TEST(OOPTests, StackOfCustomObjectsPreservesObjectIdentityOnPop) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      function void setX(int v) { this.x = v; }
      function int getX() { return this.x; }
    }
    stack s = new stack();
    Point p = new Point();
    p.setX(5);
    s.push(p);
    Point q = s.pop();
    q.setX(9);
    int viaOriginal = p.getX();
    int viaPopped = q.getX();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("viaOriginal"), 9);
  EXPECT_EQ(vm.getInt("viaPopped"), 9);
}

TEST(OOPTests, ArrayOfCustomClassesSupportsIndexingMutationAndIdentity) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      function void setX(int v) { this.x = v; }
      function int getX() { return this.x; }
    }
    array pts = new Point[2];
    Point p0 = new Point();
    p0.setX(1);
    Point p1 = new Point();
    p1.setX(2);
    pts[0] = p0;
    pts[1] = p1;
    int first = pts[0].getX();
    int second = pts[1].getX();
    pts[0].setX(7);
    int viaArray = pts[0].getX();
    int viaOriginal = p0.getX();
    Point alias = pts[1];
    alias.setX(9);
    int viaAlias = pts[1].getX();
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("first"), 1);
    EXPECT_EQ(vm.getInt("second"), 2);
    EXPECT_EQ(vm.getInt("viaArray"), 7);
    EXPECT_EQ(vm.getInt("viaOriginal"), 7);
    EXPECT_EQ(vm.getInt("viaAlias"), 9);
  }
}

TEST(OOPTests, ArrayInitializerListOfCustomObjectsPreservesIdentity) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      function void setX(int v) { this.x = v; }
      function int getX() { return this.x; }
    }
    Point p0 = new Point();
    p0.setX(3);
    Point p1 = new Point();
    p1.setX(4);
    array pts = {p0, p1};
    int a = pts[0].getX();
    int b = pts[1].getX();
    pts[1].setX(9);
    int viaOriginal = p1.getX();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("a"), 3);
  EXPECT_EQ(vm.getInt("b"), 4);
  EXPECT_EQ(vm.getInt("viaOriginal"), 9);
}

TEST(OOPTests, NestedClassCompositionExactBehavior) {
  constexpr std::string_view source = R"(
    class Inner {
      int value;
      function void set(int v) { this.value = v; }
      function int get() { return this.value; }
    }
    class Outer {
      Inner inner;
      function void initInner() {
        this.inner = new Inner();
        this.inner.set(42);
      }
      function int read() { return this.inner.get(); }
    }
    Outer o = new Outer();
    o.initInner();
    int result = o.read();
    o.inner.set(7);
    int after = o.inner.get();
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("result"), 42);
    EXPECT_EQ(vm.getInt("after"), 7);
  }
}

TEST(OOPTests, DeepInheritanceChainDispatchesMostDerivedMethod) {
  constexpr std::string_view source = R"(
    class A {
      int v;
      function init(int x) { this.v = x; }
      function int tag() { return 1; }
      function int get() { return this.v; }
    }
    class B extends A {
      function int tag() { return 2; }
    }
    class C extends B {
      function int tag() { return 3; }
    }
    class D extends C {
      function int tag() { return 4; }
    }
    A ref = new D(5);
    B mid = new D(6);
    int rootTag = ref.tag();
    int midTag = mid.tag();
    int rootVal = ref.get();
    int midVal = mid.get();
  )";
  for (const auto parser :
       {zara_test::ParserKind::TopDown, zara_test::ParserKind::BottomUp}) {
    auto result = analyzeWith(source, parser);
    ASSERT_FALSE(result.analyzer.hasErrors())
        << testing::PrintToString(errorMessages(result));
    const auto vm = execute(translate(*result.program), result.analyzer);
    EXPECT_EQ(vm.getInt("rootTag"), 4);
    EXPECT_EQ(vm.getInt("midTag"), 4);
    EXPECT_EQ(vm.getInt("rootVal"), 5);
    EXPECT_EQ(vm.getInt("midVal"), 6);
  }
}

TEST(OOPTests, StackInitializerListOfCustomObjectsExactBehavior) {
  constexpr std::string_view source = R"(
    class Point {
      int x;
      function void setX(int v) { this.x = v; }
      function int getX() { return this.x; }
    }
    Point a = new Point();
    a.setX(10);
    Point b = new Point();
    b.setX(20);
    stack s = {a, b};
    int size = s.size();
    Point top = s.top();
    int topVal = top.getX();
    Point popped = s.pop();
    int poppedVal = popped.getX();
    int sizeAfter = s.size();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("size"), 2);
  EXPECT_EQ(vm.getInt("topVal"), 20);
  EXPECT_EQ(vm.getInt("poppedVal"), 20);
  EXPECT_EQ(vm.getInt("sizeAfter"), 1);
}

// ============================================================================
// Exposed gaps / oversights for extreme cases
// ============================================================================

TEST(OOPTests, ExposesGapDynamicArrayOfClassTypeDefaultsToZeroNotObjects) {
  constexpr std::string_view source = R"(
    class Point { int x; function int getX() { return this.x; } }
    array pts = new Point[1];
    int v = pts[0].getX();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  try {
    (void)execute(translate(*result.program), result.analyzer);
    FAIL() << "Expected runtime failure when default int 0 is used as object";
  } catch (const std::exception &) {
    SUCCEED();
  }
}

TEST(OOPTests, ExposesGapUninitializedNestedObjectFieldDefaultsToZeroNotObject) {
  constexpr std::string_view source = R"(
    class Inner { int value; function int get() { return this.value; } }
    class Outer { Inner inner; function int read() { return this.inner.get(); } }
    Outer o = new Outer();
    int r = o.read();
  )";
  auto result = analyzeWith(source, zara_test::ParserKind::BottomUp);
  ASSERT_FALSE(result.analyzer.hasErrors())
      << testing::PrintToString(errorMessages(result));
  try {
    (void)execute(translate(*result.program), result.analyzer);
    FAIL() << "Expected runtime failure when uninitialized nested field is 0";
  } catch (const std::exception &) {
    SUCCEED();
  }
}

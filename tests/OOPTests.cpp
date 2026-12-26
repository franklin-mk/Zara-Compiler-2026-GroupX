#include <gtest/gtest.h>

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
    result.program = std::move(parsed.program);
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

[[nodiscard]] std::vector<zara::sdt::IRInstruction>
translate(const zara::ast::Program &program) {
  zara::sdt::SDTTranslator translator;
  return translator.translate(program).code;
}

[[nodiscard]] zara::codegen::TACInterpreter execute(
    const std::vector<zara::sdt::IRInstruction> &code,
    const zara::semantic::SemanticAnalyzer &analyzer) {
  zara::codegen::TACInterpreter vm;
  vm.execute(code, analyzer.context().classHierarchy());
  return vm;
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
    EXPECT_FALSE(result.analyzer.hasErrors()) << result.analyzer.errors().size();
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
  const auto vm = execute(translate(*result.program), result.analyzer);
  EXPECT_EQ(vm.getInt("total"), 15);
  EXPECT_EQ(vm.getInt("inheritedSum"), 5);
  // Uninitialized fields (including inherited ones) default to zero.
  EXPECT_EQ(vm.getInt("defaultOwn"), 0);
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
  EXPECT_TRUE(hasErrorContaining(result,
                                 "Cannot initialize 'wrongReturn' of type 'int' "
                                 "with value of type 'float'."));
  EXPECT_TRUE(hasErrorContaining(result, "Argument 1 of 'scale' expects 'float', got 'string'."));
  EXPECT_TRUE(hasErrorContaining(result, "Method 'scale' expects 1 argument(s), got 0."));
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
  EXPECT_TRUE(hasErrorContaining(result, "Class 'Small' has no member 'missingField'."));
  EXPECT_TRUE(hasErrorContaining(result, "Class 'Small' has no method 'missingMethod'."));
}

TEST(OOPTests, RejectsUnknownClassInNewExpression) {
  auto result = analyzeWith("Ghost g = new Ghost();",
                            zara_test::ParserKind::TopDown);
  EXPECT_TRUE(result.analyzer.hasErrors());
  EXPECT_TRUE(hasErrorContaining(result, "Unknown class 'Ghost' in object creation."));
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
  EXPECT_TRUE(hasErrorContaining(result, "Redeclaration of field 'x' in class 'Dup'."));
  EXPECT_TRUE(hasErrorContaining(result, "Redeclaration of method 'f' in class 'Dup'."));
}

#include <gtest/gtest.h>

#include "ParserTestHelpers.hpp"

namespace {

using zara::ast::AssignExpr;
using zara::ast::BinaryExpr;
using zara::ast::ExprStmt;
using zara::ast::IdentifierExpr;
using zara::ast::OperatorType;
using zara::ast::UnaryExpr;
using zara_test::expectInvalidParse;
using zara_test::expectValidParse;
using zara_test::parseSingleExpressionSExpr;

TEST(ParserPrecedenceTest, MultiplicationAndDivisionBindTighterThanAddSub) {
  EXPECT_EQ(parseSingleExpressionSExpr("a + b * c"), "(+ a (* b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a * b + c"), "(+ (* a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a - b * c"), "(- a (* b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a * b - c"), "(- (* a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a + b / c"), "(+ a (/ b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a / b + c"), "(+ (/ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a - b / c"), "(- a (/ b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a / b - c"), "(- (/ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a + b * c - d / e"),
            "(- (+ a (* b c)) (/ d e))");
  EXPECT_EQ(parseSingleExpressionSExpr("a * b + c * d - e / f"),
            "(- (+ (* a b) (* c d)) (/ e f))");
}

TEST(ParserPrecedenceTest, ParenthesesOverrideEveryPrecedenceLevel) {
  EXPECT_EQ(parseSingleExpressionSExpr("(a + b) * c"), "(* (+ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a * (b + c)"), "(* a (+ b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("(a + b) / (c - d)"),
            "(/ (+ a b) (- c d))");
  EXPECT_EQ(parseSingleExpressionSExpr("((a + b))"), "(+ a b)");
  EXPECT_EQ(parseSingleExpressionSExpr("(a > b) + c"), "(+ (> a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("(a == b) > c"), "(> (== a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("(a = b) == c"), "(== (= a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a = (b = 1) + (c = 2) * 3"),
            "(= a (+ (= b 1) (* (= c 2) 3)))");
}

TEST(ParserPrecedenceTest, AdditiveOperatorsAreLeftAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("a + b + c"), "(+ (+ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a - b - c"), "(- (- a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("10 - 3 - 2 - 1"),
            "(- (- (- 10 3) 2) 1)");
  EXPECT_EQ(parseSingleExpressionSExpr("a + b - c + d"),
            "(+ (- (+ a b) c) d)");
  EXPECT_EQ(parseSingleExpressionSExpr("a - b + c - d"),
            "(- (+ (- a b) c) d)");
  EXPECT_EQ(parseSingleExpressionSExpr("a - (b - c)"), "(- a (- b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a - (b + c)"), "(- a (+ b c))");
}

TEST(ParserPrecedenceTest, MultiplicativeOperatorsAreLeftAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("a * b * c"), "(* (* a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a / b / c"), "(/ (/ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("24 / 4 / 2"), "(/ (/ 24 4) 2)");
  EXPECT_EQ(parseSingleExpressionSExpr("a / b * c"), "(* (/ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a * b / c * d / e"),
            "(/ (* (/ (* a b) c) d) e)");
  EXPECT_EQ(parseSingleExpressionSExpr("a / (b * c)"), "(/ a (* b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a / (b / c)"), "(/ a (/ b c))");
}

TEST(ParserPrecedenceTest,
     UnaryOperatorsBindTighterThanMultiplicativeAndAreRightAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("-a"), "(- a)");
  EXPECT_EQ(parseSingleExpressionSExpr("+a"), "(+ a)");
  EXPECT_EQ(parseSingleExpressionSExpr("--a"), "(- (- a))");
  EXPECT_EQ(parseSingleExpressionSExpr("++a"), "(+ (+ a))");
  EXPECT_EQ(parseSingleExpressionSExpr("-+a"), "(- (+ a))");
  EXPECT_EQ(parseSingleExpressionSExpr("+-a"), "(+ (- a))");
  EXPECT_EQ(parseSingleExpressionSExpr("---a"), "(- (- (- a)))");
  EXPECT_EQ(parseSingleExpressionSExpr("-+-+a"), "(- (+ (- (+ a))))");
  EXPECT_EQ(parseSingleExpressionSExpr("-a * b"), "(* (- a) b)");
  EXPECT_EQ(parseSingleExpressionSExpr("a * -b"), "(* a (- b))");
  EXPECT_EQ(parseSingleExpressionSExpr("-a / b"), "(/ (- a) b)");
  EXPECT_EQ(parseSingleExpressionSExpr("a / -b"), "(/ a (- b))");
  EXPECT_EQ(parseSingleExpressionSExpr("-a * -b / +c"),
            "(/ (* (- a) (- b)) (+ c))");
  EXPECT_EQ(parseSingleExpressionSExpr("-a + b"), "(+ (- a) b)");
  EXPECT_EQ(parseSingleExpressionSExpr("a - -b"), "(- a (- b))");
  EXPECT_EQ(parseSingleExpressionSExpr("a - - -b"), "(- a (- (- b)))");
  EXPECT_EQ(parseSingleExpressionSExpr("-a > -b"), "(> (- a) (- b))");
  EXPECT_EQ(parseSingleExpressionSExpr("+a == -b"), "(== (+ a) (- b))");
  EXPECT_EQ(parseSingleExpressionSExpr("-(a + b)"), "(- (+ a b))");
  EXPECT_EQ(parseSingleExpressionSExpr("-(a * b)"), "(- (* a b))");
}

TEST(ParserPrecedenceTest, PostfixBindsTighterThanUnaryAndIsLeftAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("a.b.c.d"), "(. (. (. a b) c) d)");
  EXPECT_EQ(parseSingleExpressionSExpr("arr[i][j][k]"),
            "([ ([ ([ arr i) j) k)");
  EXPECT_EQ(parseSingleExpressionSExpr("f(1)(2)(3)"),
            "(call (call (call f 1) 2) 3)");
  EXPECT_EQ(parseSingleExpressionSExpr("obj.method(a, b).value[0]"),
            "([ (. (call (. obj method) a b) value) 0)");
  EXPECT_EQ(parseSingleExpressionSExpr("a.b[0].c(1, 2)[3].d"),
            "(. ([ (call (. ([ (. a b) 0) c) 1 2) 3) d)");
  EXPECT_EQ(parseSingleExpressionSExpr("this.a.b[0]"), "([ (. (. this a) b) 0)");
  EXPECT_EQ(parseSingleExpressionSExpr("new Foo().bar[0]"),
            "([ (. (new Foo) bar) 0)");
  EXPECT_EQ(parseSingleExpressionSExpr("-obj.field.nested"),
            "(- (. (. obj field) nested))");
  EXPECT_EQ(parseSingleExpressionSExpr("+arr[0][1]"), "(+ ([ ([ arr 0) 1))");
  EXPECT_EQ(parseSingleExpressionSExpr("-foo(1)(2)"),
            "(- (call (call foo 1) 2))");
  EXPECT_EQ(parseSingleExpressionSExpr("-new Foo().x"),
            "(- (. (new Foo) x))");
  EXPECT_EQ(parseSingleExpressionSExpr("a.b + c[0] * d(1)"),
            "(+ (. a b) (* ([ c 0) (call d 1)))");
  EXPECT_EQ(parseSingleExpressionSExpr("arr[a = b + c * d]"),
            "([ arr (= a (+ b (* c d))))");
  EXPECT_EQ(parseSingleExpressionSExpr("fn(a + b * c, d > e == f)"),
            "(call fn (+ a (* b c)) (== (> d e) f))");
}

TEST(ParserPrecedenceTest,
     RelationalHasLowerPrecedenceThanAddSubAndIsLeftAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("a + 1 > b * 2"),
            "(> (+ a 1) (* b 2))");
  EXPECT_EQ(parseSingleExpressionSExpr("a - b > c + d"),
            "(> (- a b) (+ c d))");
  EXPECT_EQ(parseSingleExpressionSExpr("a > b + c"), "(> a (+ b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a + b > c"), "(> (+ a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a + b - c > d - e + f"),
            "(> (- (+ a b) c) (+ (- d e) f))");
  EXPECT_EQ(parseSingleExpressionSExpr("a > b > c"), "(> (> a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a > b > c > d"),
            "(> (> (> a b) c) d)");
  EXPECT_EQ(parseSingleExpressionSExpr("a > (b > c)"), "(> a (> b c))");
}

TEST(ParserPrecedenceTest,
     EqualityHasLowerPrecedenceThanRelationalAndIsLeftAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("a > 0 == b > 0"),
            "(== (> a 0) (> b 0))");
  EXPECT_EQ(parseSingleExpressionSExpr("a > b == c"), "(== (> a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a == b > c"), "(== a (> b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a == b == c"), "(== (== a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr("a == b == c == d"),
            "(== (== (== a b) c) d)");
  EXPECT_EQ(parseSingleExpressionSExpr("a == (b == c)"), "(== a (== b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a + 1 == b * 2"),
            "(== (+ a 1) (* b 2))");
  EXPECT_EQ(parseSingleExpressionSExpr("(a == b) > 0"), "(> (== a b) 0)");
}

TEST(ParserPrecedenceTest,
     AssignmentHasLowestPrecedenceAndIsRightAssociative) {
  EXPECT_EQ(parseSingleExpressionSExpr("a = b = c"), "(= a (= b c))");
  EXPECT_EQ(parseSingleExpressionSExpr("a = b = c = d"),
            "(= a (= b (= c d)))");
  EXPECT_EQ(parseSingleExpressionSExpr("a = b = c + d * e"),
            "(= a (= b (+ c (* d e))))");
  EXPECT_EQ(parseSingleExpressionSExpr("a = x == y"), "(= a (== x y))");
  EXPECT_EQ(parseSingleExpressionSExpr("a = x == y == z"),
            "(= a (== (== x y) z))");
  EXPECT_EQ(parseSingleExpressionSExpr("a = x > y"), "(= a (> x y))");
  EXPECT_EQ(parseSingleExpressionSExpr("this.x = obj.y = arr[0] = 1 + 2"),
            "(= (. this x) (= (. obj y) (= ([ arr 0) (+ 1 2))))");
  EXPECT_EQ(parseSingleExpressionSExpr("arr[i = 0] = val = 1"),
            "(= ([ arr (= i 0)) (= val 1))");
}

TEST(ParserPrecedenceTest, FullPrecedenceChainCombined) {
  EXPECT_EQ(
      parseSingleExpressionSExpr(
          "res = -a.x + b[0] * c() > d - 1 == e + 2 > 3"),
      "(= res (== (> (+ (- (. a x)) (* ([ b 0) (call c))) (- d 1)) (> (+ e 2) 3)))");
  EXPECT_EQ(
      parseSingleExpressionSExpr(
          "a = b = c == d > e + f * -g.h[0] == i > j - k / l"),
      "(= a (= b (== (== c (> d (+ e (* f (- ([ (. g h) 0)))))) (> i (- j (/ k l))))))");
}

TEST(ParserPrecedenceTest,
     RejectsInvalidTargetsCausedByPrecedenceAndAssociativity) {
  expectInvalidParse("a + b = c;");
  expectInvalidParse("a * b = c;");
  expectInvalidParse("a > b = c;");
  expectInvalidParse("a == b = c;");
  expectInvalidParse("(a = b) = c;");
  expectInvalidParse("(-a).b;");
  expectInvalidParse("(-a)[0];");
  expectInvalidParse("(-a)();");
}

TEST(ParserPrecedenceTest,
     VerifiesAstOperatorTypesAndTreeShapesForPrecedenceAndAssociativity) {
  ProgramPtr additiveProgram = expectValidParse("a - b - c;");
  ASSERT_NE(additiveProgram, nullptr);
  ASSERT_EQ(additiveProgram->statements.size(), 1u);
  const auto *additiveStmt =
      std::get_if<ExprStmt>(&additiveProgram->statements[0]->node);
  ASSERT_NE(additiveStmt, nullptr);
  const auto *outerSub = std::get_if<BinaryExpr>(&additiveStmt->expression->node);
  ASSERT_NE(outerSub, nullptr);
  EXPECT_EQ(outerSub->operatorType, OperatorType::SUBTRACT);
  const auto *innerSub = std::get_if<BinaryExpr>(&outerSub->left->node);
  const auto *rightIdent = std::get_if<IdentifierExpr>(&outerSub->right->node);
  ASSERT_NE(innerSub, nullptr);
  ASSERT_NE(rightIdent, nullptr);
  EXPECT_EQ(innerSub->operatorType, OperatorType::SUBTRACT);
  EXPECT_EQ(rightIdent->name, "c");

  ProgramPtr assignmentProgram = expectValidParse("a = b = -c;");
  ASSERT_NE(assignmentProgram, nullptr);
  ASSERT_EQ(assignmentProgram->statements.size(), 1u);
  const auto *assignStmt =
      std::get_if<ExprStmt>(&assignmentProgram->statements[0]->node);
  ASSERT_NE(assignStmt, nullptr);
  const auto *outerAssign = std::get_if<AssignExpr>(&assignStmt->expression->node);
  ASSERT_NE(outerAssign, nullptr);
  const auto *lhsA = std::get_if<IdentifierExpr>(&outerAssign->target->node);
  const auto *innerAssign = std::get_if<AssignExpr>(&outerAssign->value->node);
  ASSERT_NE(lhsA, nullptr);
  ASSERT_NE(innerAssign, nullptr);
  EXPECT_EQ(lhsA->name, "a");
  const auto *unaryNeg = std::get_if<UnaryExpr>(&innerAssign->value->node);
  ASSERT_NE(unaryNeg, nullptr);
  EXPECT_EQ(unaryNeg->operatorType, OperatorType::SUBTRACT);
}

TEST(ParserPrecedenceTest, MultilineCommentsDoNotAlterPrecedenceOrAssociativity) {
  EXPECT_EQ(parseSingleExpressionSExpr(
                "a /* + */ + /* * */ b * /* - */ c"),
            "(+ a (* b c))");
  EXPECT_EQ(parseSingleExpressionSExpr(
                "a /* 1 */ - /* 2 */ b /* 3 */ - /* 4 */ c"),
            "(- (- a b) c)");
  EXPECT_EQ(parseSingleExpressionSExpr(
                "a /* 1 */ = /* 2 */ b /* 3 */ = /* 4 */ c"),
            "(= a (= b c))");
}

} // namespace

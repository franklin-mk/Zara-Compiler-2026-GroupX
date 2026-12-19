#include <gtest/gtest.h>

#include "ParserTestHelpers.hpp"

namespace {

using zara_test::ParseTestOutcome;
using zara_test::ParserKind;
using zara_test::parseZaraSource;

struct ErrorCase {
  const char *name;
  const char *source;
};

void expectSameErrors(const ErrorCase &tc) {
  SCOPED_TRACE(tc.name);
  SCOPED_TRACE(tc.source);

  const ParseTestOutcome td = parseZaraSource(tc.source, ParserKind::TopDown);
  const ParseTestOutcome bu = parseZaraSource(tc.source, ParserKind::BottomUp);

  ASSERT_TRUE(td.lexSucceeded) << "TD lexer failed";
  ASSERT_TRUE(bu.lexSucceeded) << "BU lexer failed";

  EXPECT_EQ(td.program, nullptr) << "TD should reject invalid input";
  EXPECT_EQ(bu.program, nullptr) << "BU should reject invalid input";

  ASSERT_EQ(td.errors.size(), bu.errors.size())
      << "Error count differs (TD vs BU)";

  for (size_t i = 0; i < td.errors.size(); ++i) {
    SCOPED_TRACE(std::string("error[") + std::to_string(i) + "]");
    EXPECT_EQ(td.errors[i].line, bu.errors[i].line);
    EXPECT_EQ(td.errors[i].column, bu.errors[i].column);
    EXPECT_EQ(td.errors[i].message, bu.errors[i].message);
  }
}

// Cases selected so that both parsers report the same error list (same
// count, locations, and messages) for the same invalid input.
const ErrorCase kCases[] = {
    {"missing_semicolon_var_decl", "int x = 5"},
    {"missing_semicolon_expr_stmt", "x = 1 + 2"},
    {"missing_semicolon_return", "return 0"},
    {"missing_semicolon_do_while", "do { x = 1; } while (x > 0)"},
    {"expected_expression_in_var_init", "int x = ;"},
    {"expected_expression_unary_star", "int x = * 5;"},
    {"expected_expression_unary_slash", "int x = / 5;"},
    {"expected_expression_unary_gt", "int x = > 5;"},
    {"expected_expression_unary_eq", "int x = == 5;"},
    {"expected_expression_empty_paren", "int x = ();"},
    {"expected_expression_after_comma_call", "foo(1, );"},
    {"invalid_assignment_target_literal", "1 = 2;"},
    {"invalid_assignment_target_string", "\"hello\" = x;"},
    {"invalid_assignment_target_paren", "(a + b) = 5;"},
    {"invalid_assignment_target_call", "foo() = 5;"},
    {"invalid_assignment_target_this", "this = x;"},
    {"invalid_assignment_target_unary", "-a = 5;"},
    {"missing_rparen_call", "foo(1, 2;"},
    {"missing_rparen_expr", "int x = (1 + 2;"},
    {"missing_rbrace_block", "if (x > 0) { x = 1;"},
    {"missing_rbrace_block_only", "{ int x = 1;"},
    {"missing_rbracket_index", "int x = arr[0;"},
    {"missing_semicolon_after_return_in_fn", "function int f() { return 1 }"},
    {"missing_while_after_do_body", "do { x = 1; }"},
    {"missing_condition_in_for", "for (int i = 0; i > 0) {}"},
    {"expected_property_after_dot", "a.;"},
    {"expected_type_name_new", "new;"},
    {"expected_lparen_or_bracket_new", "new int;"},
    {"missing_rparen_new_args", "new Point(;"},
    {"missing_rbracket_new_array", "new array[];"},
    {"if_missing_body_after_condition", "if (x > 0)"},
    {"do_while_empty_condition", "do { x = 1; } while ();"},
    {"missing_lparen_after_if_no_space", "if;"},
    {"missing_lparen_after_if_eof", "if"},
    {"for_missing_rparen_body", "for (int i = 0; i > 0; i = i + 1)"},
    {"stray_semicolon", ";"},
    {"invalid_var_decl_no_name", "int;"},
    {"invalid_var_decl_bad_name", "int 123 = 5;"},
    {"class_missing_name", "class {}"},
    {"function_missing_name", "function () {}"},
    {"expected_base_class_after_extends", "class A extends {}"},
    {"member_access_on_non_postfix", ".a;"},
    {"index_on_literal", "123[0];"},
    {"call_on_literal", "123();"},
    {"call_on_string", "\"abc\"();"},
};

TEST(ParserErrorMessages, TopDownAndBottomUpReportSameErrors) {
  for (const auto &tc : kCases) {
    expectSameErrors(tc);
  }
}

// Sanity: a valid program produces no errors from either parser.
TEST(ParserErrorMessages, ValidProgramHasNoErrorsFromEitherParser) {
  const char *src = R"(
    function int add(int a, int b) { return a + b; }
    function int main() { return add(1, 2); }
  )";
  const auto td = parseZaraSource(src, ParserKind::TopDown);
  const auto bu = parseZaraSource(src, ParserKind::BottomUp);
  EXPECT_TRUE(td.lexSucceeded);
  EXPECT_TRUE(bu.lexSucceeded);
  EXPECT_TRUE(td.errors.empty());
  EXPECT_TRUE(bu.errors.empty());
  ASSERT_NE(td.program, nullptr);
  ASSERT_NE(bu.program, nullptr);
}

} // namespace

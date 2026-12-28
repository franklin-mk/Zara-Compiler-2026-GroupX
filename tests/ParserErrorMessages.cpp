#include <cstdio>
#include <gtest/gtest.h>

#include "ParserTestHelpers.hpp"

namespace {

using zara_test::ParserKind;
using zara_test::ParseTestOutcome;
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

  fprintf(stderr, "CASE=%s TD=%zu BU=%zu\n", tc.name, td.errors.size(),
          bu.errors.size());
  for (auto &e : td.errors)
    fprintf(stderr, "  TD %zu:%zu %s\n", e.line, e.column, e.message.c_str());
  for (auto &e : bu.errors)
    fprintf(stderr, "  BU %zu:%zu %s\n", e.line, e.column, e.message.c_str());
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
    {"multiple_invalid_assignment_targets", "1 = 2; 5 = 3;"},
    {"all_invalid_assignment_targets", "1 = 2;\n"
                                       "1.5 = 2;\n"
                                       "\"hi\" = x;\n"
                                       "(a + b) = 5;\n"
                                       "foo() = 5;\n"
                                       "this = x;\n"
                                       "-a = 5;\n"
                                       "+a = 5;\n"},
    {"invalid_assign_with_valid_targets_interleaved", "a.b = 1;\n"
                                                      "1 = 2;\n"
                                                      "arr[0] = 3;\n"
                                                      "\"str\" = 4;\n"
                                                      "foo() = 5;\n"
                                                      "this = 6;\n"
                                                      "-a = 7;\n"},
    {"invalid_assign_rhs_expressions", "x = (1 = 2);\n"
                                       "y = (\"a\" = 3);\n"
                                       "z = (this = 4);\n"},
    {"invalid_assign_in_var_initializers", "int a = (1 = 2);\n"
                                           "int b = 3 = 4;\n"
                                           "int c = (\"x\" = 5);\n"},
    {"invalid_assign_in_if_else_branches", "if (a > 0) {\n"
                                           "  1 = 2;\n"
                                           "} else {\n"
                                           "  3 = 4;\n"
                                           "}\n"
                                           "5 = 6;\n"},
    {"invalid_assign_in_return_statements", "function int f() {\n"
                                            "  return 1 = 2;\n"
                                            "}\n"
                                            "function int g() {\n"
                                            "  return \"a\" = 3;\n"
                                            "}\n"},
    {"invalid_assign_in_while_and_do_while", "while (1 = 2) {\n"
                                             "  3 = 4;\n"
                                             "}\n"
                                             "do {\n"
                                             "  5 = 6;\n"
                                             "} while (7 = 8);\n"
                                             "9 = 10;\n"},
    {"invalid_assign_in_for_update", "for (int i = 0; i > 0; 1 = 2) {\n"
                                     "  3 = 4;\n"
                                     "}\n"
                                     "5 = 6;\n"},
    {"invalid_assign_in_if_condition", "if (1 = 2) {\n"
                                       "  3 = 4;\n"
                                       "}\n"
                                       "5 = 6;\n"},
    {"invalid_assign_in_init_list", "array a = {1 = 2, 3 = 4, \"x\" = 5};"},
    {"invalid_assign_in_call_arguments", "foo(1 = 2, 3 = 4, this = 5);"},
    {"multiple_non_callable_expressions", "123();\n"
                                          "1.5();\n"
                                          "\"abc\"();\n"
                                          "(a + b)();\n"
                                          "this();\n"},
    {"multiple_non_indexable_expressions", "123[0];\n"
                                           "1.5[0];\n"
                                           "\"abc\"[0];\n"
                                           "(a + b)[0];\n"
                                           "this[0];\n"},
    {"multiple_invalid_member_accesses", "\"abc\".x;\n"
                                         "(a + b).x;\n"
                                         "\"def\".y;\n"
                                         "(c * d).z;\n"},
    {"mixed_logical_errors_in_function", "function int f() {\n"
                                         "  1 = 2;\n"
                                         "  \"hi\" = 3;\n"
                                         "  123();\n"
                                         "  456[0];\n"
                                         "  \"a\".b;\n"
                                         "  return 0;\n"
                                         "}\n"},
    {"mixed_logical_errors_in_block", "{\n"
                                      "  1 = 2;\n"
                                      "  123();\n"
                                      "  456[0];\n"
                                      "  \"a\".b;\n"
                                      "}\n"},
    {"nested_blocks_with_invalid_assignments", "{\n"
                                               "  {\n"
                                               "    1 = 2;\n"
                                               "  }\n"
                                               "  {\n"
                                               "    \"a\" = 3;\n"
                                               "  }\n"
                                               "}\n"
                                               "4 = 5;\n"},
    {"init_list_invalid_assign_and_postfix_in_var", "int x = ({1, 2} = 3);\n"
                                                    "int y = ({4, 5} = 6);\n"
                                                    "int z = ({1, 2}.a);\n"
                                                    "int w = ({3, 4}[0]);\n"},
    {"valid_statements_between_logical_errors", "1 = 2;\n"
                                                "int x = 10;\n"
                                                "string s = \"ok\";\n"
                                                "\"bad\" = s;\n"
                                                "int y = x + 1;\n"
                                                "123();\n"},
    {"stray_semicolons_and_logical_errors", ";\n"
                                            "1 = 2;\n"
                                            ";\n"
                                            "123();\n"
                                            ";\n"
                                            "456[0];\n"},
    {"type_mismatches_interleaved_with_invalid_assignments",
     "int x = \"hello\";\n"
     "1 = 2;\n"
     "string s = 42;\n"
     "\"a\" = 5;\n"},
    {"mixed_syntax_and_logical_errors", "int x = ;\n"
                                        "1 = 2;\n"
                                        "if (x > 0) {\n"
                                        "  123();\n"
                                        "  int y = ;\n"
                                        "  \"a\".b;\n"
                                        "}\n"
                                        "456[0];\n"},
    {"multiple_syntax_errors_top_level", "int x = ;\n"
                                         "if () {\n"
                                         "  y = 1;\n"
                                         "}\n"
                                         "for (int i = 0; i > 0) {\n"
                                         "  i = i + 1;\n"
                                         "}\n"
                                         "function bad(int) {\n"
                                         "}\n"},
    {"stray_rbrace_before_function", "}\n"
                                     "function int g() { 1 = 2; }\n"},
    {"bad_function_param_before_next_function",
     "function int f(int) {}\n"
     "function int g() { 1 = 2; }\n"},
    {"bad_function_body_no_semicolon_before_next",
     "function int f() { int x = }\n"
     "function int g() { 1 = 2; }\n"},
    {"bad_class_body_no_semicolon_before_next_function",
     "class A { int x = }\n"
     "function int g() { 1 = 2; }\n"},
    {"class_multiple_bad_fields_and_methods", "class A {\n"
                                              "  int x = ;\n"
                                              "  function bad(int) { 1 = 2; }\n"
                                              "  int y = ;\n"
                                              "}\n"},
    {"class_method_then_bad_field_then_method",
     "class A {\n"
     "  function int f() { 1 = 2; }\n"
     "  int x = ;\n"
     "  function int g() { \"a\" = 3; }\n"
     "}\n"},
    {"missing_semicolon_then_valid_then_bad", "int x = 1\n"
                                              "int y = 2;\n"
                                              "int z = ;\n"},
    {"missing_semicolon_var_then_invalid_assign", "int x = 1\n"
                                                  "1 = 2;\n"
                                                  "int y = 3;\n"
                                                  "\"a\" = 4;\n"},
    {"bad_var_expr_then_invalid_assign", "int x = ;\n"
                                         "1 = 2;\n"
                                         "int y = * 5;\n"
                                         "\"a\" = 4;\n"},
    {"multiline_comments_between_errors", "/* c1 */\n"
                                          "int x = ;\n"
                                          "/* c2 */\n"
                                          "if () {\n"
                                          "  y = 1;\n"
                                          "}\n"},
    {"return_statement_inside_a_class_but_outside_function", R"(
      class A {
        return 5;
      })"}};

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


TEST(ParserErrorMessages, ReturnInsideClassReportsSensibleError) {
  const char *src = R"(
      class A {
        return 5;
      })";
  const auto td = parseZaraSource(src, ParserKind::TopDown);
  const auto bu = parseZaraSource(src, ParserKind::BottomUp);
  ASSERT_FALSE(td.errors.empty());
  ASSERT_FALSE(bu.errors.empty());
  EXPECT_EQ(td.errors[0].message, "Expected field or method declaration in class body.");
  EXPECT_EQ(bu.errors[0].message, "Expected field or method declaration in class body.");
}

} // namespace

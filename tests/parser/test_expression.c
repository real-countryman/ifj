/**
 * @file tests/parser/test_expression.c
 * @brief Black-box tests of the expression parser `parse_expression()`
 *        (src/parser/expression.h).
 *
 * Contract under test (how parser.c uses the function):
 *   - on entry, the global `next_token` already holds the first token of the
 *     expression (the caller fetched it),
 *   - the function consumes exactly one expression and returns EXIT_SUCCESS,
 *   - on return, `next_token` holds the first token AFTER the expression;
 *     that token is not consumed and nothing beyond it is read,
 *   - a syntax error ends the program with exit code 2 (SYNTAX_ERR),
 *   - a scanner failure ends it with the scanner's code (1, or 99 for an
 *     internal error).
 *
 * Every OK test appends <follow token> <sentinel> after the expression and
 * checks that next_token == follow token and the sentinel was never read.
 *
 * Only syntax is tested; the cases are written to be type-correct where that
 * is cheap, so that adding semantic checks later does not break them.
 *
 * Test cases are tagged:  base  FUNEXP  BOOLTHEN  VALMEM  EXTKW  PARAMLISTS
 * INTERPOLATEDS. Skip an extension you have not implemented, e.g.
 *     CK_EXCLUDE_TAGS="VALMEM EXTKW" ./build/test_expression
 * (LAMBDAS, LISTS and ALGEBDT are intentionally not covered.)
 *
 * Tests rely on Check's fork mode (errors are reported through exit()).
 */

#include "error.h"
#include "test_tokens.h"
#include <check.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

/* public interface of src/parser/expression.h; these tests always pass
 * lookahead_token = NULL (the two-token entry is covered by
 * tests/parser/expression/test_expression.c) */
#include "expression.h"
token_t next_token;

#define SENTINEL ID("__sentinel__")

/* Load the first token into next_token, like the caller would. */
static void prime(void) {
  int rc = get_next_token(&next_token);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
}

/* Run parse_expression and check it stopped on a token of type `follow`
 * without touching anything after it. */
static void run_and_expect_stop(TokenType follow) {
  prime();
  int rc = parse_expression(&next_token, NULL, NULL);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(next_token.type == follow,
                "expression ended on token type %d, expected %d",
                (int)next_token.type, (int)follow);
  ck_assert_msg(mock_unread() == 1,
                "expected only the sentinel to be unread, %zu tokens unread",
                mock_unread());
}

/* expression followed by `follow` (+ sentinel) must be accepted */
#define EXPR_OK_F(name, follow, ...)                                           \
  START_TEST(name) {                                                           \
    token_t f_ = follow;                                                       \
    PUSH(__VA_ARGS__, f_, SENTINEL);                                           \
    run_and_expect_stop(f_.type);                                              \
  }                                                                            \
  END_TEST

/* expression followed by end of line */
#define EXPR_OK(name, ...) EXPR_OK_F(name, LF, __VA_ARGS__)

/* the given tokens (follow token included!) must give SYNTAX_ERR */
#define EXPR_BAD(name, ...)                                                    \
  START_TEST(name) {                                                           \
    PUSH(__VA_ARGS__, SENTINEL);                                               \
    prime();                                                                   \
    parse_expression(&next_token, NULL, NULL);                                             \
  }                                                                            \
  END_TEST

/* ================================================================== */
/* base: terms                                                         */
/* ================================================================== */

EXPR_OK(term_int_literal, LIT_INT(42))
EXPR_OK(term_zero, LIT_INT(0))
EXPR_OK(term_int_max, LIT_INT(INT_MAX))
EXPR_OK(term_double_literal, LIT_DBL(3.14))
EXPR_OK(term_string_literal, LIT_STR("abc"))
EXPR_OK(term_empty_string, LIT_STR(""))
EXPR_OK(term_identifier, ID("a"))
EXPR_OK(term_underscore_identifier, ID("_x1"))
EXPR_OK(term_unit_literal, LP, RP)
EXPR_OK(term_parenthesized_literal, LP, LIT_INT(1), RP)
EXPR_OK(term_parenthesized_identifier, LP, ID("a"), RP)
EXPR_OK(term_parenthesized_string, LP, LIT_STR("s"), RP)
EXPR_OK(term_double_parens, LP, LP, LIT_INT(1), RP, RP)
EXPR_OK(term_five_parens, LP, LP, LP, LP, LP, ID("x"), RP, RP, RP, RP, RP)

/* ================================================================== */
/* base: arithmetic and concatenation                                  */
/* ================================================================== */

EXPR_OK(arith_add, LIT_INT(1), TY(PLUS), LIT_INT(2))
EXPR_OK(arith_sub, LIT_INT(1), TY(MINUS), LIT_INT(2))
EXPR_OK(arith_mul, LIT_INT(1), TY(MUL), LIT_INT(2))
EXPR_OK(arith_div, LIT_INT(1), TY(DIV), LIT_INT(2))
EXPR_OK(arith_identifiers, ID("a"), TY(PLUS), ID("b"))
EXPR_OK(arith_add_then_mul, ID("a"), TY(PLUS), ID("b"), TY(MUL), ID("c"))
EXPR_OK(arith_mul_then_add, ID("a"), TY(MUL), ID("b"), TY(PLUS), ID("c"))
EXPR_OK(arith_sub_left_assoc, ID("a"), TY(MINUS), ID("b"), TY(MINUS), ID("c"))
EXPR_OK(arith_div_left_assoc, ID("a"), TY(DIV), ID("b"), TY(DIV), ID("c"))
EXPR_OK(arith_long_chain, LIT_INT(1), TY(PLUS), LIT_INT(2), TY(MINUS),
        LIT_INT(3), TY(MUL), LIT_INT(4), TY(DIV), LIT_INT(5), TY(PLUS),
        LIT_INT(6))
EXPR_OK(arith_int_plus_double, LIT_INT(1), TY(PLUS), LIT_DBL(2.5))
EXPR_OK(arith_double_div_double, LIT_DBL(1.0), TY(DIV), LIT_DBL(3.0))
EXPR_OK(arith_parens_first, LP, LIT_INT(1), TY(PLUS), LIT_INT(2), RP, TY(MUL),
        LIT_INT(3))
EXPR_OK(arith_parens_second, LIT_INT(1), TY(MUL), LP, LIT_INT(2), TY(PLUS),
        LIT_INT(3), RP)
EXPR_OK(arith_parens_both_sides, LP, ID("a"), RP, TY(PLUS), LP, ID("b"), RP)
EXPR_OK(arith_nested_parens, LP, LP, LIT_INT(1), TY(PLUS), LIT_INT(2), RP,
        TY(MUL), LP, LIT_INT(3), TY(MINUS), LIT_INT(4), RP, RP, TY(DIV),
        LIT_INT(5))
EXPR_OK(arith_nested_parens_right, LIT_INT(1), TY(PLUS), LP, LIT_INT(2),
        TY(MUL), LP, LIT_INT(3), TY(MINUS), LIT_INT(4), RP, RP)
EXPR_OK(concat_strings, LIT_STR("a"), TY(PLUS), LIT_STR("b"))
EXPR_OK(concat_chain, LIT_STR("a"), TY(PLUS), ID("s"), TY(PLUS),
        LIT_STR("c"))
EXPR_OK(concat_parenthesized, LP, LIT_STR("a"), TY(PLUS), LIT_STR("b"), RP,
        TY(PLUS), LIT_STR("c"))

/* ================================================================== */
/* base: unary minus (priority 1, right associative)                   */
/* ================================================================== */

EXPR_OK(unary_minus_literal, TY(MINUS), LIT_INT(5))
EXPR_OK(unary_minus_double, TY(MINUS), LIT_DBL(1.5))
EXPR_OK(unary_minus_identifier, TY(MINUS), ID("a"))
EXPR_OK(unary_minus_parenthesized, TY(MINUS), LP, LIT_INT(1), TY(PLUS),
        LIT_INT(2), RP)
EXPR_OK(unary_minus_twice, TY(MINUS), TY(MINUS), LIT_INT(1))
EXPR_OK(unary_minus_three_times, TY(MINUS), TY(MINUS), TY(MINUS), ID("x"))
EXPR_OK(unary_minus_inside_parens, LP, TY(MINUS), LIT_INT(1), RP)
EXPR_OK(binary_minus_then_unary, LIT_INT(1), TY(MINUS), TY(MINUS),
        LIT_INT(2))
EXPR_OK(binary_plus_then_unary, LIT_INT(1), TY(PLUS), TY(MINUS), LIT_INT(2))
EXPR_OK(mul_by_negative, LIT_INT(2), TY(MUL), TY(MINUS), LIT_INT(3))
EXPR_OK(div_by_negative, LIT_INT(2), TY(DIV), TY(MINUS), ID("x"))
EXPR_OK(negative_times_negative, TY(MINUS), ID("a"), TY(MUL), TY(MINUS),
        ID("b"))

/* ================================================================== */
/* base: relational operators (non-associative)                        */
/* ================================================================== */

EXPR_OK(rel_lt, ID("a"), TY(LT), ID("b"))
EXPR_OK(rel_leq, ID("a"), TY(LEQ), ID("b"))
EXPR_OK(rel_gt, ID("a"), TY(GT), ID("b"))
EXPR_OK(rel_geq, ID("a"), TY(GEQ), ID("b"))
EXPR_OK(rel_eq, ID("a"), TY(EQ), ID("b"))
EXPR_OK(rel_neq, ID("a"), TY(NEQ), ID("b"))
EXPR_OK(rel_literals, LIT_INT(1), TY(LT), LIT_INT(2))
EXPR_OK(rel_int_double, LIT_INT(1), TY(GEQ), LIT_DBL(0.5))
EXPR_OK(rel_strings_lt, LIT_STR("a"), TY(LT), LIT_STR("b"))
EXPR_OK(rel_strings_eq, LIT_STR("a"), TY(EQ), LIT_STR("b"))
EXPR_OK(rel_strings_neq, LIT_STR("a"), TY(NEQ), ID("s"))
EXPR_OK(rel_on_arithmetic, ID("a"), TY(PLUS), LIT_INT(1), TY(LT), ID("b"),
        TY(MUL), LIT_INT(2))
EXPR_OK(rel_eq_on_arithmetic, ID("a"), TY(MUL), ID("b"), TY(EQ), ID("c"),
        TY(MINUS), LIT_INT(1))
EXPR_OK(rel_negative_operands, TY(MINUS), ID("a"), TY(LT), TY(MINUS), ID("b"))
EXPR_OK(rel_parenthesized, LP, ID("a"), TY(LT), ID("b"), RP)
EXPR_OK(rel_parenthesized_operands, LP, ID("a"), TY(PLUS), LIT_INT(1), RP,
        TY(GT), LP, ID("b"), RP)

/* ================================================================== */
/* base: where an expression stops                                     */
/* ================================================================== */

#define A_PLUS_1 ID("a"), TY(PLUS), LIT_INT(1)
EXPR_OK_F(stops_at_lf, LF, A_PLUS_1)
EXPR_OK_F(stops_at_semicolon, SEMI, A_PLUS_1)
EXPR_OK_F(stops_at_rparen, RP, A_PLUS_1)
EXPR_OK_F(stops_at_rparen_after_parens, RP, LP, ID("a"), RP)
EXPR_OK_F(stops_at_comma, COMMA, A_PLUS_1)
EXPR_OK_F(stops_at_then, KW(THEN), ID("a"), TY(LT), LIT_INT(1))
EXPR_OK_F(stops_at_do, KW(DO), ID("a"), TY(GT), LIT_INT(1))
EXPR_OK_F(stops_at_else, KW(ELSE), A_PLUS_1)
EXPR_OK_F(stops_at_dedent, DEDENT, A_PLUS_1)
EXPR_OK_F(stops_at_eof, END, A_PLUS_1)
EXPR_OK_F(stops_after_unit_literal, LF, LP, RP)
EXPR_OK_F(stops_after_single_term, SEMI, LIT_INT(7))

/* `for i <- 1 to 10 by 2`: range bounds are expressions followed by the
 * identifiers to / until / by */
START_TEST(stops_at_to_identifier) {
  PUSH(ID("a"), TY(PLUS), LIT_INT(1), ID("to"), SENTINEL);
  run_and_expect_stop(TYPE_IDENTIFIER);
  ck_assert_str_eq(next_token.att.string, "to");
}
END_TEST

START_TEST(stops_at_until_identifier) {
  PUSH(LIT_INT(0), ID("until"), SENTINEL);
  run_and_expect_stop(TYPE_IDENTIFIER);
  ck_assert_str_eq(next_token.att.string, "until");
}
END_TEST

START_TEST(stops_at_by_identifier) {
  PUSH(ID("n"), TY(MUL), LIT_INT(2), ID("by"), SENTINEL);
  run_and_expect_stop(TYPE_IDENTIFIER);
  ck_assert_str_eq(next_token.att.string, "by");
}
END_TEST

/* script ends right after the expression: the mock then returns EOF */
START_TEST(stops_at_end_of_input) {
  PUSH(LIT_INT(1), TY(PLUS), LIT_INT(2));
  prime();
  ck_assert_int_eq(parse_expression(&next_token, NULL, NULL), EXIT_SUCCESS);
  ck_assert_int_eq(next_token.type, TYPE_EOF);
  ck_assert_uint_eq(mock_unread(), 0);
}
END_TEST

/* ================================================================== */
/* base: invalid expressions                                           */
/* ================================================================== */

EXPR_BAD(bad_empty_before_lf, LF)
EXPR_BAD(bad_empty_before_eof, END)
EXPR_BAD(bad_empty_before_rparen, RP)
EXPR_BAD(bad_empty_before_comma, COMMA, LIT_INT(1), LF)
EXPR_BAD(bad_empty_before_semicolon, SEMI)
EXPR_BAD(bad_starts_with_mul, TY(MUL), LIT_INT(1), LF)
EXPR_BAD(bad_starts_with_div, TY(DIV), LIT_INT(1), LF)
EXPR_BAD(bad_starts_with_lt, TY(LT), LIT_INT(1), LF)
EXPR_BAD(bad_starts_with_eq, TY(EQ), LIT_INT(1), LF)
EXPR_BAD(bad_starts_with_assign, TY(ASSIGN), LIT_INT(1), LF)
EXPR_BAD(bad_starts_with_dot, TY(DOT), ID("a"), LF)
EXPR_BAD(bad_trailing_plus, LIT_INT(1), TY(PLUS), LF)
EXPR_BAD(bad_trailing_minus, LIT_INT(1), TY(MINUS), LF)
EXPR_BAD(bad_trailing_mul, LIT_INT(1), TY(MUL), LF)
EXPR_BAD(bad_trailing_div, LIT_INT(1), TY(DIV), LF)
EXPR_BAD(bad_trailing_plus_at_eof, LIT_INT(1), TY(PLUS), END)
EXPR_BAD(bad_trailing_plus_before_rparen, LIT_INT(1), TY(PLUS), RP)
EXPR_BAD(bad_trailing_plus_before_then, ID("a"), TY(PLUS), KW(THEN))
EXPR_BAD(bad_trailing_lt, LIT_INT(1), TY(LT), LF)
EXPR_BAD(bad_trailing_eq, LIT_INT(1), TY(EQ), LF)
EXPR_BAD(bad_trailing_neq, LIT_INT(1), TY(NEQ), END)
EXPR_BAD(bad_plus_mul, LIT_INT(1), TY(PLUS), TY(MUL), LIT_INT(2), LF)
EXPR_BAD(bad_mul_div, LIT_INT(1), TY(MUL), TY(DIV), LIT_INT(2), LF)
EXPR_BAD(bad_lt_lt, LIT_INT(1), TY(LT), TY(LT), LIT_INT(2), LF)
EXPR_BAD(bad_mul_eq, LIT_INT(1), TY(MUL), TY(EQ), LIT_INT(2), LF)
EXPR_BAD(bad_unclosed_paren, LP, LIT_INT(1), TY(PLUS), LIT_INT(2), LF)
EXPR_BAD(bad_unclosed_paren_at_eof, LP, LIT_INT(1), END)
EXPR_BAD(bad_unclosed_nested_paren, LP, LP, LIT_INT(1), RP, LF)
EXPR_BAD(bad_lone_open_paren, LP, LF)
EXPR_BAD(bad_operator_in_parens, LP, TY(PLUS), RP, LF)
EXPR_BAD(bad_mul_first_in_parens, LP, TY(MUL), LIT_INT(1), RP, LF)
EXPR_BAD(bad_operator_before_close_paren, LP, LIT_INT(1), TY(PLUS), RP, LF)
EXPR_BAD(bad_lone_unary_minus, TY(MINUS), LF)
EXPR_BAD(bad_unary_minus_then_mul, TY(MINUS), TY(MUL), LIT_INT(1), LF)
EXPR_BAD(bad_unary_minus_at_eof, TY(MINUS), END)
EXPR_BAD(bad_keyword_while, KW(WHILE), LF)
EXPR_BAD(bad_keyword_def, KW(DEF), LF)
EXPR_BAD(bad_keyword_val, KW(VAL), ID("x"), LF)
EXPR_BAD(bad_keyword_var, KW(VAR), LF)
EXPR_BAD(bad_keyword_return, KW(RETURN), LIT_INT(1), LF)
EXPR_BAD(bad_keyword_do, KW(DO), LF)
EXPR_BAD(bad_keyword_import, KW(IMPORT), LF)
EXPR_BAD(bad_type_keyword_operand, KW(INT), LF)
EXPR_BAD(bad_keyword_after_plus, LIT_INT(1), TY(PLUS), KW(DEF), LF)
EXPR_BAD(bad_type_keyword_after_mul, LIT_INT(1), TY(MUL), KW(STRING), LF)
EXPR_BAD(bad_keyword_in_parens, LP, KW(WHILE), RP, LF)
/* spec 3: relational operators have no associativity */
EXPR_BAD(bad_chain_lt_lt, ID("a"), TY(LT), ID("b"), TY(LT), ID("c"), LF)
EXPR_BAD(bad_chain_leq_geq, ID("a"), TY(LEQ), ID("b"), TY(GEQ), ID("c"), LF)
EXPR_BAD(bad_chain_gt_gt, ID("a"), TY(GT), ID("b"), TY(GT), ID("c"), LF)
EXPR_BAD(bad_chain_eq_eq, ID("a"), TY(EQ), ID("b"), TY(EQ), ID("c"), LF)
EXPR_BAD(bad_chain_neq_neq, ID("a"), TY(NEQ), ID("b"), TY(NEQ), ID("c"), LF)
EXPR_BAD(bad_chain_eq_neq, ID("a"), TY(EQ), ID("b"), TY(NEQ), ID("c"), LF)
EXPR_BAD(bad_chain_on_arithmetic, ID("a"), TY(PLUS), LIT_INT(1), TY(LT),
         ID("b"), TY(LT), ID("c"), LF)
EXPR_BAD(bad_chain_inside_parens, LP, ID("a"), TY(LT), ID("b"), TY(LT),
         ID("c"), RP, LF)

/* ================================================================== */
/* FUNEXP: function calls inside expressions                           */
/* ================================================================== */

EXPR_OK(call_no_args, ID("f"), LP, RP)
EXPR_OK(call_one_arg, ID("f"), LP, LIT_INT(1), RP)
EXPR_OK(call_term_args, ID("f"), LP, ID("a"), COMMA, LIT_INT(1), COMMA,
        LIT_STR("s"), COMMA, LIT_DBL(2.5), RP)
EXPR_OK(call_expression_args, ID("f"), LP, ID("a"), TY(PLUS), LIT_INT(1),
        COMMA, ID("b"), TY(MUL), LIT_INT(2), RP)
EXPR_OK(call_nested, ID("f"), LP, ID("g"), LP, LIT_INT(1), RP, COMMA, ID("h"),
        LP, RP, RP)
EXPR_OK(call_deeply_nested, ID("f"), LP, ID("f"), LP, ID("f"), LP, ID("f"),
        LP, LIT_INT(1), RP, RP, RP, RP)
EXPR_OK(call_in_arithmetic, LIT_INT(2), TY(MUL), ID("f"), LP, ID("x"), RP)
EXPR_OK(call_plus_call, ID("f"), LP, LIT_INT(1), RP, TY(PLUS), ID("g"), LP,
        LIT_INT(2), RP)
EXPR_OK(call_in_relation, ID("f"), LP, ID("x"), RP, TY(LT), LIT_INT(10))
EXPR_OK(call_parenthesized_arg, ID("f"), LP, LP, LIT_INT(1), RP, RP)
EXPR_OK(call_negative_arg, ID("f"), LP, TY(MINUS), LIT_INT(1), RP)
EXPR_OK(call_unit_arg, ID("print"), LP, LP, RP, RP)
EXPR_OK(call_relational_arg, ID("f"), LP, ID("a"), TY(LT), ID("b"), RP)
EXPR_OK(call_negated, TY(MINUS), ID("f"), LP, LIT_INT(1), RP)
EXPR_OK(call_parenthesized, LP, ID("f"), LP, LIT_INT(1), RP, RP)
/* spec 1.2: trailing comma before ')' (newline between them is whitespace) */
EXPR_OK(call_trailing_comma, ID("f"), LP, LIT_INT(1), COMMA, LIT_INT(2),
        COMMA, RP_NL)
/* spec 5.1 examples */
EXPR_OK(call_spec_example_factorial, LIT_INT(2), TY(MUL), ID("factorial"), LP,
        ID("readInt"), LP, RP, TY(PLUS), LIT_INT(1), RP)
EXPR_OK(call_spec_example_tostr, ID("toStr"), LP, ID("result"), TY(PLUS),
        ID("strLength"), LP, ID("subStr"), LP, LIT_STR("abcd"), COMMA,
        LIT_INT(1), COMMA, LIT_INT(3), RP, RP, RP)
EXPR_OK_F(call_stops_at_rparen, RP, ID("f"), LP, LIT_INT(1), RP)
EXPR_OK_F(call_stops_at_comma, COMMA, ID("f"), LP, RP)

/* trailing comma needs a line break before ')' (spec 1.2) */
EXPR_BAD(call_bad_trailing_comma_one_line, ID("f"), LP, LIT_INT(1), COMMA, RP, LF)
EXPR_BAD(call_bad_unclosed, ID("f"), LP, LIT_INT(1), LF)
EXPR_BAD(call_bad_unclosed_empty, ID("f"), LP, LF)
EXPR_BAD(call_bad_unclosed_at_eof, ID("f"), LP, LIT_INT(1), COMMA, END)
EXPR_BAD(call_bad_only_comma, ID("f"), LP, COMMA, RP, LF)
EXPR_BAD(call_bad_leading_comma, ID("f"), LP, COMMA, LIT_INT(1), RP, LF)
EXPR_BAD(call_bad_double_comma, ID("f"), LP, LIT_INT(1), COMMA, COMMA,
         LIT_INT(2), RP, LF)
EXPR_BAD(call_bad_two_trailing_commas, ID("f"), LP, LIT_INT(1), COMMA, COMMA,
         RP, LF)
EXPR_BAD(call_bad_missing_comma, ID("f"), LP, LIT_INT(1), LIT_INT(2), RP, LF)
EXPR_BAD(call_bad_incomplete_arg, ID("f"), LP, LIT_INT(1), TY(PLUS), RP, LF)
EXPR_BAD(call_bad_operator_arg, ID("f"), LP, TY(MUL), RP, LF)
EXPR_BAD(call_bad_semicolon_in_args, ID("f"), LP, LIT_INT(1), SEMI,
         LIT_INT(2), RP, LF)
EXPR_BAD(call_bad_keyword_arg, ID("f"), LP, KW(VAL), RP, LF)
EXPR_BAD(call_bad_nested_unclosed, ID("f"), LP, ID("g"), LP, LIT_INT(1), RP,
         LF)

/* ================================================================== */
/* BOOLTHEN: true/false, !, &&, ||                                     */
/* ================================================================== */

EXPR_OK(bool_true, KW(TRUE))
EXPR_OK(bool_false, KW(FALSE))
EXPR_OK(bool_not_literal, TY(NOT), KW(TRUE))
EXPR_OK(bool_not_identifier, TY(NOT), ID("b"))
EXPR_OK(bool_double_not, TY(NOT), TY(NOT), ID("b"))
EXPR_OK(bool_not_parenthesized_relation, TY(NOT), LP, ID("a"), TY(LT),
        ID("b"), RP)
EXPR_OK(bool_and, ID("a"), TY(AND), ID("b"))
EXPR_OK(bool_or, ID("a"), TY(OR), ID("b"))
EXPR_OK(bool_and_or, ID("a"), TY(AND), ID("b"), TY(OR), ID("c"))
EXPR_OK(bool_or_and, ID("a"), TY(OR), ID("b"), TY(AND), ID("c"))
EXPR_OK(bool_long_chain, ID("a"), TY(AND), ID("b"), TY(AND), ID("c"),
        TY(OR), ID("d"), TY(OR), KW(FALSE))
EXPR_OK(bool_relations_and, ID("a"), TY(LT), ID("b"), TY(AND), ID("c"),
        TY(GT), ID("d"))
EXPR_OK(bool_equalities_or, ID("a"), TY(EQ), ID("b"), TY(OR), ID("c"),
        TY(NEQ), ID("d"))
EXPR_OK(bool_parenthesized_or, LP, ID("a"), TY(OR), ID("b"), RP, TY(AND),
        ID("c"))
EXPR_OK(bool_not_and_not, TY(NOT), ID("a"), TY(AND), TY(NOT), ID("b"))
EXPR_OK(bool_compare_with_true, ID("x"), TY(EQ), KW(TRUE))
EXPR_OK(bool_compare_with_false, ID("flag"), TY(NEQ), KW(FALSE))
/* == has lower priority than <, so this is (a < b) == (c < d) */
EXPR_OK(bool_compare_relations, ID("a"), TY(LT), ID("b"), TY(EQ), ID("c"),
        TY(LT), ID("d"))
EXPR_OK(bool_true_and_relation, KW(TRUE), TY(AND), LP, LIT_INT(1), TY(LT),
        LIT_INT(2), RP)
EXPR_OK(bool_arith_relation_logic, ID("a"), TY(PLUS), LIT_INT(1), TY(LEQ),
        ID("b"), TY(MUL), LIT_INT(2), TY(OR), ID("c"))
EXPR_OK_F(bool_stops_at_then, KW(THEN), ID("a"), TY(AND), ID("b"))

EXPR_BAD(bool_bad_leading_and, TY(AND), ID("a"), LF)
EXPR_BAD(bool_bad_leading_or, TY(OR), ID("a"), LF)
EXPR_BAD(bool_bad_trailing_and, ID("a"), TY(AND), LF)
EXPR_BAD(bool_bad_trailing_or, ID("a"), TY(OR), END)
EXPR_BAD(bool_bad_and_or, ID("a"), TY(AND), TY(OR), ID("b"), LF)
EXPR_BAD(bool_bad_lone_not, TY(NOT), LF)
EXPR_BAD(bool_bad_not_without_operand, ID("a"), TY(AND), TY(NOT), LF)
EXPR_BAD(bool_bad_relation_chain_in_and, ID("a"), TY(LT), ID("b"), TY(LT),
         ID("c"), TY(AND), ID("d"), LF)
EXPR_BAD(bool_bad_equality_chain, ID("a"), TY(EQ), ID("b"), TY(EQ),
         KW(TRUE), LF)
EXPR_BAD(bool_bad_unclosed_paren, LP, ID("a"), TY(OR), ID("b"), LF)

/* ================================================================== */
/* VALMEM: value members  expr.id                                      */
/* ================================================================== */

EXPR_OK(member_to_string, ID("x"), TY(DOT), ID("toString"))
EXPR_OK(member_string_length, LIT_STR("abc"), TY(DOT), ID("length"))
EXPR_OK(member_double_to_int, LP, LIT_DBL(1.5), RP, TY(DOT), ID("toInt"))
EXPR_OK(member_floor, ID("number"), TY(DOT), ID("floor"))
EXPR_OK(member_chain, ID("number"), TY(DOT), ID("floor"), TY(DOT),
        ID("toInt"))
EXPR_OK(member_of_parenthesized_expr, LP, ID("a"), TY(PLUS), ID("b"), RP,
        TY(DOT), ID("toString"))
EXPR_OK(member_in_arithmetic, ID("s"), TY(DOT), ID("length"), TY(PLUS),
        LIT_INT(1))
EXPR_OK(member_both_sides_of_relation, ID("a"), TY(DOT), ID("length"),
        TY(LT), ID("b"), TY(DOT), ID("length"))
EXPR_OK(member_after_unary_minus, TY(MINUS), ID("x"), TY(DOT), ID("toInt"))
EXPR_OK(member_times_two, ID("s"), TY(DOT), ID("length"), TY(MUL),
        LIT_INT(2))
EXPR_OK_F(member_stops_at_rparen, RP, ID("x"), TY(DOT), ID("toString"))

EXPR_BAD(member_bad_missing_name, ID("x"), TY(DOT), LF)
EXPR_BAD(member_bad_missing_name_at_eof, ID("x"), TY(DOT), END)
EXPR_BAD(member_bad_double_dot, ID("x"), TY(DOT), TY(DOT), ID("length"), LF)
EXPR_BAD(member_bad_literal_name, ID("x"), TY(DOT), LIT_INT(1), LF)
EXPR_BAD(member_bad_keyword_name, ID("x"), TY(DOT), KW(INT), LF)
EXPR_BAD(member_bad_parenthesized_name, ID("x"), TY(DOT), LP, ID("y"), RP,
         LF)
EXPR_BAD(member_bad_dot_then_operator, LIT_STR("a"), TY(DOT), TY(PLUS),
         LIT_STR("b"), LF)

/* ================================================================== */
/* EXTKW: extension-method calls  expr.name / expr.name(args)          */
/* ================================================================== */

EXPR_OK(ext_call_with_arg, ID("x"), TY(DOT), ID("plus"), LP, LIT_INT(12), RP)
EXPR_OK(ext_call_empty_args, ID("x"), TY(DOT), ID("foo"), LP, RP)
EXPR_OK(ext_call_parameterless, ID("x"), TY(DOT), ID("twice"))
EXPR_OK(ext_call_chained, ID("x"), TY(DOT), ID("plus"), LP, LIT_INT(1), RP,
        TY(DOT), ID("twice"))
EXPR_OK(ext_call_member_as_arg, ID("x"), TY(DOT), ID("plus"), LP, ID("y"),
        TY(DOT), ID("twice"), RP)
EXPR_OK(ext_call_in_arithmetic, ID("x"), TY(DOT), ID("plus"), LP, LIT_INT(1),
        RP, TY(PLUS), ID("x"), TY(DOT), ID("twice"))
EXPR_OK(ext_call_on_parenthesized, LP, LIT_INT(1), TY(PLUS), LIT_INT(2), RP,
        TY(DOT), ID("plus"), LP, LIT_INT(3), RP)
EXPR_OK(ext_call_several_args, ID("s"), TY(DOT), ID("pad"), LP, LIT_INT(1),
        COMMA, LIT_STR("-"), RP)

EXPR_BAD(ext_call_bad_unclosed, ID("x"), TY(DOT), ID("plus"), LP, LIT_INT(1),
         LF)
EXPR_BAD(ext_call_bad_only_comma, ID("x"), TY(DOT), ID("plus"), LP, COMMA, RP,
         LF)
EXPR_BAD(ext_call_bad_double_comma, ID("x"), TY(DOT), ID("plus"), LP,
         LIT_INT(1), COMMA, COMMA, LIT_INT(2), RP, LF)

/* ================================================================== */
/* PARAMLISTS: several argument lists, parameterless functions         */
/* ================================================================== */

EXPR_OK(plist_three_lists, ID("add"), LP, ID("x"), RP, LP, ID("y"), RP, LP,
        LIT_INT(1), RP)
EXPR_OK(plist_empty_first_list, ID("offset"), LP, RP, LP, ID("sum"), RP)
EXPR_OK(plist_two_empty_lists, ID("f"), LP, RP, LP, RP)
EXPR_OK(plist_parameterless_in_expression, ID("answer"), TY(PLUS),
        LIT_INT(1))
EXPR_OK(plist_in_arithmetic, ID("add"), LP, LIT_INT(1), RP, LP, LIT_INT(2), RP,
        TY(MUL), LIT_INT(3))
EXPR_OK(plist_nested, ID("f"), LP, LIT_INT(1), RP, LP, ID("g"), LP, LIT_INT(2),
        RP, LP, LIT_INT(3), RP, RP)
EXPR_OK(plist_several_args_per_list, ID("f"), LP, LIT_INT(1), COMMA,
        LIT_INT(2), RP, LP, LIT_INT(3), COMMA, LIT_INT(4), RP)

EXPR_BAD(plist_bad_second_list_unclosed, ID("add"), LP, LIT_INT(1), RP, LP,
         LIT_INT(2), LF)
EXPR_BAD(plist_bad_second_list_open_only, ID("add"), LP, LIT_INT(1), RP, LP,
         LF)
EXPR_BAD(plist_bad_second_list_comma, ID("add"), LP, LIT_INT(1), RP, LP, COMMA,
         RP, LF)

/* ================================================================== */
/* INTERPOLATEDS: s"..." is a term                                     */
/* ================================================================== */

EXPR_OK(interp_simple, INTERP("hello $name"))
EXPR_OK(interp_empty, INTERP(""))
EXPR_OK(interp_with_braces, INTERP("$name${n + 1} costs $$0"))
EXPR_OK(interp_concat_right, INTERP("a"), TY(PLUS), LIT_STR("b"))
EXPR_OK(interp_concat_left, LIT_STR("a"), TY(PLUS), INTERP("b$x"))
EXPR_OK(interp_as_call_arg, ID("print"), LP, INTERP("He said \"hello\", $name."),
        RP)
EXPR_OK(interp_parenthesized, LP, INTERP("x"), RP)

EXPR_BAD(interp_bad_trailing_plus, INTERP("x"), TY(PLUS), LF)

/* ================================================================== */
/* Regression tests                                                    */
/* ================================================================== */

/* The expression parser keeps state between calls (stack, allocator,
 * parse table); a second call must work exactly like the first one. */
START_TEST(regress_two_consecutive_expressions) {
  PUSH(LIT_INT(1), TY(PLUS), LIT_INT(2), LF, ID("a"), TY(MUL), LP, ID("b"),
       TY(MINUS), LIT_INT(1), RP, SEMI, SENTINEL);
  prime();
  ck_assert_int_eq(parse_expression(&next_token, NULL, NULL), EXIT_SUCCESS);
  ck_assert_int_eq(next_token.type, TYPE_LF);
  prime(); /* the caller consumes the LF */
  ck_assert_int_eq(parse_expression(&next_token, NULL, NULL), EXIT_SUCCESS);
  ck_assert_int_eq(next_token.type, TYPE_SEMICOLON);
  ck_assert_uint_eq(mock_unread(), 1);
}
END_TEST

START_TEST(regress_hundred_consecutive_expressions) {
  for (int i = 0; i < 100; i++)
    PUSH(LP, ID("a"), TY(PLUS), LIT_INT(i), RP, TY(MUL), LIT_INT(2), LF);
  PUSH(SENTINEL);
  for (int i = 0; i < 100; i++) {
    prime();
    ck_assert_int_eq(parse_expression(&next_token, NULL, NULL), EXIT_SUCCESS);
    ck_assert_int_eq(next_token.type, TYPE_LF);
  }
  ck_assert_uint_eq(mock_unread(), 1);
}
END_TEST

/* more symbols than the initial stack capacity */
START_TEST(regress_long_chain) {
  PUSH(LIT_INT(1));
  for (int i = 0; i < 2000; i++)
    PUSH(i % 2 ? TY(PLUS) : TY(MUL), LIT_INT(i));
  PUSH(LF, SENTINEL);
  run_and_expect_stop(TYPE_LF);
}
END_TEST

START_TEST(regress_deep_parentheses) {
  for (int i = 0; i < 500; i++)
    PUSH(LP);
  PUSH(LIT_INT(1));
  for (int i = 0; i < 500; i++)
    PUSH(RP);
  PUSH(LF, SENTINEL);
  run_and_expect_stop(TYPE_LF);
}
END_TEST

START_TEST(regress_many_unary_minuses) {
  for (int i = 0; i < 300; i++)
    PUSH(TY(MINUS));
  PUSH(ID("x"), LF, SENTINEL);
  run_and_expect_stop(TYPE_LF);
}
END_TEST

START_TEST(regress_deep_parentheses_unclosed) {
  for (int i = 0; i < 500; i++)
    PUSH(LP);
  PUSH(LIT_INT(1));
  for (int i = 0; i < 499; i++)
    PUSH(RP);
  PUSH(LF, SENTINEL);
  prime();
  parse_expression(&next_token, NULL, NULL);
}
END_TEST

START_TEST(regress_many_call_arguments) {
  PUSH(ID("f"), LP);
  for (int i = 0; i < 300; i++) {
    if (i > 0)
      PUSH(COMMA);
    PUSH(ID("a"), TY(PLUS), LIT_INT(i));
  }
  PUSH(RP, LF, SENTINEL);
  run_and_expect_stop(TYPE_LF);
}
END_TEST

START_TEST(regress_deeply_nested_calls) {
  for (int i = 0; i < 200; i++)
    PUSH(ID("f"), LP);
  PUSH(LIT_INT(1));
  for (int i = 0; i < 200; i++)
    PUSH(RP);
  PUSH(LF, SENTINEL);
  run_and_expect_stop(TYPE_LF);
}
END_TEST

/* the follow token's attribute must not be clobbered */
START_TEST(regress_follow_token_attribute_preserved) {
  PUSH(LIT_INT(1), ID("until"), SENTINEL);
  run_and_expect_stop(TYPE_IDENTIFIER);
  ck_assert_ptr_nonnull(next_token.att.string);
  ck_assert_str_eq(next_token.att.string, "until");
}
END_TEST

/* lexical error while reading the expression */
START_TEST(scanner_error_inside_expression) {
  PUSH(LIT_INT(1), TY(PLUS), LIT_INT(2), LF);
  mock_fail_at(2); /* call 0 = prime, call 2 would return the `2` */
  prime();
  parse_expression(&next_token, NULL, NULL);
}
END_TEST

/* lexical error while fetching the token after the expression */
START_TEST(scanner_error_on_follow_token) {
  PUSH(LIT_INT(1), TY(PLUS), LIT_INT(2), LF);
  mock_fail_at(3);
  prime();
  parse_expression(&next_token, NULL, NULL);
}
END_TEST

/* `( a + 1 ) * - b <LF>` : 9 tokens, calls 1..8 happen inside the parser */
START_TEST(scanner_error_at_any_position) {
  PUSH(LP, ID("a"), TY(PLUS), LIT_INT(1), RP, TY(MUL), TY(MINUS), ID("b"), LF);
  mock_fail_at(_i);
  prime();
  parse_expression(&next_token, NULL, NULL);
}
END_TEST

/* spec 6: internal errors are 99, they must not be reported as lexical */
START_TEST(scanner_internal_error_propagates) {
  PUSH(LIT_INT(1), TY(PLUS), LIT_INT(2), LF);
  mock_fail_with(2, INTERN_ERR);
  prime();
  parse_expression(&next_token, NULL, NULL);
}
END_TEST

/* ================================================================== */
/* Suite assembly                                                      */
/* ================================================================== */

#define ADD_ALL(tc, ...)                                                       \
  do {                                                                         \
    const TTest *l_[] = {__VA_ARGS__};                                         \
    for (size_t i_ = 0; i_ < sizeof l_ / sizeof l_[0]; i_++)                   \
      tcase_add_test((tc), l_[i_]);                                            \
  } while (0)

#define ADD_ALL_EXIT(tc, code, ...)                                            \
  do {                                                                         \
    const TTest *l_[] = {__VA_ARGS__};                                         \
    for (size_t i_ = 0; i_ < sizeof l_ / sizeof l_[0]; i_++)                   \
      tcase_add_exit_test((tc), l_[i_], (code));                               \
  } while (0)

#define ADD_BAD(tc, ...) ADD_ALL_EXIT(tc, SYNTAX_ERR, __VA_ARGS__)

static TCase *new_tcase(Suite *s, const char *name, const char *tag) {
  TCase *tc = tcase_create(name);
  tcase_set_tags(tc, tag);
  tcase_set_timeout(tc, 5); /* catches infinite loops */
  tcase_add_checked_fixture(tc, mock_reset, NULL);
  suite_add_tcase(s, tc);
  return tc;
}

static Suite *expression_suite(void) {
  Suite *s = suite_create("expression");
  TCase *tc;

  tc = new_tcase(s, "terms", "base");
  ADD_ALL(tc, term_int_literal, term_zero, term_int_max, term_double_literal,
          term_string_literal, term_empty_string, term_identifier,
          term_underscore_identifier, term_unit_literal,
          term_parenthesized_literal, term_parenthesized_identifier,
          term_parenthesized_string, term_double_parens, term_five_parens);

  tc = new_tcase(s, "arithmetic", "base");
  ADD_ALL(tc, arith_add, arith_sub, arith_mul, arith_div, arith_identifiers,
          arith_add_then_mul, arith_mul_then_add, arith_sub_left_assoc,
          arith_div_left_assoc, arith_long_chain, arith_int_plus_double,
          arith_double_div_double, arith_parens_first, arith_parens_second,
          arith_parens_both_sides, arith_nested_parens,
          arith_nested_parens_right, concat_strings, concat_chain,
          concat_parenthesized);

  tc = new_tcase(s, "unary_minus", "base");
  ADD_ALL(tc, unary_minus_literal, unary_minus_double, unary_minus_identifier,
          unary_minus_parenthesized, unary_minus_twice,
          unary_minus_three_times, unary_minus_inside_parens,
          binary_minus_then_unary, binary_plus_then_unary, mul_by_negative,
          div_by_negative, negative_times_negative);

  tc = new_tcase(s, "relational", "base");
  ADD_ALL(tc, rel_lt, rel_leq, rel_gt, rel_geq, rel_eq, rel_neq, rel_literals,
          rel_int_double, rel_strings_lt, rel_strings_eq, rel_strings_neq,
          rel_on_arithmetic, rel_eq_on_arithmetic, rel_negative_operands,
          rel_parenthesized, rel_parenthesized_operands);

  tc = new_tcase(s, "end_of_expression", "base");
  ADD_ALL(tc, stops_at_lf, stops_at_semicolon, stops_at_rparen,
          stops_at_rparen_after_parens, stops_at_comma, stops_at_then,
          stops_at_do, stops_at_else, stops_at_dedent, stops_at_eof,
          stops_after_unit_literal, stops_after_single_term,
          stops_at_to_identifier, stops_at_until_identifier,
          stops_at_by_identifier, stops_at_end_of_input);

  tc = new_tcase(s, "invalid", "base");
  ADD_BAD(tc, bad_empty_before_lf, bad_empty_before_eof,
          bad_empty_before_rparen, bad_empty_before_comma,
          bad_empty_before_semicolon, bad_starts_with_mul, bad_starts_with_div,
          bad_starts_with_lt, bad_starts_with_eq, bad_starts_with_assign,
          bad_starts_with_dot, bad_trailing_plus, bad_trailing_minus,
          bad_trailing_mul, bad_trailing_div, bad_trailing_plus_at_eof,
          bad_trailing_plus_before_rparen, bad_trailing_plus_before_then,
          bad_trailing_lt, bad_trailing_eq, bad_trailing_neq, bad_plus_mul,
          bad_mul_div, bad_lt_lt, bad_mul_eq, bad_unclosed_paren,
          bad_unclosed_paren_at_eof, bad_unclosed_nested_paren,
          bad_lone_open_paren, bad_operator_in_parens,
          bad_mul_first_in_parens, bad_operator_before_close_paren,
          bad_lone_unary_minus, bad_unary_minus_then_mul,
          bad_unary_minus_at_eof, bad_keyword_while, bad_keyword_def,
          bad_keyword_val, bad_keyword_var, bad_keyword_return, bad_keyword_do,
          bad_keyword_import, bad_type_keyword_operand,
          bad_keyword_after_plus, bad_type_keyword_after_mul,
          bad_keyword_in_parens);

  tc = new_tcase(s, "relational_non_associative", "base");
  ADD_BAD(tc, bad_chain_lt_lt, bad_chain_leq_geq, bad_chain_gt_gt,
          bad_chain_eq_eq, bad_chain_neq_neq, bad_chain_eq_neq,
          bad_chain_on_arithmetic, bad_chain_inside_parens);

  tc = new_tcase(s, "funexp", "FUNEXP");
  ADD_ALL(tc, call_no_args, call_one_arg, call_term_args, call_expression_args,
          call_nested, call_deeply_nested, call_in_arithmetic, call_plus_call,
          call_in_relation, call_parenthesized_arg, call_negative_arg,
          call_unit_arg, call_relational_arg, call_negated, call_parenthesized,
          call_trailing_comma, call_spec_example_factorial,
          call_spec_example_tostr, call_stops_at_rparen, call_stops_at_comma);
  ADD_BAD(tc, call_bad_trailing_comma_one_line, call_bad_unclosed, call_bad_unclosed_empty,
          call_bad_unclosed_at_eof, call_bad_only_comma, call_bad_leading_comma,
          call_bad_double_comma, call_bad_two_trailing_commas,
          call_bad_missing_comma, call_bad_incomplete_arg,
          call_bad_operator_arg, call_bad_semicolon_in_args,
          call_bad_keyword_arg, call_bad_nested_unclosed);

  tc = new_tcase(s, "boolthen", "BOOLTHEN");
  ADD_ALL(tc, bool_true, bool_false, bool_not_literal, bool_not_identifier,
          bool_double_not, bool_not_parenthesized_relation, bool_and, bool_or,
          bool_and_or, bool_or_and, bool_long_chain, bool_relations_and,
          bool_equalities_or, bool_parenthesized_or, bool_not_and_not,
          bool_compare_with_true, bool_compare_with_false,
          bool_compare_relations, bool_true_and_relation,
          bool_arith_relation_logic, bool_stops_at_then);
  ADD_BAD(tc, bool_bad_leading_and, bool_bad_leading_or, bool_bad_trailing_and,
          bool_bad_trailing_or, bool_bad_and_or, bool_bad_lone_not,
          bool_bad_not_without_operand, bool_bad_relation_chain_in_and,
          bool_bad_equality_chain, bool_bad_unclosed_paren);

  tc = new_tcase(s, "valmem", "VALMEM");
  ADD_ALL(tc, member_to_string, member_string_length, member_double_to_int,
          member_floor, member_chain, member_of_parenthesized_expr,
          member_in_arithmetic, member_both_sides_of_relation,
          member_after_unary_minus, member_times_two, member_stops_at_rparen);
  ADD_BAD(tc, member_bad_missing_name, member_bad_missing_name_at_eof,
          member_bad_double_dot, member_bad_literal_name,
          member_bad_keyword_name, member_bad_parenthesized_name,
          member_bad_dot_then_operator);

  tc = new_tcase(s, "extkw", "EXTKW");
  ADD_ALL(tc, ext_call_with_arg, ext_call_empty_args, ext_call_parameterless,
          ext_call_chained, ext_call_member_as_arg, ext_call_in_arithmetic,
          ext_call_on_parenthesized, ext_call_several_args);
  ADD_BAD(tc, ext_call_bad_unclosed, ext_call_bad_only_comma,
          ext_call_bad_double_comma);

  tc = new_tcase(s, "paramlists", "PARAMLISTS");
  ADD_ALL(tc, plist_three_lists, plist_empty_first_list, plist_two_empty_lists,
          plist_parameterless_in_expression, plist_in_arithmetic, plist_nested,
          plist_several_args_per_list);
  ADD_BAD(tc, plist_bad_second_list_unclosed, plist_bad_second_list_open_only,
          plist_bad_second_list_comma);

  tc = new_tcase(s, "interpolateds", "INTERPOLATEDS");
  ADD_ALL(tc, interp_simple, interp_empty, interp_with_braces,
          interp_concat_right, interp_concat_left, interp_as_call_arg,
          interp_parenthesized);
  ADD_BAD(tc, interp_bad_trailing_plus);

  tc = new_tcase(s, "regressions", "base");
  ADD_ALL(tc, regress_two_consecutive_expressions,
          regress_hundred_consecutive_expressions, regress_long_chain,
          regress_deep_parentheses, regress_many_unary_minuses,
          regress_follow_token_attribute_preserved);
  ADD_BAD(tc, regress_deep_parentheses_unclosed);

  tc = new_tcase(s, "regressions_funexp", "FUNEXP");
  ADD_ALL(tc, regress_many_call_arguments, regress_deeply_nested_calls);

  tc = new_tcase(s, "scanner_errors", "base");
  ADD_ALL_EXIT(tc, SCANNER_ERR, scanner_error_inside_expression,
               scanner_error_on_follow_token);
  tcase_add_loop_exit_test(tc, scanner_error_at_any_position, SCANNER_ERR, 1,
                           9);
  tcase_add_exit_test(tc, scanner_internal_error_propagates, INTERN_ERR);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(expression_suite());
  /* exit()-based error reporting requires forking */
  srunner_set_fork_status(sr, CK_FORK);
  /* honours CK_VERBOSITY, CK_RUN_CASE, CK_INCLUDE_TAGS, CK_EXCLUDE_TAGS */
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

/**
 * @file tests/parser/expression/test_expression.c
 * @brief Black-box tests of the precedence (bottom-up) expression parser
 *        parse_expression() from src/parser/expression.h.
 *
 * Contract under test (expression.h + IFJ26 specification):
 *     int parse_expression(token_t *next_token, token_t *lookahead_token,
 *                          postfix_t *output);
 *   - on entry, *next_token already holds the first token of the expression
 *     (the caller fetched it),
 *   - lookahead_token is NULL, or the token right after *next_token that the
 *     caller has already read from the scanner (parser.c does this for
 *     statements starting with an identifier, to tell `x = ...` from `x + 1`).
 *     It is used as the second token of the expression, exactly once, and
 *     the scanner is only asked for the tokens after it,
 *   - the function consumes exactly one expression and returns EXIT_SUCCESS,
 *   - on return, *next_token holds the first token AFTER the expression; that
 *     token is consumed from the scanner, but nothing after it is read,
 *   - a syntax error ends the program with exit code 2 (SYNTAX_ERR),
 *   - a scanner error ends it with the scanner's code (1 = lexical error,
 *     99 = internal error).
 *
 * Every OK test appends <follow token> <sentinel> after the expression and
 * checks that next_token is the follow token and the sentinel was never read.
 * Tests in the "*_lookahead" groups call parse_expression() with the second
 * token already read; all other tests pass NULL.
 *
 * The tests never send a '$' token. The scanner only produces the tokens in
 * scanner.h, and the expression ends at the first one that cannot continue
 * it (LF, ';', DEDENT, EOF, then, do, else, or an identifier such as `to`).
 * The parser treats that token as the end of the expression ('$'); how it
 * stores '$' internally (empty stack, a pushed marker, ...) is not tested.
 *
 * Only syntax is tested. Where it is cheap, inputs are also type-correct so
 * that adding semantic checks to the parser later does not break the tests.
 *
 * Test cases are tagged: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW PARAMLISTS
 * INTERPOLATEDS (ALGEBDT, LISTS and LAMBDAS are not covered on purpose).
 * Skip extensions that are not implemented yet, e.g.
 *     CK_EXCLUDE_TAGS="EXTKW PARAMLISTS" ./build/test_expression
 * A test case group with several tags needs all of those extensions.
 */

#include "error.h"
#include "expression.h"
#include "mock_scanner.h"
#include "scanner.h"

#include <check.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* token builders                                                      */
/* ------------------------------------------------------------------ */

static token_t mk(TokenType t) {
  token_t x;
  memset(&x, 0, sizeof x);
  x.type = t;
  return x;
}
static token_t mk_str(TokenType t, const char *s) {
  token_t x = mk(t);
  x.att.string = (char *)s;
  return x;
}
static token_t mk_int(int v) {
  token_t x = mk(TYPE_INT);
  x.att.integer = v;
  return x;
}
static token_t mk_dbl(double v) {
  token_t x = mk(TYPE_DOUBLE);
  x.att.decimal = v;
  return x;
}

#define TY(x) mk(TYPE_##x)
#define KW(x) mk(KEYWORD_##x)
#define ID(s) mk_str(TYPE_IDENTIFIER, (s))
#define N(v) mk_int(v)
#define D(v) mk_dbl(v)
#define S(s) mk_str(TYPE_STRING, (s))

#define ADD TY(PLUS)
#define SUB TY(MINUS) /* binary minus */
#define NEG TY(MINUS) /* the same token, used where the minus is unary */
#define MUL TY(MUL)
#define DIV TY(DIV)
#define LT TY(LT)
#define LE TY(LEQ)
#define GT TY(GT)
#define GE TY(GEQ)
#define EQ TY(EQ)
#define NE TY(NEQ)
#define NOT TY(NOT)
#define AND TY(AND)
#define OR TY(OR)
#define DOT TY(DOT)
#define LP TY(LPAREN)
#define RP TY(RPAREN)
#define COMMA TY(SEPERATOR)
#define ASSIGN TY(ASSIGN)
#define LF TY(LF)
#define SEMI TY(SEMICOLON)
#define DEDENT TY(DEDENT)
#define END TY(EOF)
#define B_TRUE KW(TRUE)
#define B_FALSE KW(FALSE)

/* INTERPOLATEDS: scanner.h has no token for s"...". By default an
 * interpolated string is expected to reach the parser as the identifier `s`
 * directly followed by a string literal. If your scanner does it differently,
 * build with e.g. EXTRA_CFLAGS='-DINTERP(x)=S(x)'. */
#ifndef INTERP
#define INTERP(str) ID("s"), S(str)
#endif

/* append tokens to the mock scanner's script */
#define PUSH(...)                                                              \
  do {                                                                         \
    token_t seq_[] = {__VA_ARGS__};                                            \
    for (size_t i_ = 0; i_ < sizeof seq_ / sizeof seq_[0]; i_++)               \
      mock_push(seq_[i_]);                                                     \
  } while (0)

/* never part of an expression; reading it means the parser read too far */
#define SENTINEL ID("__sentinel__")

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static token_t cur; /* the caller's lookahead token */

/* the second token, when the caller already read it (see give_two) */
static token_t second;
static token_t *second_ptr; /* &second or NULL */
static postfix_t out; /* postfix output (not checked here) */

static const char *tok_name(TokenType t) {
  switch (t) {
  case TYPE_IDENTIFIER: return "IDENTIFIER";
  case TYPE_INT: return "INT";
  case TYPE_DOUBLE: return "DOUBLE";
  case TYPE_STRING: return "STRING";
  case TYPE_EOF: return "EOF";
  case TYPE_LF: return "LF";
  case TYPE_SEPERATOR: return "','";
  case TYPE_INDENT: return "INDENT";
  case TYPE_DEDENT: return "DEDENT";
  case TYPE_DOT: return "'.'";
  case TYPE_SEMICOLON: return "';'";
  case TYPE_PLUS: return "'+'";
  case TYPE_MINUS: return "'-'";
  case TYPE_MUL: return "'*'";
  case TYPE_DIV: return "'/'";
  case TYPE_LPAREN: return "'('";
  case TYPE_RPAREN: return "')'";
  case KEYWORD_THEN: return "then";
  case KEYWORD_DO: return "do";
  case KEYWORD_ELSE: return "else";
  default: return "other";
  }
}

static void setup(void) {
  mock_reset();
  memset(&cur, 0, sizeof cur);
  memset(&second, 0, sizeof second);
  second_ptr = NULL;
}

/* load the first token into `cur`, like the caller does */
static void prime(void) {
  int rc = get_next_token(&cur);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
}

/* parse one expression and check it stopped on `follow` without reading
 * anything after it */
static void parse_and_expect_stop(const token_t *follow) {
  int rc = parse_expression(&cur, second_ptr, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(cur.type == follow->type,
                "expression ended on %s (%d), expected %s (%d)",
                tok_name(cur.type), (int)cur.type, tok_name(follow->type),
                (int)follow->type);
  if (follow->type == TYPE_IDENTIFIER) {
    ck_assert_ptr_nonnull(cur.att.string);
    ck_assert_str_eq(cur.att.string, follow->att.string);
  }
  ck_assert_msg(mock_unread() == 1,
                "read past the end of the expression: %zu scripted tokens "
                "left, expected 1 (the sentinel)",
                mock_unread());
}

static void expect_ok(const token_t *follow) {
  prime();
  parse_and_expect_stop(follow);
}

/* parse; the test is registered as an exit test, so returning is a failure */
static void parse_and_expect_exit(void) {
  parse_expression(&cur, second_ptr, &out);
  ck_abort_msg("parse_expression returned instead of ending the program "
               "(stopped on %s)",
               tok_name(cur.type));
}

static void expect_exit(void) {
  prime();
  parse_and_expect_exit();
}

/* the caller read the first two tokens itself (like parse_identifier_statement
 * in parser.c); the scanner script holds only the tokens after them */
static void give_two(token_t first, token_t sec) {
  cur = first;
  second = sec;
  second_ptr = &second;
}

/* the expression followed by `follow` must be accepted */
#define OK_F(name, follow, ...)                                                \
  START_TEST(name) {                                                           \
    token_t f_ = follow;                                                       \
    PUSH(__VA_ARGS__, f_, SENTINEL);                                           \
    expect_ok(&f_);                                                            \
  }                                                                            \
  END_TEST

/* the expression followed by end of line must be accepted */
#define OK(name, ...) OK_F(name, LF, __VA_ARGS__)

/* the tokens (follow token included!) must end with SYNTAX_ERR */
#define BAD(name, ...)                                                         \
  START_TEST(name) {                                                           \
    PUSH(__VA_ARGS__, SENTINEL);                                               \
    expect_exit();                                                             \
  }                                                                            \
  END_TEST

/* like OK, but `first` and `sec` are handed in by the caller and only the
 * rest of the expression comes from the scanner */
#define OK_LA(name, first, sec, ...)                                           \
  START_TEST(name) {                                                           \
    token_t f_ = LF;                                                           \
    PUSH(__VA_ARGS__, f_, SENTINEL);                                           \
    give_two(first, sec);                                                      \
    parse_and_expect_stop(&f_);                                                \
  }                                                                            \
  END_TEST

/* like BAD, with `first` and `sec` handed in by the caller */
#define BAD_LA(name, first, sec, ...)                                          \
  START_TEST(name) {                                                           \
    PUSH(__VA_ARGS__, SENTINEL);                                               \
    give_two(first, sec);                                                      \
    parse_and_expect_exit();                                                   \
  }                                                                            \
  END_TEST

/* ================================================================== */
/* base: terms                                                         */
/* ================================================================== */

OK(term_int, N(42))
OK(term_int_zero, N(0))
OK(term_int_max, N(INT_MAX))
OK(term_double, D(3.14))
OK(term_double_exponent, D(1e10))
OK(term_string, S("abc"))
OK(term_string_empty, S(""))
OK(term_string_with_escapes, S("a\n\t\"b\""))
OK(term_identifier, ID("a"))
OK(term_identifier_underscore, ID("_x1"))
OK(term_identifier_long, ID("someVeryLongIdentifier_123"))
OK(term_unit, LP, RP)
OK(term_unit_in_parens, LP, LP, RP, RP)
OK(term_paren_int, LP, N(1), RP)
OK(term_paren_double, LP, D(2.5), RP)
OK(term_paren_string, LP, S("s"), RP)
OK(term_paren_identifier, LP, ID("a"), RP)
OK(term_three_parens, LP, LP, LP, ID("x"), RP, RP, RP)

/* ================================================================== */
/* base: arithmetic and concatenation (priority 2: * /, 3: + -)        */
/* ================================================================== */

OK(arith_add, N(1), ADD, N(2))
OK(arith_sub, N(1), SUB, N(2))
OK(arith_mul, N(1), MUL, N(2))
OK(arith_div, N(1), DIV, N(2))
OK(arith_add_ids, ID("a"), ADD, ID("b"))
OK(arith_sub_ids, ID("a"), SUB, ID("b"))
OK(arith_mul_ids, ID("a"), MUL, ID("b"))
OK(arith_div_ids, ID("a"), DIV, ID("b"))
OK(arith_id_and_literal, ID("i"), SUB, N(1))
OK(arith_literal_and_id, N(2), MUL, ID("i"))
OK(arith_int_double, N(1), ADD, D(2.5))
OK(arith_double_double, D(1.0), DIV, D(3.0))
OK(arith_add_then_mul, ID("a"), ADD, ID("b"), MUL, ID("c"))
OK(arith_mul_then_add, ID("a"), MUL, ID("b"), ADD, ID("c"))
OK(arith_sub_then_div, ID("a"), SUB, ID("b"), DIV, ID("c"))
OK(arith_div_then_sub, ID("a"), DIV, ID("b"), SUB, ID("c"))
OK(arith_left_assoc_sub, ID("a"), SUB, ID("b"), SUB, ID("c"))
OK(arith_left_assoc_div, ID("a"), DIV, ID("b"), DIV, ID("c"))
OK(arith_mul_div_mix, ID("a"), MUL, ID("b"), DIV, ID("c"), MUL, ID("d"))
OK(arith_add_sub_mix, ID("a"), ADD, ID("b"), SUB, ID("c"), ADD, ID("d"))
OK(arith_all_four, N(1), ADD, N(2), SUB, N(3), MUL, N(4), DIV, N(5), ADD,
   N(6))
OK(arith_spec_example_mul, ID("result"), MUL, ID("i"))
OK(arith_parens_left, LP, ID("a"), ADD, ID("b"), RP, MUL, ID("c"))
OK(arith_parens_right, ID("a"), MUL, LP, ID("b"), ADD, ID("c"), RP)
OK(arith_parens_both, LP, ID("a"), RP, ADD, LP, ID("b"), RP)
OK(arith_parens_whole, LP, ID("a"), ADD, ID("b"), RP)
OK(arith_parens_nested, LP, LP, N(1), ADD, N(2), RP, MUL, LP, N(3), SUB,
   N(4), RP, RP, DIV, N(5))
OK(arith_parens_nested_right, N(1), ADD, LP, N(2), MUL, LP, N(3), SUB, N(4),
   RP, RP)
OK(arith_parens_redundant, LP, LP, ID("a"), RP, RP, MUL, LP, LP, ID("b"), RP,
   RP)
OK(concat_two, S("a"), ADD, S("b"))
OK(concat_chain, S("point "), ADD, ID("ptA"), ADD, S(":"), ADD, ID("ptB"))
OK(concat_parenthesized, LP, S("a"), ADD, S("b"), RP, ADD, S("c"))

/* ================================================================== */
/* base: unary minus (priority 1, right associative)                   */
/* ================================================================== */

OK(neg_int, NEG, N(5))
OK(neg_double, NEG, D(1.5))
OK(neg_identifier, NEG, ID("a"))
OK(neg_parenthesized, NEG, LP, ID("a"), ADD, ID("b"), RP)
OK(neg_twice, NEG, NEG, N(1))
OK(neg_three_times, NEG, NEG, NEG, ID("x"))
OK(neg_nested_parens, NEG, LP, NEG, LP, ID("a"), RP, RP)
OK(neg_inside_parens, LP, NEG, N(1), RP)
OK(neg_at_paren_start, LP, NEG, ID("a"), ADD, ID("b"), RP)
OK(neg_then_binary_sub, NEG, ID("a"), SUB, ID("b"))
OK(neg_then_binary_add, NEG, ID("a"), ADD, ID("b"))
OK(neg_then_mul, NEG, ID("a"), MUL, ID("b"))
OK(neg_after_sub, ID("a"), SUB, NEG, ID("b"))
OK(neg_after_add, ID("a"), ADD, NEG, ID("b"))
OK(neg_after_mul, ID("a"), MUL, NEG, ID("b"))
OK(neg_after_div, ID("a"), DIV, NEG, ID("b"))
OK(neg_both_operands, NEG, ID("a"), MUL, NEG, ID("b"))
OK(neg_double_after_sub, ID("a"), SUB, NEG, NEG, ID("b"))
OK(neg_after_lt, ID("a"), LT, NEG, N(1))
OK(neg_before_eq, NEG, ID("a"), EQ, ID("b"))
OK(neg_spec_example, NEG, N(5)) /* var x = -5 */

/* ================================================================== */
/* base: relational operators (priority 4: < <= > >=, 5: == !=)        */
/* ================================================================== */

OK(rel_lt, ID("a"), LT, ID("b"))
OK(rel_le, ID("a"), LE, ID("b"))
OK(rel_gt, ID("a"), GT, ID("b"))
OK(rel_ge, ID("a"), GE, ID("b"))
OK(rel_eq, ID("a"), EQ, ID("b"))
OK(rel_ne, ID("a"), NE, ID("b"))
OK(rel_literals, N(1), LT, N(2))
OK(rel_int_double, N(1), NE, D(1.0))
OK(rel_strings, S("abc"), LT, S("abd"))
OK(rel_string_eq, ID("s"), EQ, S(""))
OK(rel_arith_both_sides, ID("a"), ADD, N(1), LT, ID("b"), MUL, N(2))
OK(rel_eq_arith_both_sides, ID("a"), ADD, ID("b"), EQ, ID("c"), SUB, ID("d"))
OK(rel_parens_operands, LP, ID("a"), RP, GE, LP, ID("b"), RP)
OK(rel_parens_arith, LP, ID("a"), ADD, ID("b"), RP, MUL, ID("c"), GE,
   ID("d"))
OK(rel_negatives, NEG, ID("a"), LT, NEG, ID("b"))
OK(rel_whole_in_parens, LP, ID("a"), LT, ID("b"), RP)
OK(rel_spec_example_if, ID("x"), LT, N(5))
OK(rel_spec_example_while, ID("i"), GT, N(1))

/* ================================================================== */
/* base: the expression ends at the first token that cannot continue   */
/* it; that token is left in next_token                                */
/* ================================================================== */

OK_F(follow_eof, END, ID("a"), ADD, ID("b"))
OK_F(follow_dedent, DEDENT, ID("a"), ADD, ID("b"))
OK_F(follow_semicolon, SEMI, ID("a"), ADD, ID("b"))
OK_F(follow_then, KW(THEN), ID("x"), LT, N(5))
OK_F(follow_do, KW(DO), ID("i"), GT, N(1))
OK_F(follow_then_parens, KW(THEN), LP, ID("a"), LT, ID("b"), RP)
OK_F(follow_do_arith, KW(DO), ID("i"), ADD, N(1), LE, ID("n"), MUL, N(2))
/* a single identifier/literal goes through a different code path */
OK_F(follow_id_eof, END, ID("a"))
OK_F(follow_id_dedent, DEDENT, ID("a"))
OK_F(follow_id_semicolon, SEMI, ID("a"))
OK_F(follow_int_semicolon, SEMI, N(1))
OK_F(follow_int_eof, END, N(1))
OK_F(follow_string_dedent, DEDENT, S("x"))
OK_F(follow_unit_dedent, DEDENT, LP, RP) /* else -> () as the last line */
OK_F(follow_unit_eof, END, LP, RP)
OK_F(follow_paren_semicolon, SEMI, LP, ID("a"), RP)
OK_F(follow_neg_then, KW(THEN), NEG, ID("a"), LT, N(0))

/* ================================================================== */
/* base: function call as the whole expression (arguments are terms)  */
/* val x = foo(a)  /  return foo(1)  /  def f() = foo(a)               */
/* ================================================================== */

OK(call_no_args, ID("readInt"), LP, RP)
OK(call_one_id, ID("factorial"), LP, ID("n"), RP)
OK(call_one_int, ID("chr"), LP, N(65), RP)
OK(call_one_double, ID("toInt"), LP, D(2.5), RP)
OK(call_one_string, ID("strLength"), LP, S("abc"), RP)
OK(call_unit_arg, ID("print"), LP, LP, RP, RP)
OK(call_two_args, ID("ord"), LP, ID("s"), COMMA, N(0), RP)
OK(call_three_args, ID("subStr"), LP, S("abcd"), COMMA, N(1), COMMA, N(3),
   RP)
OK(call_mixed_args, ID("f"), LP, ID("a"), COMMA, N(1), COMMA, S("s"), COMMA,
   D(2.5), COMMA, ID("b"), RP)
OK_F(call_follow_eof, END, ID("print"), LP, ID("x"), RP)
OK_F(call_follow_dedent, DEDENT, ID("print"), LP, ID("x"), RP)
OK_F(call_follow_semicolon, SEMI, ID("print"), LP, ID("x"), RP)

/* ================================================================== */
/* base: invalid expressions -> exit 2                                 */
/* ================================================================== */

/* missing expression */
BAD(bad_empty_lf, LF)
BAD(bad_empty_eof, END)
BAD(bad_empty_dedent, DEDENT)
BAD(bad_empty_semicolon, SEMI)
BAD(bad_empty_then, KW(THEN))
BAD(bad_empty_do, KW(DO))
BAD(bad_starts_with_rparen, RP, LF)
BAD(bad_starts_with_comma, COMMA, ID("a"), LF)
BAD(bad_starts_with_assign, ASSIGN, ID("a"), LF)
BAD(bad_starts_with_dot, DOT, ID("a"), LF)
BAD(bad_starts_with_kw_val, KW(VAL), ID("a"), LF)
BAD(bad_starts_with_kw_while, KW(WHILE), ID("a"), LF)
BAD(bad_starts_with_kw_def, KW(DEF), ID("a"), LF)
BAD(bad_starts_with_kw_return, KW(RETURN), ID("a"), LF)
BAD(bad_starts_with_type_int, KW(INT), LF)
BAD(bad_starts_with_type_string, KW(STRING), LF)

/* missing right operand */
BAD(bad_trailing_add, ID("a"), ADD, LF)
BAD(bad_trailing_sub, ID("a"), SUB, LF)
BAD(bad_trailing_mul, ID("a"), MUL, LF)
BAD(bad_trailing_div, ID("a"), DIV, LF)
BAD(bad_trailing_lt, ID("a"), LT, LF)
BAD(bad_trailing_le, ID("a"), LE, LF)
BAD(bad_trailing_gt, ID("a"), GT, LF)
BAD(bad_trailing_ge, ID("a"), GE, LF)
BAD(bad_trailing_eq, ID("a"), EQ, LF)
BAD(bad_trailing_ne, ID("a"), NE, LF)
BAD(bad_trailing_op_before_eof, ID("a"), ADD, END)
BAD(bad_trailing_op_before_then, ID("x"), LT, KW(THEN))
BAD(bad_trailing_op_before_do, ID("x"), MUL, KW(DO))
BAD(bad_trailing_op_literal, N(1), ADD, LF)
BAD(bad_trailing_op_after_parens, LP, ID("a"), RP, MUL, LF)
BAD(bad_lone_minus, NEG, LF)
BAD(bad_minus_minus_nothing, ID("a"), SUB, NEG, LF)

/* missing left operand (a line cannot start with a binary operator) */
BAD(bad_leading_mul, MUL, ID("a"), LF)
BAD(bad_leading_div, DIV, ID("a"), LF)
BAD(bad_leading_lt, LT, ID("a"), LF)
BAD(bad_leading_ge, GE, ID("a"), LF)
BAD(bad_leading_eq, EQ, ID("a"), LF)
BAD(bad_leading_ne, NE, ID("a"), LF)

/* two binary operators in a row */
BAD(bad_add_mul, ID("a"), ADD, MUL, ID("b"), LF)
BAD(bad_mul_mul, ID("a"), MUL, MUL, ID("b"), LF)
BAD(bad_mul_div, ID("a"), MUL, DIV, ID("b"), LF)
BAD(bad_lt_eq, ID("a"), LT, EQ, ID("b"), LF)
BAD(bad_eq_assign, ID("a"), EQ, ASSIGN, ID("b"), LF)
BAD(bad_sub_mul, ID("a"), SUB, MUL, ID("b"), LF)

/* parentheses */
BAD(bad_lparen_only, LP, LF)
BAD(bad_unclosed, LP, ID("a"), ADD, ID("b"), LF)
BAD(bad_unclosed_nested, LP, LP, ID("a"), RP, LF)
BAD(bad_unclosed_before_eof, LP, ID("a"), END)
BAD(bad_unclosed_before_then, LP, ID("a"), LT, ID("b"), KW(THEN))
BAD(bad_paren_operator_only, LP, ADD, RP, LF)
BAD(bad_paren_trailing_op, LP, ID("a"), ADD, RP, LF)
BAD(bad_paren_leading_op, LP, MUL, ID("a"), RP, LF)
BAD(bad_paren_two_ids, LP, ID("a"), ID("b"), RP, LF)
BAD(bad_paren_two_ints, LP, N(1), N(2), RP, LF)
BAD(bad_paren_id_literal, LP, ID("a"), N(1), RP, LF)
BAD(bad_paren_comma, LP, ID("a"), COMMA, ID("b"), RP, LF)
BAD(bad_paren_unit_then_op_inside, LP, LP, RP, ADD, RP, LF)

/* relational operators are not associative and cannot be chained
 * (spec section 3: "bez asociativity", "Řetězení relačních operátorů není
 * povoleno") */
BAD(bad_chain_lt_lt, ID("a"), LT, ID("b"), LT, ID("c"), LF)
BAD(bad_chain_le_ge, ID("a"), LE, ID("b"), GE, ID("c"), LF)
BAD(bad_chain_gt_lt, ID("a"), GT, ID("b"), LT, ID("c"), LF)
BAD(bad_chain_lt_le, N(1), LT, N(2), LE, N(3), LF)
BAD(bad_chain_eq_eq, ID("a"), EQ, ID("b"), EQ, ID("c"), LF)
BAD(bad_chain_ne_eq, ID("a"), NE, ID("b"), EQ, ID("c"), LF)
BAD(bad_chain_eq_ne, ID("a"), EQ, ID("b"), NE, ID("c"), LF)
BAD(bad_chain_with_arith, ID("a"), ADD, N(1), LT, ID("b"), LT, ID("c"),
    MUL, N(2), LF)

/* function call syntax */
BAD(bad_call_unclosed_empty, ID("f"), LP, LF)
BAD(bad_call_unclosed_arg, ID("f"), LP, ID("a"), LF)
BAD(bad_call_unclosed_comma, ID("f"), LP, ID("a"), COMMA, LF)
BAD(bad_call_unclosed_eof, ID("f"), LP, ID("a"), END)
BAD(bad_call_leading_comma, ID("f"), LP, COMMA, ID("a"), RP, LF)
BAD(bad_call_only_comma, ID("f"), LP, COMMA, RP, LF)
BAD(bad_call_double_comma, ID("f"), LP, ID("a"), COMMA, COMMA, ID("b"), RP,
    LF)
BAD(bad_call_missing_comma, ID("f"), LP, ID("a"), ID("b"), RP, LF)
BAD(bad_call_missing_comma_literals, ID("f"), LP, N(1), N(2), RP, LF)
BAD(bad_call_arg_trailing_op, ID("f"), LP, ID("a"), ADD, RP, LF)
BAD(bad_call_arg_leading_op, ID("f"), LP, MUL, ID("a"), RP, LF)

/* ================================================================== */
/* base: regressions (stack growth, repeated use, no over-reading)    */
/* ================================================================== */

/* deeper than any small fixed-size stack (expression.c starts at 100) */
START_TEST(deep_parens_300) {
  enum { DEPTH = 300 };
  for (int i = 0; i < DEPTH; i++)
    PUSH(LP);
  PUSH(ID("x"));
  for (int i = 0; i < DEPTH; i++)
    PUSH(RP);
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

START_TEST(deep_parens_arith_200) {
  /* (((x + 1) + 1) + 1) ... */
  enum { DEPTH = 200 };
  for (int i = 0; i < DEPTH; i++)
    PUSH(LP);
  PUSH(ID("x"));
  for (int i = 0; i < DEPTH; i++)
    PUSH(ADD, N(1), RP);
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

START_TEST(deep_right_nested_200) {
  /* x * (x * (x * ( ... x))) */
  enum { DEPTH = 200 };
  for (int i = 0; i < DEPTH; i++)
    PUSH(ID("x"), MUL, LP);
  PUSH(ID("x"));
  for (int i = 0; i < DEPTH; i++)
    PUSH(RP);
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

START_TEST(long_operator_chain_500) {
  static const TokenType ops[] = {TYPE_PLUS, TYPE_MINUS, TYPE_MUL, TYPE_DIV};
  PUSH(ID("a"));
  for (int i = 0; i < 500; i++) {
    mock_push(mk(ops[i % 4]));
    PUSH((i % 2) ? N(i) : ID("b"));
  }
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

START_TEST(long_unary_minus_chain_200) {
  for (int i = 0; i < 200; i++)
    PUSH(NEG);
  PUSH(ID("x"));
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

START_TEST(call_many_args_200) {
  PUSH(ID("f"), LP, ID("a0"));
  for (int i = 1; i < 200; i++)
    PUSH(COMMA, (i % 2) ? N(i) : ID("a"));
  PUSH(RP);
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

/* unclosed parenthesis deep in the expression must still be reported */
START_TEST(deep_unclosed_paren_is_error) {
  for (int i = 0; i < 150; i++)
    PUSH(LP);
  PUSH(ID("x"));
  for (int i = 0; i < 149; i++)
    PUSH(RP);
  PUSH(LF, SENTINEL);
  expect_exit();
}
END_TEST

/* the parser can be called again for the next statement */
START_TEST(two_expressions_in_a_row) {
  token_t lf = LF;
  PUSH(ID("a"), ADD, ID("b"), lf, ID("c"), MUL, LP, ID("d"), SUB, N(1), RP,
       lf, SENTINEL);
  prime();
  ck_assert_int_eq(parse_expression(&cur, NULL, &out), EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS); /* skip LF */
  parse_and_expect_stop(&lf);
}
END_TEST

START_TEST(many_expressions_in_a_row) {
  /* a + b; -c; (d); f(x); 1 < 2; ... repeated, separated by ';' */
  enum { ROUNDS = 60 };
  for (int i = 0; i < ROUNDS; i++) {
    switch (i % 5) {
    case 0: PUSH(ID("a"), ADD, ID("b"), SEMI); break;
    case 1: PUSH(NEG, ID("c"), SEMI); break;
    case 2: PUSH(LP, ID("d"), RP, SEMI); break;
    case 3: PUSH(ID("f"), LP, ID("x"), RP, SEMI); break;
    default: PUSH(N(1), LT, N(2), SEMI); break;
    }
  }
  PUSH(SENTINEL);
  prime();
  for (int i = 0; i < ROUNDS; i++) {
    ck_assert_int_eq(parse_expression(&cur, NULL, &out), EXIT_SUCCESS);
    ck_assert_msg(cur.type == TYPE_SEMICOLON,
                  "round %d ended on %s instead of ';'", i, tok_name(cur.type));
    if (i + 1 < ROUNDS)
      ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  }
  ck_assert_uint_eq(mock_unread(), 1);
}
END_TEST

/* a failed parse after a successful one still reports the error */
START_TEST(error_after_successful_parse) {
  PUSH(ID("a"), ADD, ID("b"), LF, ID("c"), MUL, LF, SENTINEL);
  prime();
  ck_assert_int_eq(parse_expression(&cur, NULL, &out), EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  parse_expression(&cur, NULL, &out);
  ck_abort_msg("second expression 'c *' was accepted");
}
END_TEST

/* every token of the expression is consumed exactly once */
START_TEST(token_count_is_exact) {
  PUSH(ID("a"), ADD, LP, ID("b"), MUL, N(2), RP, LF, SENTINEL);
  prime();
  ck_assert_int_eq(parse_expression(&cur, NULL, &out), EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  /* 7 expression tokens + the follow token */
  ck_assert_uint_eq(mock_calls(), 8);
}
END_TEST

/* ================================================================== */
/* base: scanner errors are passed on with the scanner's exit code     */
/* (call 0 is the caller's prime; the parser makes calls 1, 2, ...)    */
/* ================================================================== */

START_TEST(lex_error_after_identifier) {
  PUSH(ID("a"), ADD, ID("b"), LF, SENTINEL);
  mock_fail_at(1);
  expect_exit();
}
END_TEST

START_TEST(lex_error_after_literal) {
  PUSH(N(1), ADD, N(2), LF, SENTINEL);
  mock_fail_at(1);
  expect_exit();
}
END_TEST

START_TEST(lex_error_after_operator) {
  PUSH(ID("a"), ADD, ID("b"), LF, SENTINEL);
  mock_fail_at(2);
  expect_exit();
}
END_TEST

START_TEST(lex_error_on_follow_token) {
  PUSH(ID("a"), ADD, ID("b"), LF, SENTINEL);
  mock_fail_at(3);
  expect_exit();
}
END_TEST

START_TEST(lex_error_inside_parens) {
  PUSH(LP, ID("a"), MUL, ID("b"), RP, LF, SENTINEL);
  mock_fail_at(3);
  expect_exit();
}
END_TEST

START_TEST(lex_error_inside_call) {
  PUSH(ID("f"), LP, ID("a"), COMMA, ID("b"), RP, LF, SENTINEL);
  mock_fail_at(3);
  expect_exit();
}
END_TEST

START_TEST(intern_error_is_passed_on) {
  PUSH(ID("a"), ADD, ID("b"), LF, SENTINEL);
  mock_fail_with(2, INTERN_ERR);
  expect_exit();
}
END_TEST

START_TEST(intern_error_on_follow_token) {
  PUSH(N(1), LF, SENTINEL);
  mock_fail_with(1, INTERN_ERR);
  expect_exit();
}
END_TEST

/* ================================================================== */
/* base: the caller already read the second token (lookahead_token)    */
/* parser.c reads the token after an identifier to tell `x = ...` from */
/* an expression statement, then hands both tokens to the parser.      */
/* ================================================================== */

OK_LA(la_add, ID("x"), ADD, N(1))
OK_LA(la_sub_is_binary, ID("x"), SUB, N(1))
OK_LA(la_sub_then_unary_minus, ID("x"), SUB, NEG, N(1))
OK_LA(la_mul, ID("x"), MUL, ID("y"))
OK_LA(la_div, ID("x"), DIV, N(2))
OK_LA(la_mul_before_add, ID("a"), MUL, ID("b"), ADD, ID("c"))
OK_LA(la_add_before_mul, ID("a"), ADD, ID("b"), MUL, ID("c"))
OK_LA(la_add_parens, ID("a"), ADD, LP, ID("b"), SUB, N(1), RP)
OK_LA(la_relational, ID("a"), LT, N(3))
OK_LA(la_equality, ID("a"), EQ, ID("b"))
OK_LA(la_relational_of_sums, ID("a"), ADD, N(1), GE, ID("b"), MUL, N(2))
OK_LA(la_long_chain, ID("a"), ADD, ID("b"), SUB, ID("c"), ADD, ID("d"), SUB,
      ID("e"))
OK_LA(la_call_no_args, ID("f"), LP, RP)
OK_LA(la_call_one_arg, ID("print"), LP, ID("x"), RP)
OK_LA(la_call_literal_arg, ID("print"), LP, S("hello"), RP)
OK_LA(la_call_two_args, ID("f"), LP, ID("a"), COMMA, N(2), RP)
OK_LA(la_call_unit_arg, ID("f"), LP, LP, RP, RP)
/* the second token does not have to follow an identifier */
OK_LA(la_literal_first, N(1), ADD, ID("x"))
OK_LA(la_paren_first, LP, ID("x"), RP)
OK_LA(la_paren_sum_first, LP, ID("x"), ADD, N(1), RP, MUL, N(2))
OK_LA(la_unary_minus_first, NEG, ID("x"), ADD, N(1))
OK_LA(la_unary_minus_twice, NEG, NEG, ID("x"))

/* the second token is already the token after the expression: nothing may be
 * read from the scanner */
#define OK_LA_ONLY(name, first, follow)                                        \
  START_TEST(name) {                                                           \
    token_t f_ = follow;                                                       \
    PUSH(SENTINEL);                                                            \
    give_two(first, f_);                                                       \
    parse_and_expect_stop(&f_);                                                \
    ck_assert_uint_eq(mock_calls(), 0);                                        \
  }                                                                            \
  END_TEST

OK_LA_ONLY(la_bare_id_before_lf, ID("x"), LF)
OK_LA_ONLY(la_bare_id_before_semicolon, ID("x"), SEMI)
OK_LA_ONLY(la_bare_id_before_dedent, ID("x"), DEDENT)
OK_LA_ONLY(la_bare_id_before_eof, ID("x"), END)
OK_LA_ONLY(la_bare_literal_before_lf, N(7), LF)
OK_LA_ONLY(la_bare_id_before_then, ID("x"), KW(THEN))
OK_LA_ONLY(la_bare_id_before_identifier, ID("lo"), ID("to"))

/* the handed-in token is used exactly once: `x + 1` reads `1` and the
 * follow token from the scanner, nothing more */
START_TEST(la_token_count_is_exact) {
  token_t f = LF;
  PUSH(LP, ID("b"), MUL, N(2), RP, f, SENTINEL);
  give_two(ID("a"), ADD);
  parse_and_expect_stop(&f);
  /* 5 tokens after `a +`, plus the follow token */
  ck_assert_uint_eq(mock_calls(), 6);
}
END_TEST

/* the next expression (no lookahead) must not see the old second token */
START_TEST(la_then_plain_expression) {
  token_t lf = LF;
  PUSH(N(1), lf, ID("c"), MUL, N(3), lf, SENTINEL);
  give_two(ID("a"), ADD);
  ck_assert_int_eq(parse_expression(&cur, &second, &out), EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS); /* skip LF */
  second_ptr = NULL;
  parse_and_expect_stop(&lf);
}
END_TEST

/* two statements in a row, both with a handed-in second token */
START_TEST(la_twice_in_a_row) {
  token_t lf = LF;
  PUSH(N(1), lf, /* second statement: */ ID("y"), RP, lf, SENTINEL);
  give_two(ID("a"), ADD);
  ck_assert_int_eq(parse_expression(&cur, &second, &out), EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  give_two(ID("print"), LP);
  parse_and_expect_stop(&lf);
}
END_TEST

BAD_LA(la_bad_trailing_op, ID("x"), ADD, LF)
BAD_LA(la_bad_trailing_op_eof, ID("x"), MUL, END)
BAD_LA(la_bad_double_op, ID("x"), ADD, MUL, ID("y"), LF)
BAD_LA(la_bad_unclosed_call, ID("f"), LP, ID("a"), LF)
BAD_LA(la_bad_call_missing_comma, ID("f"), LP, ID("a"), ID("b"), RP, LF)
BAD_LA(la_bad_call_trailing_op_arg, ID("f"), LP, ID("a"), ADD, RP, LF)
BAD_LA(la_bad_unclosed_paren_first, LP, ID("x"), LF)
BAD_LA(la_bad_chained_relational, ID("a"), LT, ID("b"), LT, ID("c"), LF)

/* scanner errors after the handed-in token; call 0 is the parser's first
 * read, because the caller already read both tokens */
START_TEST(la_lex_error_on_first_read) {
  PUSH(N(1), LF, SENTINEL);
  mock_fail_at(0);
  give_two(ID("x"), ADD);
  parse_and_expect_exit();
}
END_TEST

START_TEST(la_lex_error_on_follow_token) {
  PUSH(N(1), LF, SENTINEL);
  mock_fail_at(1);
  give_two(ID("x"), ADD);
  parse_and_expect_exit();
}
END_TEST

START_TEST(la_lex_error_inside_call) {
  PUSH(ID("a"), RP, LF, SENTINEL);
  mock_fail_at(0);
  give_two(ID("f"), LP);
  parse_and_expect_exit();
}
END_TEST

START_TEST(la_intern_error_is_passed_on) {
  PUSH(N(1), LF, SENTINEL);
  mock_fail_with(1, INTERN_ERR);
  give_two(ID("x"), ADD);
  parse_and_expect_exit();
}
END_TEST

/* FUNEXP with a handed-in second token */
OK_LA(la_fx_call_plus_literal, ID("f"), LP, ID("a"), RP, ADD, N(1))
OK_LA(la_fx_call_expr_arg, ID("f"), LP, ID("a"), ADD, N(1), RP)
OK_LA(la_fx_nested_call, ID("f"), LP, ID("g"), LP, ID("x"), RP, RP)
OK_LA(la_fx_nested_call_args, ID("f"), LP, ID("g"), LP, ID("x"), COMMA, N(1),
      RP, COMMA, ID("h"), LP, RP, RP)
OK_LA(la_fx_id_plus_call, ID("x"), ADD, ID("f"), LP, ID("y"), RP)

/* VALMEM / EXTKW with a handed-in second token */
OK_LA(la_vm_member, ID("x"), DOT, ID("toString"))
OK_LA(la_vm_member_chain, ID("x"), DOT, ID("floor"), DOT, ID("toInt"))
OK_LA(la_ext_method_call, ID("x"), DOT, ID("plus"), LP, N(12), RP)
OK_LA(la_ext_method_no_args, ID("x"), DOT, ID("foo"), LP, RP)
BAD_LA(la_bad_member_missing_name, ID("x"), DOT, LF)

/* ================================================================== */
/* FUNEXP: function calls inside expressions, any expression as arg    */
/* ================================================================== */

OK(fx_call_plus_literal, ID("f"), LP, ID("a"), RP, ADD, N(1))
OK(fx_literal_plus_call, N(1), ADD, ID("f"), LP, ID("a"), RP)
OK(fx_call_times_call, ID("f"), LP, ID("a"), RP, MUL, ID("g"), LP, ID("b"),
   RP)
OK(fx_no_arg_call_in_expr, ID("readInt"), LP, RP, ADD, N(1))
OK(fx_arg_expression, ID("f"), LP, ID("a"), ADD, ID("b"), RP)
OK(fx_arg_parens, ID("f"), LP, ID("a"), MUL, LP, ID("b"), SUB, ID("c"), RP,
   RP)
OK(fx_arg_negative, ID("f"), LP, NEG, ID("a"), RP)
OK(fx_arg_parenthesized_id, ID("f"), LP, LP, ID("a"), RP, RP)
OK(fx_args_mixed, ID("f"), LP, ID("a"), COMMA, ID("b"), ADD, ID("c"), COMMA,
   NEG, ID("d"), RP)
OK(fx_arg_relational, ID("f"), LP, ID("a"), LT, ID("b"), RP)
OK(fx_nested_calls, ID("f"), LP, ID("g"), LP, ID("h"), LP, ID("x"), RP, RP,
   RP)
OK(fx_call_in_parens, LP, ID("f"), LP, ID("a"), RP, RP, ADD, N(1))
OK(fx_negated_call, NEG, ID("f"), LP, ID("a"), RP)
OK(fx_call_relational, ID("f"), LP, ID("a"), RP, LT, ID("g"), LP, ID("b"),
   RP)
OK(fx_call_eq_zero, ID("f"), LP, RP, EQ, N(0))
OK(fx_complex_args, ID("f"), LP, ID("g"), LP, ID("a"), RP, ADD, LP, ID("b"),
   MUL, ID("c"), RP, COMMA, ID("h"), LP, RP, RP)
/* val result = 2 * factorial(readInt() + 1) */
OK(fx_spec_example_1, N(2), MUL, ID("factorial"), LP, ID("readInt"), LP, RP,
   ADD, N(1), RP)
/* print(toStr(result + strLength(subStr("abcd", 1, 3)))) */
OK(fx_spec_example_2, ID("print"), LP, ID("toStr"), LP, ID("result"), ADD,
   ID("strLength"), LP, ID("subStr"), LP, S("abcd"), COMMA, N(1), COMMA,
   N(3), RP, RP, RP, RP)
OK_F(fx_follow_then, KW(THEN), ID("f"), LP, ID("x"), RP, GT, N(0))
OK_F(fx_follow_do, KW(DO), ID("strLength"), LP, ID("s"), RP, LT, N(10))
OK_F(fx_follow_semicolon, SEMI, ID("f"), LP, ID("x"), RP, ADD, N(1))

BAD(fx_bad_arg_trailing_op, ID("f"), LP, ID("a"), COMMA, ID("b"), ADD, RP,
    LF)
BAD(fx_bad_inner_unclosed, ID("f"), LP, ID("g"), LP, ID("a"), RP, LF)
BAD(fx_bad_call_after_op_unclosed, N(1), ADD, ID("f"), LP, LF)
BAD(fx_bad_arg_unclosed_paren, ID("f"), LP, LP, ID("a"), COMMA, ID("b"), RP,
    LF)
BAD(fx_bad_arg_relational_chain, ID("f"), LP, ID("a"), LT, ID("b"), LT,
    ID("c"), RP, LF)

START_TEST(fx_deep_nested_calls_150) {
  enum { DEPTH = 150 };
  for (int i = 0; i < DEPTH; i++)
    PUSH(ID("f"), LP);
  PUSH(ID("x"));
  for (int i = 0; i < DEPTH; i++)
    PUSH(RP);
  token_t f = LF;
  PUSH(f, SENTINEL);
  expect_ok(&f);
}
END_TEST

/* ================================================================== */
/* BOOLTHEN: true/false, !, &&, ||                                     */
/* priority: ! above *, && below relational, || below &&               */
/* ================================================================== */

OK(bool_true, B_TRUE)
OK(bool_false, B_FALSE)
OK(bool_not_id, NOT, ID("a"))
OK(bool_not_true, NOT, B_TRUE)
OK(bool_not_not, NOT, NOT, ID("a"))
OK(bool_not_parens, NOT, LP, ID("a"), LT, ID("b"), RP)
OK(bool_and, ID("a"), AND, ID("b"))
OK(bool_or, ID("a"), OR, ID("b"))
OK(bool_and_chain, ID("a"), AND, ID("b"), AND, ID("c"))
OK(bool_or_chain, ID("a"), OR, ID("b"), OR, ID("c"))
OK(bool_and_then_or, ID("a"), AND, ID("b"), OR, ID("c"))
OK(bool_or_then_and, ID("a"), OR, ID("b"), AND, ID("c"))
OK(bool_rel_and_rel, ID("a"), LT, ID("b"), AND, ID("c"), GT, ID("d"))
OK(bool_eq_or_ne, ID("a"), EQ, ID("b"), OR, ID("c"), NE, ID("d"))
OK(bool_not_and_not, NOT, ID("a"), AND, NOT, ID("b"))
OK(bool_not_group_or, NOT, LP, ID("a"), AND, ID("b"), RP, OR, ID("c"))
OK(bool_group_and, LP, ID("a"), OR, ID("b"), RP, AND, ID("c"))
OK(bool_literals_eq, B_TRUE, EQ, B_FALSE)
OK(bool_ne_literal, ID("a"), NE, B_TRUE)
OK(bool_not_eq, NOT, ID("a"), EQ, ID("b"))
OK(bool_compare_comparisons, ID("a"), LT, ID("b"), EQ, ID("c"), GT, ID("d"))
OK(bool_arith_rel_logic, ID("a"), ADD, N(1), LT, ID("b"), MUL, N(2), AND,
   NOT, ID("c"), OR, NEG, ID("x"), GE, N(0))
OK(bool_parens_true, LP, B_TRUE, RP)
OK_F(bool_follow_then, KW(THEN), ID("x"), LT, N(0), OR, ID("x"), GT, N(10))
OK_F(bool_follow_do, KW(DO), NOT, ID("done"))
OK_F(bool_true_follow_do, KW(DO), B_TRUE)

BAD(bool_bad_lone_not, NOT, LF)
BAD(bool_bad_not_before_then, NOT, KW(THEN))
BAD(bool_bad_trailing_and, ID("a"), AND, LF)
BAD(bool_bad_trailing_or, ID("a"), OR, LF)
BAD(bool_bad_trailing_or_then, ID("a"), AND, ID("b"), OR, KW(THEN))
BAD(bool_bad_leading_and, AND, ID("a"), LF)
BAD(bool_bad_leading_or, OR, ID("a"), LF)
BAD(bool_bad_and_or, ID("a"), AND, OR, ID("b"), LF)
BAD(bool_bad_or_and, ID("a"), OR, AND, ID("b"), LF)
BAD(bool_bad_not_and, NOT, AND, ID("a"), LF)
BAD(bool_bad_paren_not, LP, NOT, RP, LF)
BAD(bool_bad_eq_chain, B_TRUE, EQ, ID("a"), EQ, ID("b"), LF)

/* ================================================================== */
/* CONTROL: expressions inside for headers and one-line if-expressions */
/* (to/until/by are ordinary identifiers that end the expression)     */
/* ================================================================== */

OK_F(ctl_range_from_to, ID("to"), N(1))
OK_F(ctl_range_from_until, ID("until"), N(0))
OK_F(ctl_range_from_id_to, ID("to"), ID("a"))
OK_F(ctl_range_from_expr_to, ID("to"), ID("a"), ADD, N(1))
OK_F(ctl_range_from_neg_to, ID("to"), NEG, N(1))
OK_F(ctl_range_from_parens_until, ID("until"), LP, ID("a"), RP)
OK_F(ctl_range_to_by, ID("by"), ID("n"), SUB, N(1))
OK_F(ctl_range_to_do, KW(DO), N(10))
OK_F(ctl_range_until_id_do, KW(DO), ID("limit"))
OK_F(ctl_range_by_do, KW(DO), N(2))
OK_F(ctl_range_by_neg_do, KW(DO), NEG, N(1))
OK_F(ctl_guard_ne, LF, ID("i"), NE, N(3))
OK_F(ctl_if_expr_then_branch, KW(ELSE), N(0), SUB, ID("x"))
OK_F(ctl_if_expr_then_id, KW(ELSE), ID("x"))
OK_F(ctl_if_expr_then_parens, KW(ELSE), LP, ID("a"), ADD, ID("b"), RP)
OK_F(ctl_if_expr_then_literal, KW(ELSE), S("yes"))
OK_F(ctl_if_expr_then_unit, KW(ELSE), LP, RP)

BAD(ctl_bad_trailing_op_before_else, ID("a"), SUB, KW(ELSE))

/* CONTROL + FUNEXP */
OK_F(ctlfx_range_call_until, ID("until"), ID("f"), LP, ID("n"), RP)
OK_F(ctlfx_range_to_call, ID("until"), ID("strLength"), LP, ID("s"), RP)
OK_F(ctlfx_range_call_do, KW(DO), ID("f"), LP, ID("n"), RP, ADD, N(1))

/* ================================================================== */
/* VALMEM: expr.toString / .toInt / .floor / .length                   */
/* ================================================================== */

OK(vm_id_to_string, ID("x"), DOT, ID("toString"))
OK(vm_string_length, S("abc"), DOT, ID("length"))
OK(vm_int_to_string, N(5), DOT, ID("toString"))
OK(vm_double_to_int, D(2.5), DOT, ID("toInt"))
OK(vm_unit_to_string, LP, RP, DOT, ID("toString"))
OK(vm_chain_floor_to_int, ID("number"), DOT, ID("floor"), DOT, ID("toInt"))
OK(vm_chain_three, ID("d"), DOT, ID("floor"), DOT, ID("toString"), DOT,
   ID("length"))
OK(vm_parens_receiver, LP, D(1.2345), RP, DOT, ID("toString"))
OK(vm_parens_expr_receiver, LP, ID("a"), ADD, ID("b"), RP, DOT,
   ID("toString"))
OK(vm_in_arith_left, ID("s"), DOT, ID("length"), ADD, N(1))
OK(vm_in_arith_right, N(1), ADD, ID("s"), DOT, ID("length"))
OK(vm_both_operands, ID("a"), DOT, ID("toInt"), MUL, ID("b"), DOT,
   ID("toInt"))
OK(vm_negated, NEG, ID("x"), DOT, ID("floor"))
OK(vm_in_relational, ID("x"), DOT, ID("floor"), LT, ID("y"))
OK(vm_concat, ID("x"), DOT, ID("toString"), ADD, S("s"))
OK(vm_in_parens, LP, ID("s"), DOT, ID("length"), RP)
OK_F(vm_follow_then, KW(THEN), ID("s"), DOT, ID("length"), GT, N(0))

BAD(vm_bad_dot_then_lf, ID("x"), DOT, LF)
BAD(vm_bad_double_dot, ID("x"), DOT, DOT, ID("length"), LF)
BAD(vm_bad_dot_int, ID("x"), DOT, N(5), LF)
BAD(vm_bad_dot_string, ID("x"), DOT, S("length"), LF)
BAD(vm_bad_dot_operator, ID("x"), DOT, ADD, ID("y"), LF)
BAD(vm_bad_dot_lparen, ID("x"), DOT, LP, RP, LF)
BAD(vm_bad_chain_trailing_dot, ID("x"), DOT, ID("toString"), DOT, LF)
BAD(vm_bad_op_then_dot, ID("x"), ADD, DOT, ID("length"), LF)

/* VALMEM + FUNEXP */
OK(vmfx_call_receiver, ID("f"), LP, ID("x"), RP, DOT, ID("toString"))
OK(vmfx_member_as_arg, ID("f"), LP, ID("s"), DOT, ID("length"), RP)
OK(vmfx_member_chain_arg, ID("print"), LP, ID("n"), DOT, ID("floor"), DOT,
   ID("toInt"), RP)

/* ================================================================== */
/* EXTKW: extension method calls x.m, x.m(), x.m(args)                 */
/* ================================================================== */

OK(ext_no_params, ID("x"), DOT, ID("twice"))
OK(ext_empty_params, ID("x"), DOT, ID("foo"), LP, RP)
OK(ext_one_arg, ID("x"), DOT, ID("plus"), LP, N(12), RP)
OK(ext_id_arg, ID("x"), DOT, ID("plus"), LP, ID("y"), RP)
OK(ext_two_args, ID("x"), DOT, ID("between"), LP, ID("a"), COMMA, ID("b"),
   RP)
OK(ext_literal_receiver, N(6), DOT, ID("plus"), LP, N(1), RP)
OK(ext_string_receiver, S("a"), DOT, ID("foo"), LP, RP)
OK(ext_parens_receiver, LP, ID("a"), ADD, ID("b"), RP, DOT, ID("twice"))
OK(ext_chain, ID("x"), DOT, ID("plus"), LP, N(1), RP, DOT, ID("plus"), LP,
   N(2), RP)
OK(ext_chain_mixed, ID("x"), DOT, ID("plus"), LP, N(1), RP, DOT, ID("twice"),
   DOT, ID("foo"), LP, RP)
OK(ext_in_arith, ID("x"), DOT, ID("twice"), ADD, N(1))
OK(ext_call_in_arith_right, N(1), ADD, ID("x"), DOT, ID("plus"), LP, N(2), RP,
   MUL, N(3))
OK(ext_negated, NEG, ID("x"), DOT, ID("twice"))
OK(ext_negative_arg, ID("x"), DOT, ID("plus"), LP, NEG, N(1), RP)
OK(ext_member_arg, ID("x"), DOT, ID("plus"), LP, ID("y"), DOT, ID("twice"),
   RP)
OK_F(ext_follow_then, KW(THEN), ID("x"), DOT, ID("twice"), GT, N(0))

BAD(ext_bad_unclosed, ID("x"), DOT, ID("plus"), LP, LF)
BAD(ext_bad_unclosed_arg, ID("x"), DOT, ID("plus"), LP, N(1), LF)
BAD(ext_bad_unclosed_comma, ID("x"), DOT, ID("plus"), LP, N(1), COMMA, LF)
BAD(ext_bad_only_comma, ID("x"), DOT, ID("plus"), LP, COMMA, RP, LF)
BAD(ext_bad_missing_comma, ID("x"), DOT, ID("plus"), LP, ID("a"), ID("b"), RP,
    LF)
BAD(ext_bad_dot_args, ID("x"), DOT, LP, N(1), RP, LF)

/* EXTKW + FUNEXP: expression arguments */
OK(extfx_expr_arg, ID("x"), DOT, ID("plus"), LP, ID("a"), ADD, ID("b"), RP)
OK(extfx_call_arg, ID("x"), DOT, ID("plus"), LP, ID("f"), LP, ID("y"), RP, RP)
OK(extfx_call_receiver, ID("f"), LP, ID("y"), RP, DOT, ID("twice"))

/* ================================================================== */
/* PARAMLISTS: several argument lists, parameterless functions         */
/* ================================================================== */

OK(pl_three_lists, ID("add"), LP, ID("x"), RP, LP, ID("y"), RP, LP, N(1), RP)
OK(pl_empty_then_arg, ID("offset"), LP, RP, LP, ID("sum"), RP)
OK(pl_two_empty, ID("f"), LP, RP, LP, RP)
OK(pl_arg_then_empty, ID("f"), LP, ID("a"), RP, LP, RP)
OK(pl_empty_then_two, ID("f"), LP, RP, LP, ID("a"), COMMA, ID("b"), RP)
OK(pl_many_lists, ID("f"), LP, N(1), RP, LP, N(2), RP, LP, N(3), RP, LP, N(4),
   RP, LP, N(5), RP)
/* parameterless functions are allowed in expressions even without FUNEXP */
OK(pl_parameterless_in_expr, ID("answer"), ADD, N(1))
OK(pl_parameterless_as_arg, ID("f"), LP, ID("answer"), RP)
OK_F(pl_follow_semicolon, SEMI, ID("add"), LP, ID("x"), RP, LP, ID("y"), RP)

BAD(pl_bad_second_unclosed, ID("f"), LP, ID("a"), RP, LP, LF)
BAD(pl_bad_second_unclosed_arg, ID("f"), LP, ID("a"), RP, LP, ID("b"), LF)
BAD(pl_bad_second_only_comma, ID("f"), LP, RP, LP, COMMA, RP, LF)
BAD(pl_bad_second_missing_comma, ID("f"), LP, RP, LP, ID("a"), ID("b"), RP,
    LF)

/* PARAMLISTS + FUNEXP */
OK(plfx_in_arith, ID("add"), LP, ID("x"), RP, LP, ID("y"), RP, LP, N(1), RP,
   MUL, N(2))
OK(plfx_expr_args, ID("add"), LP, N(1), ADD, N(2), RP, LP, ID("f"), LP,
   ID("x"), RP, RP, LP, NEG, N(3), RP)

/* PARAMLISTS + EXTKW */
OK(plext_method_lists, ID("x"), DOT, ID("m"), LP, ID("a"), RP, LP, ID("b"),
   RP)

/* ================================================================== */
/* INTERPOLATEDS: s"..." is a term                                     */
/* ================================================================== */

OK(interp_simple, INTERP("hello $name"))
OK(interp_empty, INTERP(""))
OK(interp_spec_example, INTERP("$name${n + 1} costs $$0"))
OK(interp_concat_right, INTERP("a"), ADD, S("b"))
OK(interp_concat_left, S("a"), ADD, INTERP("b$x"))
OK(interp_concat_id, ID("prefix"), ADD, INTERP("$x"), ADD, ID("suffix"))
OK(interp_parenthesized, LP, INTERP("x"), RP)
OK(interp_as_call_arg, ID("print"), LP, INTERP("He said \"hello\", $name."),
   RP)
OK(interp_compare, INTERP("$a"), EQ, S("1"))
OK_F(interp_follow_dedent, DEDENT, INTERP("$x"))

BAD(interp_bad_trailing_op, INTERP("x"), ADD, LF)

/* ================================================================== */
/* suite                                                               */
/* ================================================================== */

static TCase *new_tcase(Suite *s, const char *name, const char *tags) {
  TCase *tc = tcase_create(name);
  tcase_set_tags(tc, tags);
  tcase_add_checked_fixture(tc, setup, NULL);
  tcase_set_timeout(tc, 2); /* a hanging parser fails instead of blocking */
  suite_add_tcase(s, tc);
  return tc;
}

#define T(t) tcase_add_test(tc, t)
#define T_BAD(t) tcase_add_exit_test(tc, t, SYNTAX_ERR)
#define T_EXIT(t, code) tcase_add_exit_test(tc, t, code)

static Suite *expression_suite(void) {
  Suite *s = suite_create("parse_expression");
  TCase *tc;

  tc = new_tcase(s, "base_terms", "base");
  T(term_int);
  T(term_int_zero);
  T(term_int_max);
  T(term_double);
  T(term_double_exponent);
  T(term_string);
  T(term_string_empty);
  T(term_string_with_escapes);
  T(term_identifier);
  T(term_identifier_underscore);
  T(term_identifier_long);
  T(term_unit);
  T(term_unit_in_parens);
  T(term_paren_int);
  T(term_paren_double);
  T(term_paren_string);
  T(term_paren_identifier);
  T(term_three_parens);

  tc = new_tcase(s, "base_arith", "base");
  T(arith_add);
  T(arith_sub);
  T(arith_mul);
  T(arith_div);
  T(arith_add_ids);
  T(arith_sub_ids);
  T(arith_mul_ids);
  T(arith_div_ids);
  T(arith_id_and_literal);
  T(arith_literal_and_id);
  T(arith_int_double);
  T(arith_double_double);
  T(arith_add_then_mul);
  T(arith_mul_then_add);
  T(arith_sub_then_div);
  T(arith_div_then_sub);
  T(arith_left_assoc_sub);
  T(arith_left_assoc_div);
  T(arith_mul_div_mix);
  T(arith_add_sub_mix);
  T(arith_all_four);
  T(arith_spec_example_mul);
  T(arith_parens_left);
  T(arith_parens_right);
  T(arith_parens_both);
  T(arith_parens_whole);
  T(arith_parens_nested);
  T(arith_parens_nested_right);
  T(arith_parens_redundant);
  T(concat_two);
  T(concat_chain);
  T(concat_parenthesized);

  tc = new_tcase(s, "base_unary_minus", "base");
  T(neg_int);
  T(neg_double);
  T(neg_identifier);
  T(neg_parenthesized);
  T(neg_twice);
  T(neg_three_times);
  T(neg_nested_parens);
  T(neg_inside_parens);
  T(neg_at_paren_start);
  T(neg_then_binary_sub);
  T(neg_then_binary_add);
  T(neg_then_mul);
  T(neg_after_sub);
  T(neg_after_add);
  T(neg_after_mul);
  T(neg_after_div);
  T(neg_both_operands);
  T(neg_double_after_sub);
  T(neg_after_lt);
  T(neg_before_eq);
  T(neg_spec_example);

  tc = new_tcase(s, "base_relational", "base");
  T(rel_lt);
  T(rel_le);
  T(rel_gt);
  T(rel_ge);
  T(rel_eq);
  T(rel_ne);
  T(rel_literals);
  T(rel_int_double);
  T(rel_strings);
  T(rel_string_eq);
  T(rel_arith_both_sides);
  T(rel_eq_arith_both_sides);
  T(rel_parens_operands);
  T(rel_parens_arith);
  T(rel_negatives);
  T(rel_whole_in_parens);
  T(rel_spec_example_if);
  T(rel_spec_example_while);

  tc = new_tcase(s, "base_follow_token", "base");
  T(follow_eof);
  T(follow_dedent);
  T(follow_semicolon);
  T(follow_then);
  T(follow_do);
  T(follow_then_parens);
  T(follow_do_arith);
  T(follow_id_eof);
  T(follow_id_dedent);
  T(follow_id_semicolon);
  T(follow_int_semicolon);
  T(follow_int_eof);
  T(follow_string_dedent);
  T(follow_unit_dedent);
  T(follow_unit_eof);
  T(follow_paren_semicolon);
  T(follow_neg_then);

  tc = new_tcase(s, "base_call", "base");
  T(call_no_args);
  T(call_one_id);
  T(call_one_int);
  T(call_one_double);
  T(call_one_string);
  T(call_unit_arg);
  T(call_two_args);
  T(call_three_args);
  T(call_mixed_args);
  T(call_follow_eof);
  T(call_follow_dedent);
  T(call_follow_semicolon);

  tc = new_tcase(s, "base_invalid", "base");
  T_BAD(bad_empty_lf);
  T_BAD(bad_empty_eof);
  T_BAD(bad_empty_dedent);
  T_BAD(bad_empty_semicolon);
  T_BAD(bad_empty_then);
  T_BAD(bad_empty_do);
  T_BAD(bad_starts_with_rparen);
  T_BAD(bad_starts_with_comma);
  T_BAD(bad_starts_with_assign);
  T_BAD(bad_starts_with_dot);
  T_BAD(bad_starts_with_kw_val);
  T_BAD(bad_starts_with_kw_while);
  T_BAD(bad_starts_with_kw_def);
  T_BAD(bad_starts_with_kw_return);
  T_BAD(bad_starts_with_type_int);
  T_BAD(bad_starts_with_type_string);
  T_BAD(bad_trailing_add);
  T_BAD(bad_trailing_sub);
  T_BAD(bad_trailing_mul);
  T_BAD(bad_trailing_div);
  T_BAD(bad_trailing_lt);
  T_BAD(bad_trailing_le);
  T_BAD(bad_trailing_gt);
  T_BAD(bad_trailing_ge);
  T_BAD(bad_trailing_eq);
  T_BAD(bad_trailing_ne);
  T_BAD(bad_trailing_op_before_eof);
  T_BAD(bad_trailing_op_before_then);
  T_BAD(bad_trailing_op_before_do);
  T_BAD(bad_trailing_op_literal);
  T_BAD(bad_trailing_op_after_parens);
  T_BAD(bad_lone_minus);
  T_BAD(bad_minus_minus_nothing);
  T_BAD(bad_leading_mul);
  T_BAD(bad_leading_div);
  T_BAD(bad_leading_lt);
  T_BAD(bad_leading_ge);
  T_BAD(bad_leading_eq);
  T_BAD(bad_leading_ne);
  T_BAD(bad_add_mul);
  T_BAD(bad_mul_mul);
  T_BAD(bad_mul_div);
  T_BAD(bad_lt_eq);
  T_BAD(bad_eq_assign);
  T_BAD(bad_sub_mul);
  T_BAD(bad_lparen_only);
  T_BAD(bad_unclosed);
  T_BAD(bad_unclosed_nested);
  T_BAD(bad_unclosed_before_eof);
  T_BAD(bad_unclosed_before_then);
  T_BAD(bad_paren_operator_only);
  T_BAD(bad_paren_trailing_op);
  T_BAD(bad_paren_leading_op);
  T_BAD(bad_paren_two_ids);
  T_BAD(bad_paren_two_ints);
  T_BAD(bad_paren_id_literal);
  T_BAD(bad_paren_comma);
  T_BAD(bad_paren_unit_then_op_inside);
  T_BAD(bad_chain_lt_lt);
  T_BAD(bad_chain_le_ge);
  T_BAD(bad_chain_gt_lt);
  T_BAD(bad_chain_lt_le);
  T_BAD(bad_chain_eq_eq);
  T_BAD(bad_chain_ne_eq);
  T_BAD(bad_chain_eq_ne);
  T_BAD(bad_chain_with_arith);
  T_BAD(bad_call_unclosed_empty);
  T_BAD(bad_call_unclosed_arg);
  T_BAD(bad_call_unclosed_comma);
  T_BAD(bad_call_unclosed_eof);
  T_BAD(bad_call_leading_comma);
  T_BAD(bad_call_only_comma);
  T_BAD(bad_call_double_comma);
  T_BAD(bad_call_missing_comma);
  T_BAD(bad_call_missing_comma_literals);
  T_BAD(bad_call_arg_trailing_op);
  T_BAD(bad_call_arg_leading_op);

  tc = new_tcase(s, "base_regression", "base");
  T(deep_parens_300);
  T(deep_parens_arith_200);
  T(deep_right_nested_200);
  T(long_operator_chain_500);
  T(long_unary_minus_chain_200);
  T(call_many_args_200);
  T_BAD(deep_unclosed_paren_is_error);
  T(two_expressions_in_a_row);
  T(many_expressions_in_a_row);
  T_BAD(error_after_successful_parse);
  T(token_count_is_exact);

  tc = new_tcase(s, "base_scanner_error", "base");
  T_EXIT(lex_error_after_identifier, SCANNER_ERR);
  T_EXIT(lex_error_after_literal, SCANNER_ERR);
  T_EXIT(lex_error_after_operator, SCANNER_ERR);
  T_EXIT(lex_error_on_follow_token, SCANNER_ERR);
  T_EXIT(lex_error_inside_parens, SCANNER_ERR);
  T_EXIT(lex_error_inside_call, SCANNER_ERR);
  T_EXIT(intern_error_is_passed_on, INTERN_ERR);
  T_EXIT(intern_error_on_follow_token, INTERN_ERR);

  tc = new_tcase(s, "base_lookahead", "base");
  T(la_add);
  T(la_sub_is_binary);
  T(la_sub_then_unary_minus);
  T(la_mul);
  T(la_div);
  T(la_mul_before_add);
  T(la_add_before_mul);
  T(la_add_parens);
  T(la_relational);
  T(la_equality);
  T(la_relational_of_sums);
  T(la_long_chain);
  T(la_call_no_args);
  T(la_call_one_arg);
  T(la_call_literal_arg);
  T(la_call_two_args);
  T(la_call_unit_arg);
  T(la_literal_first);
  T(la_paren_first);
  T(la_paren_sum_first);
  T(la_unary_minus_first);
  T(la_unary_minus_twice);
  T(la_bare_id_before_lf);
  T(la_bare_id_before_semicolon);
  T(la_bare_id_before_dedent);
  T(la_bare_id_before_eof);
  T(la_bare_literal_before_lf);
  T(la_bare_id_before_then);
  T(la_bare_id_before_identifier);
  T(la_token_count_is_exact);
  T(la_then_plain_expression);
  T(la_twice_in_a_row);
  T_BAD(la_bad_trailing_op);
  T_BAD(la_bad_trailing_op_eof);
  T_BAD(la_bad_double_op);
  T_BAD(la_bad_unclosed_call);
  T_BAD(la_bad_call_missing_comma);
  T_BAD(la_bad_call_trailing_op_arg);
  T_BAD(la_bad_unclosed_paren_first);
  T_BAD(la_bad_chained_relational);
  T_EXIT(la_lex_error_on_first_read, SCANNER_ERR);
  T_EXIT(la_lex_error_on_follow_token, SCANNER_ERR);
  T_EXIT(la_lex_error_inside_call, SCANNER_ERR);
  T_EXIT(la_intern_error_is_passed_on, INTERN_ERR);

  tc = new_tcase(s, "funexp_lookahead", "FUNEXP");
  T(la_fx_call_plus_literal);
  T(la_fx_call_expr_arg);
  T(la_fx_nested_call);
  T(la_fx_nested_call_args);
  T(la_fx_id_plus_call);

  tc = new_tcase(s, "valmem_lookahead", "VALMEM");
  T(la_vm_member);
  T(la_vm_member_chain);
  T_BAD(la_bad_member_missing_name);

  tc = new_tcase(s, "extkw_lookahead", "EXTKW");
  T(la_ext_method_call);
  T(la_ext_method_no_args);

  tc = new_tcase(s, "funexp", "FUNEXP");
  T(fx_call_plus_literal);
  T(fx_literal_plus_call);
  T(fx_call_times_call);
  T(fx_no_arg_call_in_expr);
  T(fx_arg_expression);
  T(fx_arg_parens);
  T(fx_arg_negative);
  T(fx_arg_parenthesized_id);
  T(fx_args_mixed);
  T(fx_arg_relational);
  T(fx_nested_calls);
  T(fx_call_in_parens);
  T(fx_negated_call);
  T(fx_call_relational);
  T(fx_call_eq_zero);
  T(fx_complex_args);
  T(fx_spec_example_1);
  T(fx_spec_example_2);
  T(fx_follow_then);
  T(fx_follow_do);
  T(fx_follow_semicolon);
  T(fx_deep_nested_calls_150);
  T_BAD(fx_bad_arg_trailing_op);
  T_BAD(fx_bad_inner_unclosed);
  T_BAD(fx_bad_call_after_op_unclosed);
  T_BAD(fx_bad_arg_unclosed_paren);
  T_BAD(fx_bad_arg_relational_chain);

  tc = new_tcase(s, "boolthen", "BOOLTHEN");
  T(bool_true);
  T(bool_false);
  T(bool_not_id);
  T(bool_not_true);
  T(bool_not_not);
  T(bool_not_parens);
  T(bool_and);
  T(bool_or);
  T(bool_and_chain);
  T(bool_or_chain);
  T(bool_and_then_or);
  T(bool_or_then_and);
  T(bool_rel_and_rel);
  T(bool_eq_or_ne);
  T(bool_not_and_not);
  T(bool_not_group_or);
  T(bool_group_and);
  T(bool_literals_eq);
  T(bool_ne_literal);
  T(bool_not_eq);
  T(bool_compare_comparisons);
  T(bool_arith_rel_logic);
  T(bool_parens_true);
  T(bool_follow_then);
  T(bool_follow_do);
  T(bool_true_follow_do);
  T_BAD(bool_bad_lone_not);
  T_BAD(bool_bad_not_before_then);
  T_BAD(bool_bad_trailing_and);
  T_BAD(bool_bad_trailing_or);
  T_BAD(bool_bad_trailing_or_then);
  T_BAD(bool_bad_leading_and);
  T_BAD(bool_bad_leading_or);
  T_BAD(bool_bad_and_or);
  T_BAD(bool_bad_or_and);
  T_BAD(bool_bad_not_and);
  T_BAD(bool_bad_paren_not);
  T_BAD(bool_bad_eq_chain);

  tc = new_tcase(s, "control", "CONTROL");
  T(ctl_range_from_to);
  T(ctl_range_from_until);
  T(ctl_range_from_id_to);
  T(ctl_range_from_expr_to);
  T(ctl_range_from_neg_to);
  T(ctl_range_from_parens_until);
  T(ctl_range_to_by);
  T(ctl_range_to_do);
  T(ctl_range_until_id_do);
  T(ctl_range_by_do);
  T(ctl_range_by_neg_do);
  T(ctl_guard_ne);
  T(ctl_if_expr_then_branch);
  T(ctl_if_expr_then_id);
  T(ctl_if_expr_then_parens);
  T(ctl_if_expr_then_literal);
  T(ctl_if_expr_then_unit);
  T_BAD(ctl_bad_trailing_op_before_else);

  tc = new_tcase(s, "control_funexp", "CONTROL FUNEXP");
  T(ctlfx_range_call_until);
  T(ctlfx_range_to_call);
  T(ctlfx_range_call_do);

  tc = new_tcase(s, "valmem", "VALMEM");
  T(vm_id_to_string);
  T(vm_string_length);
  T(vm_int_to_string);
  T(vm_double_to_int);
  T(vm_unit_to_string);
  T(vm_chain_floor_to_int);
  T(vm_chain_three);
  T(vm_parens_receiver);
  T(vm_parens_expr_receiver);
  T(vm_in_arith_left);
  T(vm_in_arith_right);
  T(vm_both_operands);
  T(vm_negated);
  T(vm_in_relational);
  T(vm_concat);
  T(vm_in_parens);
  T(vm_follow_then);
  T_BAD(vm_bad_dot_then_lf);
  T_BAD(vm_bad_double_dot);
  T_BAD(vm_bad_dot_int);
  T_BAD(vm_bad_dot_string);
  T_BAD(vm_bad_dot_operator);
  T_BAD(vm_bad_dot_lparen);
  T_BAD(vm_bad_chain_trailing_dot);
  T_BAD(vm_bad_op_then_dot);

  tc = new_tcase(s, "valmem_funexp", "VALMEM FUNEXP");
  T(vmfx_call_receiver);
  T(vmfx_member_as_arg);
  T(vmfx_member_chain_arg);

  tc = new_tcase(s, "extkw", "EXTKW");
  T(ext_no_params);
  T(ext_empty_params);
  T(ext_one_arg);
  T(ext_id_arg);
  T(ext_two_args);
  T(ext_literal_receiver);
  T(ext_string_receiver);
  T(ext_parens_receiver);
  T(ext_chain);
  T(ext_chain_mixed);
  T(ext_in_arith);
  T(ext_call_in_arith_right);
  T(ext_negated);
  T(ext_negative_arg);
  T(ext_member_arg);
  T(ext_follow_then);
  T_BAD(ext_bad_unclosed);
  T_BAD(ext_bad_unclosed_arg);
  T_BAD(ext_bad_unclosed_comma);
  T_BAD(ext_bad_only_comma);
  T_BAD(ext_bad_missing_comma);
  T_BAD(ext_bad_dot_args);

  tc = new_tcase(s, "extkw_funexp", "EXTKW FUNEXP");
  T(extfx_expr_arg);
  T(extfx_call_arg);
  T(extfx_call_receiver);

  tc = new_tcase(s, "paramlists", "PARAMLISTS");
  T(pl_three_lists);
  T(pl_empty_then_arg);
  T(pl_two_empty);
  T(pl_arg_then_empty);
  T(pl_empty_then_two);
  T(pl_many_lists);
  T(pl_parameterless_in_expr);
  T(pl_parameterless_as_arg);
  T(pl_follow_semicolon);
  T_BAD(pl_bad_second_unclosed);
  T_BAD(pl_bad_second_unclosed_arg);
  T_BAD(pl_bad_second_only_comma);
  T_BAD(pl_bad_second_missing_comma);

  tc = new_tcase(s, "paramlists_funexp", "PARAMLISTS FUNEXP");
  T(plfx_in_arith);
  T(plfx_expr_args);

  tc = new_tcase(s, "paramlists_extkw", "PARAMLISTS EXTKW");
  T(plext_method_lists);

  tc = new_tcase(s, "interpolateds", "INTERPOLATEDS");
  T(interp_simple);
  T(interp_empty);
  T(interp_spec_example);
  T(interp_concat_right);
  T(interp_concat_left);
  T(interp_concat_id);
  T(interp_parenthesized);
  T(interp_as_call_arg);
  T(interp_compare);
  T(interp_follow_dedent);
  T_BAD(interp_bad_trailing_op);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(expression_suite());
  /* error tests rely on exit(), which only works in fork mode */
  srunner_set_fork_status(sr, CK_FORK);
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

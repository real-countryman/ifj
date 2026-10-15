/**
 * @file tests/parser/test_parser.c
 * @brief Black-box tests of the public parser entry point `parse()`.
 *
 * Only behaviour documented in the IFJ26 specification is tested. The parser
 * reports errors through exit(), so every test runs in a forked child (Check's
 * default CK_FORK mode) and error cases use tcase_add_exit_test().
 *
 *   exit code 1 (SCANNER_ERR)  - lexical error reported by the scanner
 *   exit code 2 (SYNTAX_ERR)   - syntax error
 *   normal return              - input accepted
 *
 * Suites:
 *   parser_core    - prolog, @main, function headers, parameters, types,
 *                    expressions, scanner-error propagation, regressions
 *   parser_pending - documented statements/blocks (val/var, while, if, return,
 *                    calls...). The parser does not implement these yet, so
 *                    expect failures there until it does.
 *
 * Token layout assumptions (taken from scanner.h comments):
 *   - a logical line ends with TYPE_LF
 *   - a block is "header TYPE_LF TYPE_INDENT stmts... TYPE_DEDENT"
 *   - '()' in the source is TYPE_LPAREN TYPE_RPAREN (TYPE_UNIT is unused)
 *   - the module name in `import ifj26.*` is an ordinary identifier
 *     (override with -DMODULE_TOKEN='STR("ifj26")' if your parser expects
 *     a string token there)
 */

#include "../../src/error.h"
#include "mock_scanner.h"
#include "scanner.h"
#include <check.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int parse(void);

/* ------------------------------------------------------------------ */
/* Token construction helpers                                          */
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
#define LIT_INT(v) mk_int(v)
#define LIT_DBL(v) mk_dbl(v)
#define LIT_STR(s) mk_str(TYPE_STRING, (s))

#ifndef MODULE_TOKEN
#define MODULE_TOKEN ID("ifj26")
#endif

/* import ifj26.*<LF> */
#define PROLOG KW(IMPORT), MODULE_TOKEN, TY(DOT), TY(MUL), TY(LF)
/* def name(): ret = */
#define HDR(name, ret)                                                         \
  KW(DEF), ID(name), TY(LPAREN), TY(RPAREN), TY(COLON), KW(ret), TY(ASSIGN)
/* def name(params): ret = */
#define HDR_P(name, ret, ...)                                                  \
  KW(DEF), ID(name), TY(LPAREN), __VA_ARGS__, TY(RPAREN), TY(COLON), KW(ret),  \
      TY(ASSIGN)
#define PARAM(name, ty) ID(name), TY(COLON), KW(ty)
/* @main def name(): Unit = */
#define MAIN_HDR(name)                                                         \
  TY(AT), ID("main"), KW(DEF), ID(name), TY(LPAREN), TY(RPAREN), TY(COLON),    \
      KW(UNIT), TY(ASSIGN)

#define BLOCK_OPEN TY(LF), TY(INDENT)
#define BLOCK_CLOSE TY(DEDENT)

/* Append tokens to the mock script. */
#define PUSH(...)                                                              \
  do {                                                                         \
    token_t seq_[] = {__VA_ARGS__};                                            \
    for (size_t i_ = 0; i_ < sizeof seq_ / sizeof seq_[0]; i_++)               \
      mock_push(seq_[i_]);                                                     \
  } while (0)

#define RUN(...)                                                               \
  do {                                                                         \
    PUSH(__VA_ARGS__);                                                         \
    parse();                                                                   \
  } while (0)

/* A valid program must make the parser read the whole token stream. */
#define ASSERT_ALL_READ()                                                      \
  ck_assert_msg(mock_unread() == 0, "parser stopped with %zu unread tokens",   \
                mock_unread())

/* Test generators: OK_TEST expects acceptance, BAD_TEST a syntax error. */
#define OK_TEST(name, ...)                                                     \
  START_TEST(name) {                                                           \
    RUN(__VA_ARGS__);                                                          \
    ASSERT_ALL_READ();                                                         \
  }                                                                            \
  END_TEST
#define BAD_TEST(name, ...)                                                    \
  START_TEST(name) { RUN(__VA_ARGS__); }                                       \
  END_TEST

/* Expression tests: program with a one-line function whose body is <...> */
#define EXPR_OK(name, ret, ...)                                                \
  OK_TEST(name, PROLOG, HDR("f", ret), __VA_ARGS__, TY(LF))
#define EXPR_BAD(name, ...)                                                    \
  BAD_TEST(name, PROLOG, HDR("f", INT), __VA_ARGS__, TY(LF))

#define ADD_OK(tc, fn) tcase_add_test((tc), fn)
#define ADD_BAD(tc, fn) tcase_add_exit_test((tc), fn, SYNTAX_ERR)

/* ================================================================== */
/* Error-code contract                                                 */
/* ================================================================== */

START_TEST(error_codes_match_specification) {
  ck_assert_int_eq(SCANNER_ERR, 1); /* lexical error */
  ck_assert_int_eq(SYNTAX_ERR, 2);  /* syntax error  */
}
END_TEST

/* ================================================================== */
/* Prolog                                                              */
/* ================================================================== */

OK_TEST(prolog_followed_by_function, PROLOG, HDR("f", INT), LIT_INT(1),
        TY(LF))

START_TEST(empty_input_is_syntax_error) { parse(); }
END_TEST
BAD_TEST(missing_prolog, HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_missing_dot, KW(IMPORT), MODULE_TOKEN, TY(MUL), TY(LF),
         HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_missing_star, KW(IMPORT), MODULE_TOKEN, TY(DOT), TY(LF),
         HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_wrong_wildcard_token, KW(IMPORT), MODULE_TOKEN, TY(DOT),
         TY(PLUS), TY(LF), HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_missing_module_name, KW(IMPORT), TY(DOT), TY(MUL), TY(LF),
         HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_missing_line_end, KW(IMPORT), MODULE_TOKEN, TY(DOT), TY(MUL),
         HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_wrong_module_name, KW(IMPORT), ID("foo"), TY(DOT), TY(MUL),
         TY(LF), HDR("f", INT), LIT_INT(1), TY(LF))
BAD_TEST(prolog_given_twice, PROLOG, PROLOG, HDR("f", INT), LIT_INT(1),
         TY(LF))
BAD_TEST(import_written_as_identifier, ID("import"), MODULE_TOKEN, TY(DOT),
         TY(MUL), TY(LF), HDR("f", INT), LIT_INT(1), TY(LF))

/* ================================================================== */
/* Function definitions: @main, parameters, return types               */
/* ================================================================== */

OK_TEST(fn_no_params_returns_int, PROLOG, HDR("f", INT), LIT_INT(1), TY(LF))
OK_TEST(fn_no_params_returns_double, PROLOG, HDR("f", DOUBLE), LIT_DBL(1.5),
        TY(LF))
OK_TEST(fn_no_params_returns_string, PROLOG, HDR("f", STRING), LIT_STR("x"),
        TY(LF))
OK_TEST(fn_no_params_returns_unit, PROLOG, HDR("f", UNIT), TY(LPAREN),
        TY(RPAREN), TY(LF))

OK_TEST(fn_two_params, PROLOG,
        HDR_P("f", INT, PARAM("a", INT), TY(SEPERATOR), PARAM("b", DOUBLE)),
        ID("a"), TY(LF))
OK_TEST(fn_three_params_all_types, PROLOG,
        HDR_P("f", INT, PARAM("a", INT), TY(SEPERATOR), PARAM("b", DOUBLE),
              TY(SEPERATOR), PARAM("c", STRING)),
        ID("a"), TY(LF))
/* spec 1.2: trailing comma allowed (newline before ')' is whitespace to the
 * parser because the scanner swallows it inside parentheses) */
OK_TEST(fn_trailing_comma_in_params, PROLOG,
        HDR_P("f", INT, PARAM("a", INT), TY(SEPERATOR)), ID("a"), TY(LF))
OK_TEST(fn_underscore_identifiers, PROLOG,
        HDR_P("_f", INT, PARAM("_a", INT)), ID("_a"), TY(LF))

/* spec 2.3: `def id(params) [: type] = ...` - return type is optional */
OK_TEST(fn_return_type_omitted, PROLOG, KW(DEF), ID("f"), TY(LPAREN),
        TY(RPAREN), TY(ASSIGN), LIT_INT(1), TY(LF))

/* spec 2: @main annotation; `main` is an identifier, not a keyword */
OK_TEST(main_annotation_same_line, PROLOG, MAIN_HDR("run"), LIT_INT(0), TY(LF))
OK_TEST(main_annotation_own_line, PROLOG, TY(AT), ID("main"), TY(LF), KW(DEF),
        ID("run"), TY(LPAREN), TY(RPAREN), TY(COLON), KW(UNIT), TY(ASSIGN),
        LIT_INT(0), TY(LF))
OK_TEST(main_function_with_any_name, PROLOG, MAIN_HDR("main"), LIT_INT(0),
        TY(LF))

/* spec 2: program is a sequence of top-level function definitions */
OK_TEST(two_functions, PROLOG, HDR("a", INT), LIT_INT(1), TY(LF), HDR("b", INT),
        LIT_INT(2), TY(LF))
OK_TEST(helper_function_then_main, PROLOG, HDR("helper", INT), LIT_INT(1),
        TY(LF), MAIN_HDR("run"), LIT_INT(0), TY(LF))
OK_TEST(main_then_helper_function, PROLOG, MAIN_HDR("run"), LIT_INT(0), TY(LF),
        HDR("helper", INT), LIT_INT(1), TY(LF))

BAD_TEST(annotation_not_main, PROLOG, TY(AT), ID("foo"), KW(DEF), ID("f"),
         TY(LPAREN), TY(RPAREN), TY(COLON), KW(UNIT), TY(ASSIGN), LIT_INT(0),
         TY(LF))
BAD_TEST(annotation_without_function, PROLOG, TY(AT), ID("main"), TY(LF))
BAD_TEST(annotation_without_name, PROLOG, TY(AT), KW(DEF), ID("f"), TY(LPAREN),
         TY(RPAREN), TY(COLON), KW(UNIT), TY(ASSIGN), LIT_INT(0), TY(LF))
BAD_TEST(def_without_name, PROLOG, KW(DEF), TY(LPAREN), TY(RPAREN), TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(def_name_is_keyword, PROLOG, KW(DEF), KW(WHILE), TY(LPAREN),
         TY(RPAREN), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(def_name_is_literal, PROLOG, KW(DEF), LIT_INT(1), TY(LPAREN),
         TY(RPAREN), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(missing_open_paren_of_params, PROLOG, KW(DEF), ID("f"), TY(RPAREN),
         TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(missing_close_paren_of_params, PROLOG, KW(DEF), ID("f"), TY(LPAREN),
         PARAM("a", INT), TY(COLON), KW(INT), TY(ASSIGN), ID("a"), TY(LF))
BAD_TEST(missing_return_type_after_colon, PROLOG, KW(DEF), ID("f"),
         TY(LPAREN), TY(RPAREN), TY(COLON), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(return_type_is_not_a_type_keyword, PROLOG, KW(DEF), ID("f"),
         TY(LPAREN), TY(RPAREN), TY(COLON), KW(WHILE), TY(ASSIGN), LIT_INT(1),
         TY(LF))
BAD_TEST(return_type_is_literal, PROLOG, KW(DEF), ID("f"), TY(LPAREN),
         TY(RPAREN), TY(COLON), LIT_INT(1), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(missing_assign_before_body, PROLOG, KW(DEF), ID("f"), TY(LPAREN),
         TY(RPAREN), TY(COLON), KW(INT), LIT_INT(1), TY(LF))
BAD_TEST(equality_instead_of_assign, PROLOG, KW(DEF), ID("f"), TY(LPAREN),
         TY(RPAREN), TY(COLON), KW(INT), TY(EQ), LIT_INT(1), TY(LF))
BAD_TEST(missing_body, PROLOG, HDR("f", INT), TY(LF))
BAD_TEST(missing_body_at_eof, PROLOG, HDR("f", INT))
BAD_TEST(param_without_type, PROLOG, KW(DEF), ID("f"), TY(LPAREN), ID("a"),
         TY(RPAREN), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), TY(LF))
BAD_TEST(param_colon_without_type, PROLOG, KW(DEF), ID("f"), TY(LPAREN),
         ID("a"), TY(COLON), TY(RPAREN), TY(COLON), KW(INT), TY(ASSIGN),
         LIT_INT(1), TY(LF))
BAD_TEST(param_without_colon, PROLOG, KW(DEF), ID("f"), TY(LPAREN), ID("a"),
         KW(INT), TY(RPAREN), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1),
         TY(LF))
BAD_TEST(param_without_name, PROLOG, HDR_P("f", INT, TY(COLON), KW(INT)),
         LIT_INT(1), TY(LF))
BAD_TEST(param_name_is_keyword, PROLOG,
         HDR_P("f", INT, KW(DEF), TY(COLON), KW(INT)), LIT_INT(1), TY(LF))
BAD_TEST(param_type_is_not_a_type, PROLOG,
         HDR_P("f", INT, ID("a"), TY(COLON), KW(WHILE)), LIT_INT(1), TY(LF))
BAD_TEST(params_double_comma, PROLOG,
         HDR_P("f", INT, PARAM("a", INT), TY(SEPERATOR), TY(SEPERATOR),
               PARAM("b", INT)),
         LIT_INT(1), TY(LF))
BAD_TEST(params_leading_comma, PROLOG,
         HDR_P("f", INT, TY(SEPERATOR), PARAM("a", INT)), LIT_INT(1), TY(LF))
BAD_TEST(params_missing_comma, PROLOG,
         HDR_P("f", INT, PARAM("a", INT), PARAM("b", INT)), LIT_INT(1),
         TY(LF))
BAD_TEST(lone_comma_in_params, PROLOG, HDR_P("f", INT, TY(SEPERATOR)),
         LIT_INT(1), TY(LF))

/* spec 2: only function definitions are allowed at top level */
BAD_TEST(top_level_val_after_prolog, PROLOG, KW(VAL), ID("x"), TY(ASSIGN),
         LIT_INT(1), TY(LF))
BAD_TEST(top_level_var_after_prolog, PROLOG, KW(VAR), ID("x"), TY(ASSIGN),
         LIT_INT(1), TY(LF))
BAD_TEST(top_level_expression_after_prolog, PROLOG, LIT_INT(1), TY(LF))

/* ================================================================== */
/* Expressions (spec section 3)                                        */
/* ================================================================== */

EXPR_OK(expr_int_literal, INT, LIT_INT(42))
EXPR_OK(expr_double_literal, DOUBLE, LIT_DBL(3.14))
EXPR_OK(expr_string_literal, STRING, LIT_STR("abc"))
EXPR_OK(expr_identifier, INT, ID("a"))
EXPR_OK(expr_unit_literal, UNIT, TY(LPAREN), TY(RPAREN))

EXPR_OK(expr_add, INT, LIT_INT(1), TY(PLUS), LIT_INT(2))
EXPR_OK(expr_sub, INT, LIT_INT(1), TY(MINUS), LIT_INT(2))
EXPR_OK(expr_mul, INT, LIT_INT(1), TY(MUL), LIT_INT(2))
EXPR_OK(expr_div, INT, LIT_INT(1), TY(DIV), LIT_INT(2))
EXPR_OK(expr_int_plus_double, DOUBLE, LIT_INT(1), TY(PLUS), LIT_DBL(2.5))
EXPR_OK(expr_identifiers_mixed, INT, ID("a"), TY(PLUS), ID("b"), TY(MUL),
        ID("c"))
EXPR_OK(expr_long_chain, INT, LIT_INT(1), TY(PLUS), LIT_INT(2), TY(PLUS),
        LIT_INT(3), TY(MINUS), LIT_INT(4), TY(MUL), LIT_INT(5), TY(DIV),
        LIT_INT(6))

EXPR_OK(expr_parenthesized, INT, TY(LPAREN), LIT_INT(1), TY(PLUS), LIT_INT(2),
        TY(RPAREN))
EXPR_OK(expr_parenthesized_identifier, INT, TY(LPAREN), ID("a"), TY(RPAREN))
EXPR_OK(expr_parens_then_operator, INT, TY(LPAREN), LIT_INT(1), TY(PLUS),
        LIT_INT(2), TY(RPAREN), TY(MUL), LIT_INT(3))
EXPR_OK(expr_operator_then_parens, INT, LIT_INT(1), TY(MUL), TY(LPAREN),
        LIT_INT(2), TY(PLUS), LIT_INT(3), TY(RPAREN))
EXPR_OK(expr_double_parens, INT, TY(LPAREN), TY(LPAREN), LIT_INT(1), TY(RPAREN),
        TY(RPAREN))
EXPR_OK(expr_nested_parens_mixed, INT, LIT_INT(1), TY(PLUS), TY(LPAREN),
        LIT_INT(2), TY(MUL), TY(LPAREN), LIT_INT(3), TY(MINUS), LIT_INT(4),
        TY(RPAREN), TY(RPAREN))

/* relational operators */
EXPR_OK(expr_rel_lt, INT, LIT_INT(1), TY(LT), LIT_INT(2))
EXPR_OK(expr_rel_leq, INT, LIT_INT(1), TY(LEQ), LIT_INT(2))
EXPR_OK(expr_rel_gt, INT, LIT_INT(1), TY(GT), LIT_INT(2))
EXPR_OK(expr_rel_geq, INT, LIT_INT(1), TY(GEQ), LIT_INT(2))
EXPR_OK(expr_rel_eq, INT, LIT_INT(1), TY(EQ), LIT_INT(2))
EXPR_OK(expr_rel_neq, INT, LIT_INT(1), TY(NEQ), LIT_INT(2))
EXPR_OK(expr_rel_on_arithmetic, INT, ID("a"), TY(PLUS), LIT_INT(1), TY(LT),
        ID("b"), TY(MUL), LIT_INT(2))

/* strings: concatenation and comparison */
EXPR_OK(expr_string_concat, STRING, LIT_STR("a"), TY(PLUS), LIT_STR("b"))
EXPR_OK(expr_string_concat_chain, STRING, LIT_STR("a"), TY(PLUS), ID("s"),
        TY(PLUS), LIT_STR("c"))
EXPR_OK(expr_string_lt, INT, LIT_STR("a"), TY(LT), LIT_STR("b"))
EXPR_OK(expr_string_eq, INT, LIT_STR("a"), TY(EQ), LIT_STR("b"))
EXPR_OK(expr_string_neq, INT, LIT_STR("a"), TY(NEQ), LIT_STR("b"))

/* unary minus (spec 1.1 and 3) */
EXPR_OK(expr_unary_minus_literal, INT, TY(MINUS), LIT_INT(5))
EXPR_OK(expr_unary_minus_identifier, INT, TY(MINUS), ID("a"))
EXPR_OK(expr_unary_minus_parenthesized, INT, TY(MINUS), TY(LPAREN),
        LIT_INT(1), TY(PLUS), LIT_INT(2), TY(RPAREN))
EXPR_OK(expr_binary_then_unary_minus, INT, LIT_INT(1), TY(MINUS), TY(MINUS),
        LIT_INT(2))
EXPR_OK(expr_mul_by_negative, INT, LIT_INT(2), TY(MUL), TY(MINUS), LIT_INT(3))

EXPR_BAD(expr_starts_with_mul, TY(MUL), LIT_INT(1))
EXPR_BAD(expr_starts_with_div, TY(DIV), LIT_INT(1))
EXPR_BAD(expr_starts_with_relational, TY(LT), LIT_INT(1))
EXPR_BAD(expr_double_binary_operator, LIT_INT(1), TY(PLUS), TY(MUL), LIT_INT(2))
EXPR_BAD(expr_trailing_operator, LIT_INT(1), TY(PLUS))
EXPR_BAD(expr_trailing_relational, LIT_INT(1), TY(LT))
EXPR_BAD(expr_adjacent_literals, LIT_INT(1), LIT_INT(2))
EXPR_BAD(expr_adjacent_identifiers, ID("a"), ID("b"))
EXPR_BAD(expr_unclosed_paren, TY(LPAREN), LIT_INT(1), TY(PLUS), LIT_INT(2))
EXPR_BAD(expr_extra_closing_paren, LIT_INT(1), TY(PLUS), LIT_INT(2), TY(RPAREN))
EXPR_BAD(expr_operator_before_close_paren, TY(LPAREN), LIT_INT(1), TY(PLUS),
         TY(RPAREN))
EXPR_BAD(expr_keyword_as_operand, KW(WHILE))
EXPR_BAD(expr_def_keyword_as_operand, LIT_INT(1), TY(PLUS), KW(DEF))
EXPR_BAD(expr_assignment_inside_expression, LIT_INT(1), TY(ASSIGN), LIT_INT(2))
EXPR_BAD(expr_stray_comma, LIT_INT(1), TY(SEPERATOR), LIT_INT(2))
EXPR_BAD(expr_stray_colon, LIT_INT(1), TY(COLON))

/* ================================================================== */
/* Lexical errors reported by the scanner                              */
/* ================================================================== */

START_TEST(scanner_error_on_first_token) {
  mock_fail_at(0);
  RUN(PROLOG, HDR("f", INT), LIT_INT(1), TY(LF));
}
END_TEST

START_TEST(scanner_error_inside_expression) {
  /* PROLOG(5) + HDR(7) = 12 tokens, so call #14 is inside the expression */
  mock_fail_at(14);
  RUN(PROLOG, HDR("f", INT), LIT_INT(1), TY(PLUS), LIT_INT(2), TY(LF));
}
END_TEST

START_TEST(scanner_error_on_empty_input) {
  mock_fail_at(0);
  parse();
}
END_TEST

/* A scanner failure at ANY point must surface as SCANNER_ERR. The valid
 * program has 14 tokens; the parser fetches the one after each match. */
START_TEST(scanner_error_at_any_position) {
  mock_fail_at(_i);
  RUN(PROLOG, HDR("f", INT), LIT_INT(42), TY(LF));
}
END_TEST

/* ================================================================== */
/* Regression tests for obvious failure modes                          */
/* ================================================================== */

/* Common bug: closing ')' of a non-empty parameter list consumed twice. */
OK_TEST(regress_single_param_closes_paren_once, PROLOG,
        HDR_P("f", INT, PARAM("a", INT)), ID("a"), TY(LF))

/* Spec 1.2: no terminator is needed before end of file. */
OK_TEST(regress_eof_directly_after_expression, PROLOG, HDR("f", INT),
        LIT_INT(1))
OK_TEST(regress_eof_after_expression_with_operator, PROLOG, HDR("f", INT),
        LIT_INT(1), TY(PLUS), LIT_INT(2))
OK_TEST(regress_eof_after_parenthesized_expression, PROLOG, HDR("f", INT),
        TY(LPAREN), LIT_INT(1), TY(RPAREN))

/* Garbage after a complete function must not be silently accepted. */
BAD_TEST(regress_trailing_garbage_after_function, PROLOG, HDR("f", INT),
         LIT_INT(1), TY(LF), TY(RPAREN))
BAD_TEST(regress_trailing_literal_after_function, PROLOG, HDR("f", INT),
         LIT_INT(1), TY(LF), LIT_INT(2), TY(LF))
BAD_TEST(regress_second_function_is_validated, PROLOG, HDR("f", INT),
         LIT_INT(1), TY(LF), KW(DEF), ID("g"), TY(LPAREN), TY(RPAREN),
         TY(COLON), TY(ASSIGN), LIT_INT(1), TY(LF))

START_TEST(regress_deeply_nested_parentheses) {
  PUSH(PROLOG, HDR("f", INT));
  for (int i = 0; i < 300; i++)
    PUSH(TY(LPAREN));
  PUSH(LIT_INT(1));
  for (int i = 0; i < 300; i++)
    PUSH(TY(RPAREN));
  PUSH(TY(LF));
  parse();
  ASSERT_ALL_READ();
}
END_TEST

START_TEST(regress_long_expression_chain) {
  PUSH(PROLOG, HDR("f", INT), LIT_INT(1));
  for (int i = 0; i < 800; i++)
    PUSH(TY(PLUS), LIT_INT(1));
  PUSH(TY(LF));
  parse();
  ASSERT_ALL_READ();
}
END_TEST

START_TEST(regress_many_functions) {
  static char names[50][8];
  PUSH(PROLOG);
  for (int i = 0; i < 50; i++) {
    snprintf(names[i], sizeof names[i], "f%d", i);
    PUSH(HDR(names[i], INT), LIT_INT(i), TY(LF));
  }
  parse();
  ASSERT_ALL_READ();
}
END_TEST

START_TEST(regress_long_parameter_list) {
  static char names[50][8];
  PUSH(PROLOG, KW(DEF), ID("f"), TY(LPAREN));
  for (int i = 0; i < 50; i++) {
    snprintf(names[i], sizeof names[i], "p%d", i);
    if (i > 0)
      PUSH(TY(SEPERATOR));
    PUSH(PARAM(names[i], INT));
  }
  PUSH(TY(RPAREN), TY(COLON), KW(INT), TY(ASSIGN), ID("p0"), TY(LF));
  parse();
  ASSERT_ALL_READ();
}
END_TEST

/* ================================================================== */
/* Documented constructs the parser does not implement yet             */
/* (statements and blocks, spec sections 2.1 - 2.5)                    */
/* ================================================================== */

/* body is a block: var r = 1 / r */
OK_TEST(block_var_then_result, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(VAR),
        ID("r"), TY(ASSIGN), LIT_INT(1), TY(LF), ID("r"), TY(LF), BLOCK_CLOSE)
OK_TEST(block_val_with_explicit_type, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(VAL),
        ID("x"), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), TY(LF), ID("x"),
        TY(LF), BLOCK_CLOSE)
OK_TEST(block_assignment, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(VAR), ID("r"),
        TY(ASSIGN), LIT_INT(1), TY(LF), ID("r"), TY(ASSIGN), ID("r"), TY(PLUS),
        LIT_INT(1), TY(LF), ID("r"), TY(LF), BLOCK_CLOSE)
OK_TEST(block_while_loop, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(VAR), ID("i"),
        TY(ASSIGN), LIT_INT(5), TY(LF), KW(WHILE), ID("i"), TY(GT), LIT_INT(1),
        KW(DO), BLOCK_OPEN, ID("i"), TY(ASSIGN), ID("i"), TY(MINUS), LIT_INT(1),
        TY(LF), BLOCK_CLOSE, ID("i"), TY(LF), BLOCK_CLOSE)
OK_TEST(block_if_else, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(IF), ID("x"),
        TY(LT), LIT_INT(5), KW(THEN), BLOCK_OPEN, LIT_INT(1), TY(LF),
        BLOCK_CLOSE, KW(ELSE), BLOCK_OPEN, LIT_INT(2), TY(LF), BLOCK_CLOSE,
        BLOCK_CLOSE)
OK_TEST(block_return_statement, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(RETURN),
        LIT_INT(1), TY(LF), BLOCK_CLOSE)
OK_TEST(block_bare_return_in_unit_function, PROLOG, HDR("f", UNIT), BLOCK_OPEN,
        KW(RETURN), TY(LF), BLOCK_CLOSE)
OK_TEST(block_semicolon_separated_statements, PROLOG, HDR("f", INT), BLOCK_OPEN,
        KW(VAL), ID("a"), TY(ASSIGN), LIT_INT(1), TY(SEMICOLON), KW(VAL),
        ID("b"), TY(ASSIGN), LIT_INT(2), TY(LF), ID("a"), TY(LF), BLOCK_CLOSE)

/* function calls (base assignment: arguments are terms only) */
OK_TEST(call_as_one_line_body, PROLOG, HDR("f", UNIT), ID("print"), TY(LPAREN),
        LIT_INT(1), TY(RPAREN), TY(LF))
OK_TEST(call_without_arguments, PROLOG, HDR("f", INT), ID("readInt"),
        TY(LPAREN), TY(RPAREN), TY(LF))
OK_TEST(call_with_several_arguments, PROLOG, HDR("f", INT), ID("g"),
        TY(LPAREN), LIT_INT(1), TY(SEPERATOR), ID("a"), TY(SEPERATOR),
        LIT_STR("s"), TY(RPAREN), TY(LF))
OK_TEST(call_initializes_variable, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(VAL),
        ID("n"), TY(ASSIGN), ID("readInt"), TY(LPAREN), TY(RPAREN), TY(LF),
        ID("n"), TY(LF), BLOCK_CLOSE)

BAD_TEST(block_empty, PROLOG, HDR("f", INT), BLOCK_OPEN, BLOCK_CLOSE)
BAD_TEST(block_val_without_initializer, PROLOG, HDR("f", INT), BLOCK_OPEN,
         KW(VAL), ID("x"), TY(COLON), KW(INT), TY(LF), LIT_INT(1), TY(LF),
         BLOCK_CLOSE)
BAD_TEST(block_var_without_name, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(VAR),
         TY(ASSIGN), LIT_INT(1), TY(LF), BLOCK_CLOSE)
BAD_TEST(block_else_without_if, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(ELSE),
         BLOCK_OPEN, LIT_INT(1), TY(LF), BLOCK_CLOSE, BLOCK_CLOSE)
/* base assignment: else is mandatory */
BAD_TEST(block_if_without_else, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(IF),
         ID("x"), TY(LT), LIT_INT(5), KW(THEN), BLOCK_OPEN, LIT_INT(1), TY(LF),
         BLOCK_CLOSE, LIT_INT(2), TY(LF), BLOCK_CLOSE)
BAD_TEST(block_if_without_then, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(IF),
         ID("x"), TY(LT), LIT_INT(5), BLOCK_OPEN, LIT_INT(1), TY(LF),
         BLOCK_CLOSE, KW(ELSE), BLOCK_OPEN, LIT_INT(2), TY(LF), BLOCK_CLOSE,
         BLOCK_CLOSE)
BAD_TEST(block_while_without_do, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(WHILE),
         ID("i"), TY(GT), LIT_INT(1), BLOCK_OPEN, LIT_INT(1), TY(LF),
         BLOCK_CLOSE, BLOCK_CLOSE)
BAD_TEST(block_while_without_body, PROLOG, HDR("f", INT), BLOCK_OPEN, KW(WHILE),
         ID("i"), TY(GT), LIT_INT(1), KW(DO), TY(LF), BLOCK_CLOSE)
BAD_TEST(call_missing_close_paren, PROLOG, HDR("f", INT), ID("g"), TY(LPAREN),
         LIT_INT(1), TY(LF))
BAD_TEST(call_double_comma, PROLOG, HDR("f", INT), ID("g"), TY(LPAREN),
         LIT_INT(1), TY(SEPERATOR), TY(SEPERATOR), LIT_INT(2), TY(RPAREN),
         TY(LF))

/* ================================================================== */
/* Suite assembly                                                      */
/* ================================================================== */

static TCase *make_tcase(const char *name) {
  TCase *tc = tcase_create(name);
  tcase_set_timeout(tc, 5); /* catches infinite loops on EOF / bad input */
  tcase_add_checked_fixture(tc, mock_reset, NULL);
  return tc;
}

static Suite *core_suite(void) {
  Suite *s = suite_create("parser_core");
  TCase *tc;

  tc = make_tcase("error_codes");
  tcase_add_test(tc, error_codes_match_specification);
  suite_add_tcase(s, tc);

  tc = make_tcase("prolog");
  ADD_OK(tc, prolog_followed_by_function);
  ADD_BAD(tc, empty_input_is_syntax_error);
  ADD_BAD(tc, missing_prolog);
  ADD_BAD(tc, prolog_missing_dot);
  ADD_BAD(tc, prolog_missing_star);
  ADD_BAD(tc, prolog_wrong_wildcard_token);
  ADD_BAD(tc, prolog_missing_module_name);
  ADD_BAD(tc, prolog_missing_line_end);
  ADD_BAD(tc, prolog_wrong_module_name);
  ADD_BAD(tc, prolog_given_twice);
  ADD_BAD(tc, import_written_as_identifier);
  suite_add_tcase(s, tc);

  tc = make_tcase("functions_valid");
  ADD_OK(tc, fn_no_params_returns_int);
  ADD_OK(tc, fn_no_params_returns_double);
  ADD_OK(tc, fn_no_params_returns_string);
  ADD_OK(tc, fn_no_params_returns_unit);
  ADD_OK(tc, fn_two_params);
  ADD_OK(tc, fn_three_params_all_types);
  ADD_OK(tc, fn_trailing_comma_in_params);
  ADD_OK(tc, fn_underscore_identifiers);
  ADD_OK(tc, fn_return_type_omitted);
  ADD_OK(tc, main_annotation_same_line);
  ADD_OK(tc, main_annotation_own_line);
  ADD_OK(tc, main_function_with_any_name);
  ADD_OK(tc, two_functions);
  ADD_OK(tc, helper_function_then_main);
  ADD_OK(tc, main_then_helper_function);
  suite_add_tcase(s, tc);

  tc = make_tcase("functions_invalid");
  ADD_BAD(tc, annotation_not_main);
  ADD_BAD(tc, annotation_without_function);
  ADD_BAD(tc, annotation_without_name);
  ADD_BAD(tc, def_without_name);
  ADD_BAD(tc, def_name_is_keyword);
  ADD_BAD(tc, def_name_is_literal);
  ADD_BAD(tc, missing_open_paren_of_params);
  ADD_BAD(tc, missing_close_paren_of_params);
  ADD_BAD(tc, missing_return_type_after_colon);
  ADD_BAD(tc, return_type_is_not_a_type_keyword);
  ADD_BAD(tc, return_type_is_literal);
  ADD_BAD(tc, missing_assign_before_body);
  ADD_BAD(tc, equality_instead_of_assign);
  ADD_BAD(tc, missing_body);
  ADD_BAD(tc, missing_body_at_eof);
  ADD_BAD(tc, param_without_type);
  ADD_BAD(tc, param_colon_without_type);
  ADD_BAD(tc, param_without_colon);
  ADD_BAD(tc, param_without_name);
  ADD_BAD(tc, param_name_is_keyword);
  ADD_BAD(tc, param_type_is_not_a_type);
  ADD_BAD(tc, params_double_comma);
  ADD_BAD(tc, params_leading_comma);
  ADD_BAD(tc, params_missing_comma);
  ADD_BAD(tc, lone_comma_in_params);
  ADD_BAD(tc, top_level_val_after_prolog);
  ADD_BAD(tc, top_level_var_after_prolog);
  ADD_BAD(tc, top_level_expression_after_prolog);
  suite_add_tcase(s, tc);

  tc = make_tcase("expressions_valid");
  ADD_OK(tc, expr_int_literal);
  ADD_OK(tc, expr_double_literal);
  ADD_OK(tc, expr_string_literal);
  ADD_OK(tc, expr_identifier);
  ADD_OK(tc, expr_unit_literal);
  ADD_OK(tc, expr_add);
  ADD_OK(tc, expr_sub);
  ADD_OK(tc, expr_mul);
  ADD_OK(tc, expr_div);
  ADD_OK(tc, expr_int_plus_double);
  ADD_OK(tc, expr_identifiers_mixed);
  ADD_OK(tc, expr_long_chain);
  ADD_OK(tc, expr_parenthesized);
  ADD_OK(tc, expr_parenthesized_identifier);
  ADD_OK(tc, expr_parens_then_operator);
  ADD_OK(tc, expr_operator_then_parens);
  ADD_OK(tc, expr_double_parens);
  ADD_OK(tc, expr_nested_parens_mixed);
  ADD_OK(tc, expr_rel_lt);
  ADD_OK(tc, expr_rel_leq);
  ADD_OK(tc, expr_rel_gt);
  ADD_OK(tc, expr_rel_geq);
  ADD_OK(tc, expr_rel_eq);
  ADD_OK(tc, expr_rel_neq);
  ADD_OK(tc, expr_rel_on_arithmetic);
  ADD_OK(tc, expr_string_concat);
  ADD_OK(tc, expr_string_concat_chain);
  ADD_OK(tc, expr_string_lt);
  ADD_OK(tc, expr_string_eq);
  ADD_OK(tc, expr_string_neq);
  ADD_OK(tc, expr_unary_minus_literal);
  ADD_OK(tc, expr_unary_minus_identifier);
  ADD_OK(tc, expr_unary_minus_parenthesized);
  ADD_OK(tc, expr_binary_then_unary_minus);
  ADD_OK(tc, expr_mul_by_negative);
  suite_add_tcase(s, tc);

  tc = make_tcase("expressions_invalid");
  ADD_BAD(tc, expr_starts_with_mul);
  ADD_BAD(tc, expr_starts_with_div);
  ADD_BAD(tc, expr_starts_with_relational);
  ADD_BAD(tc, expr_double_binary_operator);
  ADD_BAD(tc, expr_trailing_operator);
  ADD_BAD(tc, expr_trailing_relational);
  ADD_BAD(tc, expr_adjacent_literals);
  ADD_BAD(tc, expr_adjacent_identifiers);
  ADD_BAD(tc, expr_unclosed_paren);
  ADD_BAD(tc, expr_extra_closing_paren);
  ADD_BAD(tc, expr_operator_before_close_paren);
  ADD_BAD(tc, expr_keyword_as_operand);
  ADD_BAD(tc, expr_def_keyword_as_operand);
  ADD_BAD(tc, expr_assignment_inside_expression);
  ADD_BAD(tc, expr_stray_comma);
  ADD_BAD(tc, expr_stray_colon);
  suite_add_tcase(s, tc);

  tc = make_tcase("scanner_errors");
  tcase_add_exit_test(tc, scanner_error_on_first_token, SCANNER_ERR);
  tcase_add_exit_test(tc, scanner_error_inside_expression, SCANNER_ERR);
  tcase_add_exit_test(tc, scanner_error_on_empty_input, SCANNER_ERR);
  tcase_add_loop_exit_test(tc, scanner_error_at_any_position, SCANNER_ERR, 0,
                           13);
  suite_add_tcase(s, tc);

  tc = make_tcase("regressions");
  ADD_OK(tc, regress_single_param_closes_paren_once);
  ADD_OK(tc, regress_eof_directly_after_expression);
  ADD_OK(tc, regress_eof_after_expression_with_operator);
  ADD_OK(tc, regress_eof_after_parenthesized_expression);
  ADD_BAD(tc, regress_trailing_garbage_after_function);
  ADD_BAD(tc, regress_trailing_literal_after_function);
  ADD_BAD(tc, regress_second_function_is_validated);
  ADD_OK(tc, regress_deeply_nested_parentheses);
  ADD_OK(tc, regress_long_expression_chain);
  ADD_OK(tc, regress_many_functions);
  ADD_OK(tc, regress_long_parameter_list);
  suite_add_tcase(s, tc);

  return s;
}

static Suite *pending_suite(void) {
  Suite *s = suite_create("parser_pending");
  TCase *tc = make_tcase("statements_and_blocks");

  ADD_OK(tc, block_var_then_result);
  ADD_OK(tc, block_val_with_explicit_type);
  ADD_OK(tc, block_assignment);
  ADD_OK(tc, block_while_loop);
  ADD_OK(tc, block_if_else);
  ADD_OK(tc, block_return_statement);
  ADD_OK(tc, block_bare_return_in_unit_function);
  ADD_OK(tc, block_semicolon_separated_statements);
  ADD_OK(tc, call_as_one_line_body);
  ADD_OK(tc, call_without_arguments);
  ADD_OK(tc, call_with_several_arguments);
  ADD_OK(tc, call_initializes_variable);

  ADD_BAD(tc, block_empty);
  ADD_BAD(tc, block_val_without_initializer);
  ADD_BAD(tc, block_var_without_name);
  ADD_BAD(tc, block_else_without_if);
  ADD_BAD(tc, block_if_without_else);
  ADD_BAD(tc, block_if_without_then);
  ADD_BAD(tc, block_while_without_do);
  ADD_BAD(tc, block_while_without_body);
  ADD_BAD(tc, call_missing_close_paren);
  ADD_BAD(tc, call_double_comma);

  suite_add_tcase(s, tc);
  return s;
}

int main(void) {
  SRunner *sr = srunner_create(core_suite());
  srunner_add_suite(sr, pending_suite());
  /* exit()-based error reporting requires forking */
  srunner_set_fork_status(sr, CK_FORK);
  srunner_run_all(sr, CK_ENV); /* CK_VERBOSITY, CK_RUN_SUITE, CK_RUN_CASE */
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

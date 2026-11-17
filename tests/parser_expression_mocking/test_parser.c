/**
 * @file tests/parser_expression_mocking/test_parser.c
 * @brief Black-box tests of src/parser/parser.c through its public entry
 *        point `parse()`, with BOTH dependencies replaced:
 *          - the scanner by a scripted mock (mock_scanner.c),
 *          - the expression parser (expression.c, unfinished) by a permissive
 *            fake (fake_expression.c).
 *
 * Only behaviour documented in the IFJ26 specification is tested:
 *   - accepted program:  parse() returns EXIT_SUCCESS, every scripted token
 *                        was consumed and the parser looked at the final EOF
 *   - syntax error:      exit code 2 (SYNTAX_ERR)
 *   - lexical error:     exit code 1 (SCANNER_ERR), internal error: 99
 * Programs are written to be semantically valid where that is cheap, so
 * adding semantic checks later does not break them.
 *
 * Because the fake does not check operator precedence/associativity, tests
 * whose error lies purely inside an expression are NOT here; they live in
 * tests/parser (test_expression.c, test_parser.c).
 *
 * Assumptions about the parser.c <-> expression.c boundary:
 *   - parser.c calls parse_expression(next_token, lookahead_token) with
 *     next_token on the first token of an expression and continues with the
 *     token it leaves behind,
 *   - lookahead_token is NULL, except for a statement that starts with an
 *     identifier: parser.c reads the token after the identifier to tell
 *     `x = ...` (assignment, the expression starts after '=') from an
 *     expression statement like `print(x)` or `x + 1`, which is handed over
 *     whole as (identifier, second token),
 *   - `if` used as an expression (CONTROL) is handled by parser.c; the fake
 *     rejects `if` as an operand.
 * The "delegation" test cases (tag "delegation") check this boundary
 * directly; exclude them with CK_EXCLUDE_TAGS=delegation if your design
 * differs.
 *
 * Token layout: see test_tokens.h. A block is  LF INDENT ... DEDENT  and the
 * statement after a block follows the DEDENT directly.
 *
 * Test cases are tagged:  base  FUNEXP  BOOLTHEN  CONTROL  VALMEM  EXTKW
 * PARAMLISTS  INTERPOLATEDS  delegation. Skip what you have not implemented:
 *     make test EXCLUDE="CONTROL VALMEM"
 * (LAMBDAS, LISTS and ALGEBDT are intentionally not covered.)
 *
 * Tests rely on Check's fork mode (errors are reported through exit()).
 */

#include "error.h"
#include "fake_expression.h"
#include "test_tokens.h"
#include <check.h>
#include <stdio.h>
#include <stdlib.h>

int parse(void);

/* ------------------------------------------------------------------ */
/* Program building blocks                                             */
/* ------------------------------------------------------------------ */

/* import ifj26.*<LF> */
#define PROLOG KW(IMPORT), ID("ifj26"), TY(DOT), TY(MUL), LF
/* def name(): ret = */
#define HDR(name, ret)                                                         \
  KW(DEF), ID(name), LP, RP, TY(COLON), KW(ret), TY(ASSIGN)
/* def name(params): ret = */
#define HDR_P(name, ret, ...)                                                  \
  KW(DEF), ID(name), LP, __VA_ARGS__, RP, TY(COLON), KW(ret), TY(ASSIGN)
#define PARAM(name, ty) ID(name), TY(COLON), KW(ty)
/* @main def name(): Unit = */
#define MAIN_HDR(name) TY(AT), ID("main"), HDR(name, UNIT)
/* indented block with the given statements (include their LFs) */
#define BLK(...) LF, INDENT, __VA_ARGS__, DEDENT

#define CALL0(f) ID(f), LP, RP
#define CALL1(f, ...) ID(f), LP, __VA_ARGS__, RP
#define PRINT(...) CALL1("print", __VA_ARGS__)
#define VAL(name, ...) KW(VAL), ID(name), TY(ASSIGN), __VA_ARGS__
#define VAR(name, ...) KW(VAR), ID(name), TY(ASSIGN), __VA_ARGS__
#define SET(name, ...) ID(name), TY(ASSIGN), __VA_ARGS__
#define LT_(a, b) ID(a), TY(LT), LIT_INT(b)
#define GT_(a, b) ID(a), TY(GT), LIT_INT(b)
#define TO ID("to")
#define UNTIL ID("until")
#define BY ID("by")
#define DOT_(m) TY(DOT), ID(m)

/* ------------------------------------------------------------------ */
/* Test generators                                                     */
/* ------------------------------------------------------------------ */

static void run_accepting(void) {
  size_t len = mock_unread();
  int rc = parse();
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(mock_unread() == 0, "parser stopped with %zu unread tokens",
                mock_unread());
  ck_assert_msg(mock_calls() > len,
                "parser accepted the program without looking at EOF");
}

/* whole token stream must be accepted */
#define OK_TEST(name, ...)                                                     \
  START_TEST(name) {                                                           \
    PUSH(__VA_ARGS__);                                                         \
    run_accepting();                                                           \
  }                                                                            \
  END_TEST

/* whole token stream must be rejected (exit code chosen at registration) */
#define BAD_TEST(name, ...)                                                    \
  START_TEST(name) {                                                           \
    PUSH(__VA_ARGS__);                                                         \
    parse();                                                                   \
  }                                                                            \
  END_TEST

/* statements inside the body of `@main def run(): Unit =` */
#define MAIN_OK(name, ...) OK_TEST(name, PROLOG, MAIN_HDR("run"), BLK(__VA_ARGS__))
#define MAIN_BAD(name, ...)                                                    \
  BAD_TEST(name, PROLOG, MAIN_HDR("run"), BLK(__VA_ARGS__))

/* statements inside the body of `def f(): <ret> =` */
#define FN_OK(name, ret, ...) OK_TEST(name, PROLOG, HDR("f", ret), BLK(__VA_ARGS__))

/* ================================================================== */
/* base: prolog                                                        */
/* ================================================================== */

OK_TEST(prolog_then_main, PROLOG, MAIN_HDR("run"), LP, RP, LF)
/* missing @main is a semantic error (3), not a syntax error */
OK_TEST(prolog_only, PROLOG)
OK_TEST(prolog_only_without_newline, KW(IMPORT), ID("ifj26"), TY(DOT),
        TY(MUL))

BAD_TEST(prolog_empty_input, END)
BAD_TEST(prolog_missing, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_missing_import, ID("ifj26"), TY(DOT), TY(MUL), LF,
         MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_missing_dot, KW(IMPORT), ID("ifj26"), TY(MUL), LF,
         MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_missing_star, KW(IMPORT), ID("ifj26"), TY(DOT), LF,
         MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_wrong_wildcard, KW(IMPORT), ID("ifj26"), TY(DOT), TY(PLUS),
         LF, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_missing_module, KW(IMPORT), TY(DOT), TY(MUL), LF,
         MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_wrong_module, KW(IMPORT), ID("foo"), TY(DOT), TY(MUL), LF,
         MAIN_HDR("run"), LP, RP, LF)
/* identifiers are case-sensitive */
BAD_TEST(prolog_module_wrong_case, KW(IMPORT), ID("IFJ26"), TY(DOT), TY(MUL),
         LF, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_module_prefix_only, KW(IMPORT), ID("ifj"), TY(DOT), TY(MUL),
         LF, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_module_as_string, KW(IMPORT), LIT_STR("ifj26"), TY(DOT),
         TY(MUL), LF, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_extra_token, KW(IMPORT), ID("ifj26"), TY(DOT), TY(MUL),
         ID("x"), LF, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_same_line_as_def, KW(IMPORT), ID("ifj26"), TY(DOT), TY(MUL),
         MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_twice, PROLOG, PROLOG, MAIN_HDR("run"), LP, RP, LF)
BAD_TEST(prolog_after_function, PROLOG, MAIN_HDR("run"), LP, RP, LF, PROLOG)
BAD_TEST(prolog_import_as_identifier, ID("import"), ID("ifj26"), TY(DOT),
         TY(MUL), LF, MAIN_HDR("run"), LP, RP, LF)

/* ================================================================== */
/* base: function definitions                                          */
/* ================================================================== */

OK_TEST(fn_returns_int, PROLOG, HDR("f", INT), LIT_INT(1), LF)
OK_TEST(fn_returns_double, PROLOG, HDR("f", DOUBLE), LIT_DBL(1.5), LF)
OK_TEST(fn_returns_string, PROLOG, HDR("f", STRING), LIT_STR("x"), LF)
OK_TEST(fn_returns_unit, PROLOG, HDR("f", UNIT), LP, RP, LF)
OK_TEST(fn_return_type_omitted, PROLOG, KW(DEF), ID("f"), LP, RP, TY(ASSIGN),
        LIT_INT(1), LF)
OK_TEST(fn_return_type_omitted_with_params, PROLOG, KW(DEF), ID("f"), LP,
        PARAM("a", INT), RP, TY(ASSIGN), ID("a"), LF)
OK_TEST(fn_one_param, PROLOG, HDR_P("f", INT, PARAM("a", INT)), ID("a"), LF)
OK_TEST(fn_two_params, PROLOG,
        HDR_P("f", INT, PARAM("a", INT), COMMA, PARAM("b", DOUBLE)), ID("a"),
        LF)
OK_TEST(fn_params_of_all_types, PROLOG,
        HDR_P("f", INT, PARAM("a", INT), COMMA, PARAM("b", DOUBLE), COMMA,
              PARAM("c", STRING), COMMA, PARAM("d", UNIT)),
        ID("a"), LF)
/* spec 1.2: trailing comma before ')' (the newline is inside parentheses) */
OK_TEST(fn_params_trailing_comma, PROLOG, KW(DEF), ID("f"), LP,
        PARAM("a", INT), COMMA, PARAM("b", INT), COMMA, RP_NL, TY(COLON),
        KW(INT), TY(ASSIGN), ID("a"), LF)
/* ... but only with a line break before ')' */
BAD_TEST(fn_params_trailing_comma_one_line, PROLOG,
         HDR_P("f", INT, PARAM("a", INT), COMMA), ID("a"), LF)
OK_TEST(fn_underscore_and_digit_names, PROLOG,
        HDR_P("_f1", INT, PARAM("_a", INT), COMMA, PARAM("b2_", INT)),
        ID("_a"), LF)
OK_TEST(fn_one_line_body_is_call, PROLOG, HDR("f", UNIT), PRINT(LIT_INT(1)),
        LF)
OK_TEST(fn_one_line_body_is_call_without_args, PROLOG, HDR("f", INT),
        CALL0("readInt"), LF)
OK_TEST(fn_one_line_body_is_expression, PROLOG,
        HDR_P("f", INT, PARAM("a", INT)), ID("a"), TY(MUL), LIT_INT(2),
        TY(PLUS), LIT_INT(1), LF)
OK_TEST(fn_one_line_body_at_eof, PROLOG, HDR("f", INT), LIT_INT(1))
OK_TEST(fn_block_body_single_expression, PROLOG, HDR("f", INT),
        BLK(LIT_INT(1), LF))
OK_TEST(fn_block_body_several_statements, PROLOG, HDR("f", INT),
        BLK(VAR("r", LIT_INT(1)), LF, SET("r", ID("r"), TY(PLUS), LIT_INT(1)),
            LF, ID("r"), LF))
/* file without final newline: scanner emits DEDENT right before EOF */
OK_TEST(fn_block_body_at_eof_without_newline, PROLOG, HDR("f", INT), LF,
        INDENT, LIT_INT(1), DEDENT)
OK_TEST(fn_block_body_return_type_omitted, PROLOG, KW(DEF), ID("f"), LP, RP,
        TY(ASSIGN), BLK(VAL("x", LIT_INT(1)), LF, ID("x"), LF))

OK_TEST(main_same_line, PROLOG, MAIN_HDR("run"), LP, RP, LF)
OK_TEST(main_own_line, PROLOG, TY(AT), ID("main"), LF, HDR("run", UNIT), LP,
        RP, LF)
OK_TEST(main_function_called_main, PROLOG, MAIN_HDR("main"), LP, RP, LF)
OK_TEST(main_with_block, PROLOG, MAIN_HDR("run"), BLK(PRINT(LIT_INT(1)), LF))
OK_TEST(main_own_line_with_block, PROLOG, TY(AT), ID("main"), LF,
        HDR("run", UNIT), BLK(PRINT(LIT_INT(1)), LF))

OK_TEST(two_one_line_functions, PROLOG, HDR("a", INT), LIT_INT(1), LF,
        HDR("b", INT), LIT_INT(2), LF)
OK_TEST(block_function_then_one_line, PROLOG, HDR("a", INT), BLK(LIT_INT(1), LF),
        HDR("b", INT), LIT_INT(2), LF)
OK_TEST(one_line_function_then_block, PROLOG, HDR("a", INT), LIT_INT(1), LF,
        HDR("b", INT), BLK(LIT_INT(2), LF))
OK_TEST(two_block_functions, PROLOG, HDR("a", INT), BLK(LIT_INT(1), LF),
        HDR("b", INT), BLK(LIT_INT(2), LF))
OK_TEST(helper_then_main, PROLOG, HDR("helper", INT), LIT_INT(1), LF,
        MAIN_HDR("run"), BLK(PRINT(LIT_INT(1)), LF))
OK_TEST(main_then_helper, PROLOG, MAIN_HDR("run"), BLK(PRINT(LIT_INT(1)), LF),
        HDR("helper", INT), LIT_INT(1), LF)

/* complete example program from spec section 2 */
OK_TEST(spec_example_factorial, PROLOG,
        HDR_P("factorial", INT, PARAM("n", INT)),
        BLK(VAR("result", LIT_INT(1)), LF,
            KW(VAR), ID("i"), TY(COLON), KW(INT), TY(ASSIGN), ID("n"), LF,
            KW(WHILE), GT_("i", 1), KW(DO),
            BLK(SET("result", ID("result"), TY(MUL), ID("i")), LF,
                SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF),
            ID("result"), LF),
        MAIN_HDR("runFoo"),
        BLK(VAL("n", CALL0("readInt")), LF,
            VAL("result", CALL1("factorial", ID("n"))), LF,
            PRINT(ID("result")), LF,
            PRINT(LIT_STR("\n")), LF))

BAD_TEST(annotation_not_main, PROLOG, TY(AT), ID("foo"), HDR("f", UNIT), LP, RP,
         LF)
BAD_TEST(annotation_without_name, PROLOG, TY(AT), HDR("f", UNIT), LP, RP, LF)
BAD_TEST(annotation_main_as_string, PROLOG, TY(AT), LIT_STR("main"),
         HDR("f", UNIT), LP, RP, LF)
BAD_TEST(annotation_without_function, PROLOG, TY(AT), ID("main"), LF)
BAD_TEST(annotation_without_function_at_eof, PROLOG, TY(AT), ID("main"))
BAD_TEST(annotation_before_val, PROLOG, TY(AT), ID("main"), VAL("x", LIT_INT(1)),
         LF)
BAD_TEST(def_without_name, PROLOG, KW(DEF), LP, RP, TY(COLON), KW(INT),
         TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_name_is_keyword, PROLOG, KW(DEF), KW(WHILE), LP, RP, TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_name_is_type_keyword, PROLOG, KW(DEF), KW(INT), LP, RP, TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_name_is_literal, PROLOG, KW(DEF), LIT_INT(1), LP, RP, TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_name_is_string, PROLOG, KW(DEF), LIT_STR("f"), LP, RP, TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_missing_open_paren, PROLOG, KW(DEF), ID("f"), RP, TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_missing_close_paren, PROLOG, KW(DEF), ID("f"), LP, PARAM("a", INT),
         TY(COLON), KW(INT), TY(ASSIGN), ID("a"), LF)
BAD_TEST(def_extra_close_paren, PROLOG, KW(DEF), ID("f"), LP, RP, RP, TY(COLON),
         KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_colon_without_type, PROLOG, KW(DEF), ID("f"), LP, RP, TY(COLON),
         TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_type_without_colon, PROLOG, KW(DEF), ID("f"), LP, RP, KW(INT),
         TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_return_type_not_a_type, PROLOG, KW(DEF), ID("f"), LP, RP,
         TY(COLON), KW(WHILE), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_return_type_literal, PROLOG, KW(DEF), ID("f"), LP, RP, TY(COLON),
         LIT_INT(1), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(def_missing_assign, PROLOG, KW(DEF), ID("f"), LP, RP, TY(COLON),
         KW(INT), LIT_INT(1), LF)
BAD_TEST(def_eq_instead_of_assign, PROLOG, KW(DEF), ID("f"), LP, RP, TY(COLON),
         KW(INT), TY(EQ), LIT_INT(1), LF)
BAD_TEST(def_missing_body, PROLOG, HDR("f", INT), LF)
BAD_TEST(def_missing_body_at_eof, PROLOG, HDR("f", INT))
/* spec 1.2: blocks cannot be empty */
BAD_TEST(def_empty_block, PROLOG, HDR("f", INT), LF, INDENT, DEDENT)
BAD_TEST(def_block_not_indented, PROLOG, HDR("f", INT), LF, LIT_INT(1), LF)
BAD_TEST(def_body_then_garbage_same_line, PROLOG, HDR("f", INT), LIT_INT(1),
         VAL("x", LIT_INT(2)), LF)
BAD_TEST(def_one_line_body_then_indent, PROLOG, HDR("f", INT), LIT_INT(1), LF,
         INDENT, LIT_INT(2), LF, DEDENT)
/* an unfinished expression cannot continue on the next logical line */
BAD_TEST(def_body_keyword, PROLOG, HDR("f", INT), KW(DEF), LF)

BAD_TEST(param_without_type, PROLOG, KW(DEF), ID("f"), LP, ID("a"), RP,
         TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(param_colon_without_type, PROLOG, KW(DEF), ID("f"), LP, ID("a"),
         TY(COLON), RP, TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(param_without_colon, PROLOG, KW(DEF), ID("f"), LP, ID("a"), KW(INT),
         RP, TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(param_without_name, PROLOG, HDR_P("f", INT, TY(COLON), KW(INT)),
         LIT_INT(1), LF)
BAD_TEST(param_name_is_keyword, PROLOG, HDR_P("f", INT, KW(DEF), TY(COLON),
         KW(INT)), LIT_INT(1), LF)
BAD_TEST(param_type_not_a_type, PROLOG, HDR_P("f", INT, ID("a"), TY(COLON),
         KW(WHILE)), LIT_INT(1), LF)
BAD_TEST(param_type_literal, PROLOG, HDR_P("f", INT, ID("a"), TY(COLON),
         LIT_INT(1)), LIT_INT(1), LF)
BAD_TEST(param_with_default_value, PROLOG, HDR_P("f", INT, PARAM("a", INT),
         TY(ASSIGN), LIT_INT(1)), ID("a"), LF)
BAD_TEST(params_double_comma, PROLOG, HDR_P("f", INT, PARAM("a", INT), COMMA,
         COMMA, PARAM("b", INT)), LIT_INT(1), LF)
BAD_TEST(params_leading_comma, PROLOG, HDR_P("f", INT, COMMA, PARAM("a", INT)),
         LIT_INT(1), LF)
BAD_TEST(params_missing_comma, PROLOG, HDR_P("f", INT, PARAM("a", INT),
         PARAM("b", INT)), LIT_INT(1), LF)
BAD_TEST(params_lone_comma, PROLOG, HDR_P("f", INT, COMMA), LIT_INT(1), LF)
BAD_TEST(params_semicolon_separator, PROLOG, HDR_P("f", INT, PARAM("a", INT),
         SEMI, PARAM("b", INT)), LIT_INT(1), LF)

/* spec 2: only function definitions are allowed at top level */
BAD_TEST(top_level_val, PROLOG, VAL("x", LIT_INT(1)), LF)
BAD_TEST(top_level_var, PROLOG, VAR("x", LIT_INT(1)), LF)
BAD_TEST(top_level_expression, PROLOG, LIT_INT(1), LF)
BAD_TEST(top_level_call, PROLOG, PRINT(LIT_INT(1)), LF)
BAD_TEST(top_level_assignment, PROLOG, SET("x", LIT_INT(1)), LF)
BAD_TEST(top_level_return, PROLOG, KW(RETURN), LIT_INT(1), LF)
BAD_TEST(top_level_while, PROLOG, KW(WHILE), GT_("i", 1), KW(DO),
         BLK(PRINT(ID("i")), LF))
BAD_TEST(top_level_if, PROLOG, KW(IF), LT_("x", 1), KW(THEN),
         BLK(PRINT(ID("x")), LF), KW(ELSE), BLK(PRINT(ID("x")), LF))
BAD_TEST(top_level_indented_def, PROLOG, INDENT, HDR("f", INT), LIT_INT(1), LF,
         DEDENT)
BAD_TEST(top_level_garbage_after_function, PROLOG, HDR("f", INT), LIT_INT(1),
         LF, RP)
BAD_TEST(top_level_second_function_invalid, PROLOG, HDR("f", INT), LIT_INT(1),
         LF, KW(DEF), ID("g"), LP, RP, TY(COLON), TY(ASSIGN), LIT_INT(1), LF)

/* ================================================================== */
/* base: statements in blocks                                          */
/* ================================================================== */

MAIN_OK(stmt_val_untyped, VAL("x", LIT_INT(1)), LF)
MAIN_OK(stmt_val_typed_int, KW(VAL), ID("x"), TY(COLON), KW(INT), TY(ASSIGN),
        LIT_INT(1), LF)
MAIN_OK(stmt_val_typed_double, KW(VAL), ID("x"), TY(COLON), KW(DOUBLE),
        TY(ASSIGN), LIT_DBL(1.0), LF)
MAIN_OK(stmt_val_typed_string, KW(VAL), ID("x"), TY(COLON), KW(STRING),
        TY(ASSIGN), LIT_STR("s"), LF)
MAIN_OK(stmt_val_typed_unit, KW(VAL), ID("u"), TY(COLON), KW(UNIT), TY(ASSIGN),
        LP, RP, LF)
MAIN_OK(stmt_var_untyped, VAR("x", LIT_INT(1)), LF)
MAIN_OK(stmt_var_typed, KW(VAR), ID("x"), TY(COLON), KW(DOUBLE), TY(ASSIGN),
        LIT_INT(1), LF)
MAIN_OK(stmt_val_expression, VAL("x", LP, LIT_INT(1), TY(PLUS), LIT_INT(2), RP,
        TY(MUL), TY(MINUS), LIT_INT(3)), LF)
MAIN_OK(stmt_val_init_call, VAL("n", CALL0("readInt")), LF)
MAIN_OK(stmt_val_init_call_with_args, VAL("s", ID("subStr"), LP, LIT_STR("abc"),
        COMMA, LIT_INT(0), COMMA, LIT_INT(1), RP), LF)
MAIN_OK(stmt_assignment, VAR("x", LIT_INT(1)), LF,
        SET("x", ID("x"), TY(PLUS), LIT_INT(1)), LF)
MAIN_OK(stmt_assignment_call, VAR("x", LIT_INT(1)), LF,
        SET("x", CALL0("readInt")), LF)
MAIN_OK(stmt_assignment_unit, KW(VAR), ID("u"), TY(COLON), KW(UNIT),
        TY(ASSIGN), LP, RP, LF, SET("u", LP, RP), LF)
MAIN_OK(stmt_call_no_args, CALL0("readLine"), LF)
MAIN_OK(stmt_call_term_args, ID("g"), LP, LIT_INT(1), COMMA, ID("a"), COMMA,
        LIT_STR("s"), COMMA, LIT_DBL(2.0), RP, LF)
MAIN_OK(stmt_call_unit_arg, PRINT(LP, RP), LF)
MAIN_OK(stmt_expression_identifier, VAL("x", LIT_INT(1)), LF, ID("x"), LF)
MAIN_OK(stmt_expression_arithmetic, LIT_INT(1), TY(PLUS), LIT_INT(2), LF)
MAIN_OK(stmt_expression_parenthesized, LP, LIT_INT(1), RP, LF)
MAIN_OK(stmt_unit_literal, LP, RP, LF)
MAIN_OK(stmt_return_bare, KW(RETURN), LF)
MAIN_OK(stmt_return_bare_then_more, KW(RETURN), LF, PRINT(LIT_INT(1)), LF)
FN_OK(stmt_return_value, INT, KW(RETURN), LIT_INT(1), LF)
FN_OK(stmt_return_expression, INT, KW(RETURN), LIT_INT(1), TY(PLUS), LIT_INT(2),
      LF)
FN_OK(stmt_return_call, INT, KW(RETURN), CALL0("readInt"), LF)
MAIN_OK(stmt_semicolon_two, VAL("a", LIT_INT(1)), SEMI, VAL("b", LIT_INT(2)),
        LF)
MAIN_OK(stmt_semicolon_three, VAL("a", LIT_INT(1)), SEMI, VAL("b", LIT_INT(2)),
        SEMI, PRINT(ID("a")), LF)
MAIN_OK(stmt_semicolon_and_lines, VAR("a", LIT_INT(1)), SEMI,
        SET("a", LIT_INT(2)), LF, PRINT(ID("a")), SEMI, PRINT(ID("a")), LF)
MAIN_OK(stmt_many_lines, VAL("a", LIT_INT(1)), LF, VAL("b", LIT_INT(2)), LF,
        VAR("c", ID("a"), TY(PLUS), ID("b")), LF, SET("c", ID("c"), TY(MUL),
        LIT_INT(2)), LF, PRINT(ID("c")), LF)

/* last statement directly followed by DEDENT (file without final newline) */
#define AT_EOF(name, ...)                                                      \
  OK_TEST(name, PROLOG, MAIN_HDR("run"), LF, INDENT, __VA_ARGS__, DEDENT)
AT_EOF(eof_after_val, VAL("x", LIT_INT(1)))
AT_EOF(eof_after_assignment, VAR("x", LIT_INT(1)), LF, SET("x", LIT_INT(2)))
AT_EOF(eof_after_call, PRINT(LIT_INT(1)))
AT_EOF(eof_after_bare_return, KW(RETURN))
AT_EOF(eof_after_return_value, KW(RETURN), LIT_INT(1))
AT_EOF(eof_after_semicolon_list, VAL("a", LIT_INT(1)), SEMI, PRINT(ID("a")))

MAIN_BAD(stmt_val_without_init, KW(VAL), ID("x"), TY(COLON), KW(INT), LF)
MAIN_BAD(stmt_val_without_init_untyped, KW(VAL), ID("x"), LF)
MAIN_BAD(stmt_val_empty_rhs, KW(VAL), ID("x"), TY(ASSIGN), LF)
MAIN_BAD(stmt_val_without_name, KW(VAL), TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_val_name_keyword, KW(VAL), KW(DEF), TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_val_name_literal, KW(VAL), LIT_INT(1), TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_val_colon_without_type, KW(VAL), ID("x"), TY(COLON), TY(ASSIGN),
         LIT_INT(1), LF)
MAIN_BAD(stmt_val_type_without_colon, KW(VAL), ID("x"), KW(INT), TY(ASSIGN),
         LIT_INT(1), LF)
MAIN_BAD(stmt_val_type_not_a_type, KW(VAL), ID("x"), TY(COLON), KW(WHILE),
         TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_val_eq_instead_of_assign, KW(VAL), ID("x"), TY(EQ), LIT_INT(1),
         LF)
MAIN_BAD(stmt_val_two_names, KW(VAL), ID("x"), ID("y"), TY(ASSIGN), LIT_INT(1),
         LF)
MAIN_BAD(stmt_var_without_name, KW(VAR), TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_var_without_init, KW(VAR), ID("x"), TY(COLON), KW(INT), LF)
MAIN_BAD(stmt_assignment_empty_rhs, VAR("x", LIT_INT(1)), LF, ID("x"),
         TY(ASSIGN), LF)
MAIN_BAD(stmt_assignment_double_assign, VAR("x", LIT_INT(1)), LF, ID("x"),
         TY(ASSIGN), TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_assignment_to_literal, LIT_INT(1), TY(ASSIGN), LIT_INT(2), LF)
MAIN_BAD(stmt_assignment_to_expression, ID("a"), TY(PLUS), ID("b"), TY(ASSIGN),
         LIT_INT(1), LF)
MAIN_BAD(stmt_assignment_compound, VAR("x", LIT_INT(1)), LF, ID("x"), TY(PLUS),
         TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_two_without_separator, VAL("a", LIT_INT(1)), VAL("b", LIT_INT(2)),
         LF)
MAIN_BAD(stmt_adjacent_literals, LIT_INT(1), LIT_INT(2), LF)
MAIN_BAD(stmt_adjacent_identifiers, ID("a"), ID("b"), LF)
MAIN_BAD(stmt_extra_close_paren, ID("a"), RP, LF)
MAIN_BAD(stmt_line_starts_with_operator, VAL("x", LIT_INT(1)), LF, TY(MUL),
         LIT_INT(2), LF)
MAIN_BAD(stmt_unexpected_indent, VAL("a", LIT_INT(1)), LF,
         INDENT, VAL("b", LIT_INT(2)), LF, DEDENT)
MAIN_BAD(stmt_return_return, KW(RETURN), KW(RETURN), LF)
MAIN_BAD(stmt_return_assign, KW(RETURN), TY(ASSIGN), LIT_INT(1), LF)
MAIN_BAD(stmt_call_unclosed, ID("g"), LP, LIT_INT(1), LF)
MAIN_BAD(stmt_call_double_comma, ID("g"), LP, LIT_INT(1), COMMA, COMMA,
         LIT_INT(2), RP, LF)
MAIN_BAD(stmt_call_only_comma, ID("g"), LP, COMMA, RP, LF)
MAIN_BAD(stmt_call_missing_comma, ID("g"), LP, LIT_INT(1), LIT_INT(2), RP, LF)
MAIN_BAD(stmt_nested_def, HDR("g", INT), LIT_INT(1), LF)
MAIN_BAD(stmt_nested_main_annotation, TY(AT), ID("main"), HDR("g", UNIT), LP,
         RP, LF)
MAIN_BAD(stmt_import, PROLOG)
MAIN_BAD(stmt_lone_then, KW(THEN), LIT_INT(1), LF)
MAIN_BAD(stmt_lone_do, KW(DO), LIT_INT(1), LF)
MAIN_BAD(stmt_type_keyword, KW(INT), LF)

/* ================================================================== */
/* base: if / else                                                     */
/* ================================================================== */

#define IF_ELSE(cond_a, cond_b, then_stmt, else_stmt)                          \
  KW(IF), LT_(cond_a, cond_b), KW(THEN), BLK(then_stmt, LF), KW(ELSE),            \
      BLK(else_stmt, LF)

MAIN_OK(if_else_basic, VAL("x", LIT_INT(1)), LF,
        IF_ELSE("x", 5, PRINT(LIT_INT(1)), PRINT(LIT_INT(2))))
/* spec 2.1 example: () as an empty branch */
MAIN_OK(if_else_unit_branch, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 5), KW(THEN), BLK(PRINT(LIT_STR("prilis malo")), LF),
        KW(ELSE), BLK(LP, RP, LF))
MAIN_OK(if_else_several_statements, VAR("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 5), KW(THEN),
        BLK(SET("x", LIT_INT(2)), LF, PRINT(ID("x")), LF),
        KW(ELSE),
        BLK(SET("x", LIT_INT(3)), LF, PRINT(ID("x")), LF))
MAIN_OK(if_else_then_statement, VAL("x", LIT_INT(1)), LF,
        IF_ELSE("x", 5, PRINT(LIT_INT(1)), PRINT(LIT_INT(2))),
        PRINT(LIT_INT(3)), LF)
MAIN_OK(if_else_nested_in_then, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 5), KW(THEN),
        BLK(IF_ELSE("x", 2, PRINT(LIT_INT(1)), PRINT(LIT_INT(2)))),
        KW(ELSE), BLK(PRINT(LIT_INT(3)), LF))
MAIN_OK(if_else_nested_in_else, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 5), KW(THEN), BLK(PRINT(LIT_INT(1)), LF),
        KW(ELSE),
        BLK(IF_ELSE("x", 9, PRINT(LIT_INT(2)), PRINT(LIT_INT(3)))))
MAIN_OK(if_else_nested_then_statement, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 5), KW(THEN),
        BLK(IF_ELSE("x", 2, PRINT(LIT_INT(1)), PRINT(LIT_INT(2))),
            PRINT(LIT_INT(9)), LF),
        KW(ELSE), BLK(PRINT(LIT_INT(3)), LF))
MAIN_OK(if_condition_on_arithmetic, VAL("x", LIT_INT(1)), LF,
        KW(IF), ID("x"), TY(PLUS), LIT_INT(1), TY(GEQ), ID("x"), TY(MUL),
        LIT_INT(2), KW(THEN), BLK(PRINT(LIT_INT(1)), LF), KW(ELSE),
        BLK(PRINT(LIT_INT(2)), LF))
MAIN_OK(if_condition_parenthesized, VAL("x", LIT_INT(1)), LF,
        KW(IF), LP, LT_("x", 1), RP, KW(THEN), BLK(PRINT(LIT_INT(1)), LF),
        KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
MAIN_OK(if_condition_strings, VAL("s", LIT_STR("a")), LF,
        KW(IF), ID("s"), TY(EQ), LIT_STR("b"), KW(THEN),
        BLK(PRINT(LIT_INT(1)), LF), KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
FN_OK(if_else_returns, INT, VAL("x", LIT_INT(1)), LF,
      KW(IF), LT_("x", 5), KW(THEN), BLK(KW(RETURN), LIT_INT(1), LF), KW(ELSE),
      BLK(KW(RETURN), LIT_INT(2), LF))
/* if as the very last thing in the file (DEDENT DEDENT DEDENT EOF) */
OK_TEST(if_else_at_eof, PROLOG, MAIN_HDR("run"), LF, INDENT, KW(IF),
        LT_("x", 1), KW(THEN), BLK(PRINT(LIT_INT(1)), LF), KW(ELSE), LF,
        INDENT, PRINT(LIT_INT(2)), DEDENT, DEDENT)

MAIN_BAD(if_missing_condition, KW(IF), KW(THEN), BLK(PRINT(LIT_INT(1)), LF),
         KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(if_missing_then, KW(IF), LT_("x", 1), BLK(PRINT(LIT_INT(1)), LF),
         KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(if_then_body_missing, KW(IF), LT_("x", 1), KW(THEN), LF, KW(ELSE),
         BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(if_then_body_not_indented, KW(IF), LT_("x", 1), KW(THEN), LF,
         PRINT(LIT_INT(1)), LF, KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(if_else_body_missing, KW(IF), LT_("x", 1), KW(THEN),
         BLK(PRINT(LIT_INT(1)), LF), KW(ELSE), LF)
/* else indented inside the then-block */
MAIN_BAD(if_else_inside_then_block, KW(IF), LT_("x", 1), KW(THEN), LF, INDENT,
         PRINT(LIT_INT(1)), LF, KW(ELSE), BLK(PRINT(LIT_INT(2)), LF), DEDENT)
MAIN_BAD(if_else_after_other_statement, KW(IF), LT_("x", 1), KW(THEN),
         BLK(PRINT(LIT_INT(1)), LF), PRINT(LIT_INT(0)), LF, KW(ELSE),
         BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(if_lone_else, KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(if_double_else, IF_ELSE("x", 1, PRINT(LIT_INT(1)), PRINT(LIT_INT(2))), KW(ELSE), BLK(PRINT(LIT_INT(3)), LF))

/* ================================================================== */
/* base: while                                                         */
/* ================================================================== */

MAIN_OK(while_basic, VAR("i", LIT_INT(5)), LF, KW(WHILE), GT_("i", 1), KW(DO),
        BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(while_several_statements, VAR("i", LIT_INT(5)), LF, KW(WHILE),
        GT_("i", 1), KW(DO),
        BLK(PRINT(ID("i")), LF, SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(while_then_statement, VAR("i", LIT_INT(5)), LF, KW(WHILE), GT_("i", 1),
        KW(DO), BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF),
        PRINT(ID("i")), LF)
MAIN_OK(while_nested, VAR("i", LIT_INT(5)), LF, KW(WHILE), GT_("i", 1), KW(DO),
        BLK(VAR("j", ID("i")), LF, KW(WHILE), GT_("j", 0), KW(DO),
            BLK(SET("j", ID("j"), TY(MINUS), LIT_INT(1)), LF),
            SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(while_inside_if, VAR("i", LIT_INT(5)), LF,
        KW(IF), GT_("i", 1), KW(THEN),
        BLK(KW(WHILE), GT_("i", 1), KW(DO),
            BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF)),
        KW(ELSE), BLK(LP, RP, LF))
MAIN_OK(if_inside_while, VAR("i", LIT_INT(5)), LF, KW(WHILE), GT_("i", 1),
        KW(DO),
        BLK(IF_ELSE("i", 3, PRINT(LIT_INT(1)), PRINT(LIT_INT(2))),
            SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(while_condition_parenthesized, VAR("i", LIT_INT(5)), LF, KW(WHILE), LP,
        GT_("i", 1), RP, KW(DO),
        BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(while_condition_complex, VAR("i", LIT_INT(5)), LF, KW(WHILE), ID("i"),
        TY(MUL), LIT_INT(2), TY(NEQ), LP, ID("i"), TY(PLUS), LIT_INT(1), RP,
        KW(DO), BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))

MAIN_BAD(while_missing_do, KW(WHILE), GT_("i", 1), BLK(PRINT(ID("i")), LF))
MAIN_BAD(while_missing_condition, KW(WHILE), KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_BAD(while_missing_body, KW(WHILE), GT_("i", 1), KW(DO), LF)
MAIN_BAD(while_body_not_indented, KW(WHILE), GT_("i", 1), KW(DO), LF,
         PRINT(ID("i")), LF)
MAIN_BAD(while_do_on_next_line, KW(WHILE), GT_("i", 1), LF, KW(DO),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(while_then_instead_of_do, KW(WHILE), GT_("i", 1), KW(THEN),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(while_empty_block, KW(WHILE), GT_("i", 1), KW(DO), LF, INDENT, DEDENT)

/* ================================================================== */
/* FUNEXP                                                              */
/* ================================================================== */

MAIN_OK(funexp_spec_example, VAL("result", LIT_INT(2), TY(MUL),
        ID("factorial"), LP, CALL0("readInt"), TY(PLUS), LIT_INT(1), RP), LF,
        PRINT(ID("toStr"), LP, ID("result"), TY(PLUS), ID("strLength"), LP,
              ID("subStr"), LP, LIT_STR("abcd"), COMMA, LIT_INT(1), COMMA,
              LIT_INT(3), RP, RP, RP), LF)
MAIN_OK(funexp_call_expression_args, ID("g"), LP, ID("a"), TY(PLUS),
        LIT_INT(1), COMMA, ID("b"), TY(MUL), LIT_INT(2), RP, LF)
MAIN_OK(funexp_call_trailing_comma, ID("g"), LP, LIT_INT(1), COMMA, LIT_INT(2),
        COMMA, RP, LF)
MAIN_OK(funexp_in_if_condition, KW(IF), CALL0("readInt"), TY(LT), LIT_INT(1),
        KW(THEN), BLK(PRINT(LIT_INT(1)), LF), KW(ELSE),
        BLK(PRINT(LIT_INT(2)), LF))
MAIN_OK(funexp_in_while_condition, VAR("i", LIT_INT(3)), LF, KW(WHILE),
        CALL1("f", ID("i")), TY(GT), LIT_INT(0), KW(DO),
        BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(funexp_in_assignment, VAR("x", LIT_INT(1)), LF,
        SET("x", CALL0("readInt"), TY(PLUS), CALL1("f", ID("x"))), LF)
FN_OK(funexp_in_return, INT, KW(RETURN), CALL0("readInt"), TY(PLUS),
      LIT_INT(1), LF)
OK_TEST(funexp_one_line_body, PROLOG, HDR_P("f", INT, PARAM("x", INT)),
        CALL1("g", ID("x")), TY(MUL), LIT_INT(2), LF)
OK_TEST(funexp_recursion, PROLOG, HDR_P("fact", INT, PARAM("n", INT)),
        BLK(KW(IF), ID("n"), TY(LEQ), LIT_INT(1), KW(THEN),
            BLK(KW(RETURN), LIT_INT(1), LF), KW(ELSE),
            BLK(KW(RETURN), ID("n"), TY(MUL), ID("fact"), LP, ID("n"),
                TY(MINUS), LIT_INT(1), RP, LF)))


/* ================================================================== */
/* BOOLTHEN                                                            */
/* ================================================================== */

MAIN_OK(bool_val_literals, VAL("t", KW(TRUE)), LF, VAL("f", KW(FALSE)), LF)
MAIN_OK(bool_val_typed, KW(VAL), ID("b"), TY(COLON), KW(BOOLEAN), TY(ASSIGN),
        KW(TRUE), LF)
MAIN_OK(bool_val_expression, VAL("x", LIT_INT(1)), LF,
        VAL("b", TY(NOT), ID("x"), TY(LT), LIT_INT(1), TY(AND), KW(TRUE),
            TY(OR), KW(FALSE)), LF)
MAIN_OK(bool_store_relation, VAL("x", LIT_INT(1)), LF,
        VAL("b", ID("x"), TY(LT), LIT_INT(1)), LF)
OK_TEST(bool_param_and_return, PROLOG,
        HDR_P("neg", BOOLEAN, PARAM("b", BOOLEAN)), TY(NOT), ID("b"), LF)
OK_TEST(bool_return_relation, PROLOG, HDR_P("pos", BOOLEAN, PARAM("x", INT)),
        GT_("x", 0), TY(OR), ID("x"), TY(EQ), LIT_INT(0), LF)
FN_OK(bool_return_true, BOOLEAN, KW(RETURN), KW(TRUE), LF)
MAIN_OK(bool_condition_variable, VAL("b", KW(TRUE)), LF, KW(IF), ID("b"),
        KW(THEN), BLK(PRINT(LIT_INT(1)), LF), KW(ELSE),
        BLK(PRINT(LIT_INT(2)), LF))
MAIN_OK(bool_condition_and_or, VAL("x", LIT_INT(1)), LF, KW(IF), GT_("x", 0),
        TY(AND), LT_("x", 9), TY(OR), ID("x"), TY(EQ), LIT_INT(42), KW(THEN),
        BLK(PRINT(LIT_INT(1)), LF), KW(ELSE), BLK(PRINT(LIT_INT(2)), LF))
MAIN_OK(bool_while_flag, VAR("go", KW(TRUE)), LF, KW(WHILE), ID("go"), KW(DO),
        BLK(SET("go", KW(FALSE)), LF))
MAIN_OK(bool_while_not, VAR("done", KW(FALSE)), LF, KW(WHILE), TY(NOT),
        ID("done"), KW(DO), BLK(SET("done", KW(TRUE)), LF))
/* if without else */
MAIN_OK(bool_if_without_else, VAL("x", LIT_INT(1)), LF, KW(IF), LT_("x", 0),
        KW(THEN), BLK(PRINT(LIT_STR("negative")), LF))
MAIN_OK(bool_if_without_else_then_statement, VAL("x", LIT_INT(1)), LF, KW(IF),
        LT_("x", 0), KW(THEN), BLK(PRINT(LIT_STR("negative")), LF),
        PRINT(ID("x")), LF)
MAIN_OK(bool_if_without_else_twice, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 0), KW(THEN), BLK(PRINT(LIT_INT(1)), LF),
        KW(IF), GT_("x", 0), KW(THEN), BLK(PRINT(LIT_INT(2)), LF))
MAIN_OK(bool_if_without_else_nested, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 0), KW(THEN),
        BLK(KW(IF), TY(MINUS), ID("x"), TY(GT), LIT_INT(5), KW(THEN), BLK(PRINT(LIT_INT(1)), LF)),
        PRINT(LIT_INT(2)), LF)
/* spec 5.2 example */
MAIN_OK(bool_else_if, VAL("x", LIT_INT(1)), LF, KW(IF), LT_("x", 0), KW(THEN),
        BLK(PRINT(LIT_STR("negative")), LF), KW(ELSE), KW(IF), ID("x"),
        TY(EQ), LIT_INT(0), KW(THEN), BLK(PRINT(LIT_STR("zero")), LF))
MAIN_OK(bool_else_if_else, VAL("x", LIT_INT(1)), LF, KW(IF), LT_("x", 0),
        KW(THEN), BLK(PRINT(LIT_STR("negative")), LF), KW(ELSE), KW(IF),
        ID("x"), TY(EQ), LIT_INT(0), KW(THEN), BLK(PRINT(LIT_STR("zero")), LF),
        KW(ELSE), BLK(PRINT(LIT_STR("positive")), LF))
MAIN_OK(bool_else_if_chain, VAL("x", LIT_INT(1)), LF,
        KW(IF), LT_("x", 0), KW(THEN), BLK(PRINT(LIT_INT(0)), LF),
        KW(ELSE), KW(IF), LT_("x", 1), KW(THEN), BLK(PRINT(LIT_INT(1)), LF),
        KW(ELSE), KW(IF), LT_("x", 2), KW(THEN), BLK(PRINT(LIT_INT(2)), LF),
        KW(ELSE), BLK(PRINT(LIT_INT(3)), LF), PRINT(LIT_INT(4)), LF)

MAIN_BAD(bool_else_if_missing_then, KW(IF), LT_("x", 0), KW(THEN),
         BLK(PRINT(LIT_INT(1)), LF), KW(ELSE), KW(IF), LT_("x", 1),
         BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(bool_else_if_missing_condition, KW(IF), LT_("x", 0), KW(THEN),
         BLK(PRINT(LIT_INT(1)), LF), KW(ELSE), KW(IF), KW(THEN),
         BLK(PRINT(LIT_INT(2)), LF))
MAIN_BAD(bool_val_empty_rhs, KW(VAL), ID("b"), TY(COLON), KW(BOOLEAN),
         TY(ASSIGN), LF)
MAIN_BAD(bool_name_is_true, KW(VAL), KW(TRUE), TY(ASSIGN), LIT_INT(1), LF)

/* ================================================================== */
/* CONTROL: if as expression, one-line branches, for                   */
/* ================================================================== */

/* spec 5.3: val absolute = if x < 0 then 0 - x else x */
MAIN_OK(control_if_expression_one_line, VAR("x", TY(MINUS), LIT_INT(5)), LF,
        VAL("absolute", KW(IF), LT_("x", 0), KW(THEN), LIT_INT(0), TY(MINUS),
            ID("x"), KW(ELSE), ID("x")), LF)
/* spec 5.3: abs2 */
MAIN_OK(control_if_expression_blocks, VAR("x", TY(MINUS), LIT_INT(5)), LF,
        VAL("abs2", KW(IF), LT_("x", 0), KW(THEN),
            BLK(LIT_INT(0), TY(MINUS), ID("x"), LF), KW(ELSE),
            BLK(ID("x"), LF)),
        PRINT(ID("abs2")), LF)
/* spec 5.3: abs3 */
MAIN_OK(control_if_expression_mixed, VAR("x", TY(MINUS), LIT_INT(5)), LF,
        VAL("abs3", KW(IF), LT_("x", 0), KW(THEN), LIT_INT(0), TY(MINUS),
            ID("x"), KW(ELSE), BLK(ID("x"), LF)),
        PRINT(ID("abs3")), LF)
MAIN_OK(control_if_expression_block_then_one_line_else, VAR("x", TY(MINUS), LIT_INT(5)),
        LF, VAL("y", KW(IF), LT_("x", 0), KW(THEN),
            BLK(LIT_INT(0), TY(MINUS), ID("x"), LF), KW(ELSE), ID("x")), LF)
MAIN_OK(control_if_expression_else_if, VAL("x", LIT_INT(1)), LF,
        VAL("y", KW(IF), LT_("x", 0), KW(THEN), TY(MINUS), LIT_INT(1), KW(ELSE), KW(IF),
            GT_("x", 0), KW(THEN), LIT_INT(1), KW(ELSE), LIT_INT(0)), LF)
MAIN_OK(control_if_expression_in_assignment, VAR("x", LIT_INT(1)), LF,
        SET("x", KW(IF), LT_("x", 0), KW(THEN), LIT_INT(0), KW(ELSE),
            ID("x")), LF)
FN_OK(control_if_expression_in_return, INT, VAL("x", LIT_INT(1)), LF,
      KW(RETURN), KW(IF), LT_("x", 0), KW(THEN), LIT_INT(0), KW(ELSE), ID("x"),
      LF)
OK_TEST(control_if_expression_function_body, PROLOG,
        HDR_P("abs", INT, PARAM("x", INT)), KW(IF), LT_("x", 0), KW(THEN),
        LIT_INT(0), TY(MINUS), ID("x"), KW(ELSE), ID("x"), LF)
MAIN_OK(control_if_statement_one_line, VAL("x", LIT_INT(1)), LF, KW(IF),
        LT_("x", 0), KW(THEN), PRINT(LIT_INT(1)), KW(ELSE), PRINT(LIT_INT(2)),
        LF)
MAIN_OK(control_if_statement_block_then_one_line_else, VAL("x", LIT_INT(1)),
        LF, KW(IF), LT_("x", 0), KW(THEN), BLK(PRINT(LIT_INT(1)), LF),
        KW(ELSE), PRINT(LIT_INT(2)), LF)
MAIN_OK(control_if_statement_one_line_then_block_else, VAL("x", LIT_INT(1)),
        LF, KW(IF), LT_("x", 0), KW(THEN), PRINT(LIT_INT(1)), KW(ELSE),
        BLK(PRINT(LIT_INT(2)), LF))

MAIN_BAD(control_if_expression_else_without_body, VAL("y", KW(IF),
         LT_("x", 0), KW(THEN), LIT_INT(1), KW(ELSE)), LF)
MAIN_BAD(control_if_expression_then_without_body, VAL("y", KW(IF),
         LT_("x", 0), KW(THEN), KW(ELSE), LIT_INT(1)), LF)
MAIN_BAD(control_if_expression_double_else, VAL("y", KW(IF), LT_("x", 0),
         KW(THEN), LIT_INT(1), KW(ELSE), LIT_INT(2), KW(ELSE), LIT_INT(3)), LF)
MAIN_BAD(control_if_expression_missing_then, VAL("y", KW(IF), LT_("x", 0),
         LIT_INT(1), KW(ELSE), LIT_INT(2)), LF)

/* for: one-line header */
#define FOR_HDR(var, ...) KW(FOR), ID(var), TY(ARROW), __VA_ARGS__, KW(DO)

/* spec 5.3: for i <- 1 to 10 by 2 do / print(i) */
MAIN_OK(control_for_to_by, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(10), BY,
        LIT_INT(2)), BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_to, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(10)),
        BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_until, FOR_HDR("i", LIT_INT(0), UNTIL, LIT_INT(10)),
        BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_negative_step, FOR_HDR("i", LIT_INT(10), TO, LIT_INT(1), BY,
        TY(MINUS), LIT_INT(1)), BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_expression_bounds, VAL("n", LIT_INT(3)), LF,
        FOR_HDR("i", ID("n"), TY(MINUS), LIT_INT(1), TO, ID("n"), TY(MUL),
                LIT_INT(2), TY(PLUS), LIT_INT(1), BY, ID("n")),
        BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_parenthesized_bounds, FOR_HDR("i", LP, LIT_INT(1), RP, TO,
        LP, LIT_INT(5), RP), BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_one_line_body, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)),
        PRINT(ID("i")), LF)
MAIN_OK(control_for_several_statements, VAR("s", LIT_INT(0)), LF,
        FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)),
        BLK(SET("s", ID("s"), TY(PLUS), ID("i")), LF, PRINT(ID("s")), LF))
MAIN_OK(control_for_then_statement, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)),
        BLK(PRINT(ID("i")), LF), PRINT(LIT_STR("done")), LF)
MAIN_OK(control_for_nested, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)),
        BLK(FOR_HDR("j", LIT_INT(1), UNTIL, ID("i")),
            BLK(PRINT(ID("j")), LF)))
MAIN_OK(control_for_inside_while, VAR("k", LIT_INT(2)), LF, KW(WHILE),
        GT_("k", 0), KW(DO),
        BLK(FOR_HDR("i", LIT_INT(1), TO, ID("k")), BLK(PRINT(ID("i")), LF),
            SET("k", ID("k"), TY(MINUS), LIT_INT(1)), LF))
MAIN_OK(control_for_call_bound, VAL("s", LIT_STR("abc")), LF,
        FOR_HDR("i", LIT_INT(0), UNTIL, CALL1("strLength", ID("s"))),
        BLK(PRINT(ID("i")), LF))
OK_TEST(control_for_at_eof, PROLOG, MAIN_HDR("run"), LF, INDENT,
        FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)), LF, INDENT, PRINT(ID("i")),
        DEDENT, DEDENT)

/* for: multi-line header (spec 5.3 example) */
MAIN_OK(control_for_multiline_two_guards, VAL("limit", LIT_INT(10)), LF,
        KW(FOR), LF, INDENT,
        ID("i"), TY(ARROW), LIT_INT(0), UNTIL, ID("limit"), LF,
        KW(IF), ID("i"), TY(NEQ), LIT_INT(3), LF,
        KW(IF), LT_("i", 8), LF,
        DEDENT, KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_multiline_no_guard, KW(FOR), LF, INDENT, ID("i"),
        TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, DEDENT, KW(DO),
        BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_multiline_one_guard, KW(FOR), LF, INDENT, ID("i"),
        TY(ARROW), LIT_INT(1), TO, LIT_INT(9), BY, LIT_INT(2), LF, KW(IF),
        GT_("i", 3), LF, DEDENT, KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_OK(control_for_multiline_one_line_body, KW(FOR), LF, INDENT, ID("i"),
        TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, KW(IF), GT_("i", 2), LF,
        DEDENT, KW(DO), PRINT(ID("i")), LF)
MAIN_OK(control_for_multiline_bool_guard, KW(FOR), LF, INDENT, ID("i"),
        TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, KW(IF), GT_("i", 1),
        TY(AND), LT_("i", 4), LF, DEDENT, KW(DO), BLK(PRINT(ID("i")), LF))

MAIN_BAD(control_for_missing_arrow, KW(FOR), ID("i"), LIT_INT(1), TO,
         LIT_INT(3), KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_assign_instead_of_arrow, KW(FOR), ID("i"), TY(ASSIGN),
         LIT_INT(1), TO, LIT_INT(3), KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_missing_range_word, FOR_HDR("i", LIT_INT(1), LIT_INT(3)),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_unknown_range_word, FOR_HDR("i", LIT_INT(1), ID("upto"),
         LIT_INT(3)), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_missing_upper_bound, FOR_HDR("i", LIT_INT(1), TO),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_missing_lower_bound, FOR_HDR("i", TO, LIT_INT(3)),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_missing_step, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3), BY),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_two_steps, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(9), BY,
         LIT_INT(2), BY, LIT_INT(3)), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_missing_do, KW(FOR), ID("i"), TY(ARROW), LIT_INT(1), TO,
         LIT_INT(3), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_literal_variable, KW(FOR), LIT_INT(1), TY(ARROW),
         LIT_INT(1), TO, LIT_INT(3), KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_keyword_variable, KW(FOR), KW(VAL), TY(ARROW), LIT_INT(1),
         TO, LIT_INT(3), KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_missing_body, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)),
         LF)
MAIN_BAD(control_for_empty_block, FOR_HDR("i", LIT_INT(1), TO, LIT_INT(3)), LF,
         INDENT, DEDENT)
MAIN_BAD(control_for_multiline_no_generator, KW(FOR), LF, KW(DO),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_multiline_not_indented, KW(FOR), LF, ID("i"), TY(ARROW),
         LIT_INT(1), TO, LIT_INT(5), LF, KW(DO), BLK(PRINT(ID("i")), LF))
/* spec 5.3: more generators are not supported */
MAIN_BAD(control_for_multiline_two_generators, KW(FOR), LF, INDENT, ID("i"),
         TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, ID("j"), TY(ARROW),
         LIT_INT(1), TO, LIT_INT(5), LF, DEDENT, KW(DO),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_multiline_guard_without_if, KW(FOR), LF, INDENT, ID("i"),
         TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, ID("i"), TY(NEQ),
         LIT_INT(3), LF, DEDENT, KW(DO), BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_multiline_empty_guard, KW(FOR), LF, INDENT, ID("i"),
         TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, KW(IF), LF, DEDENT, KW(DO),
         BLK(PRINT(ID("i")), LF))
MAIN_BAD(control_for_multiline_missing_do, KW(FOR), LF, INDENT, ID("i"),
         TY(ARROW), LIT_INT(1), TO, LIT_INT(5), LF, DEDENT,
         BLK(PRINT(ID("i")), LF))

/* ================================================================== */
/* VALMEM                                                              */
/* ================================================================== */

MAIN_OK(valmem_string_length, VAL("n", LIT_STR("abc"), DOT_("length")), LF)
MAIN_OK(valmem_chain, VAL("number", LIT_DBL(2.5)), LF,
        VAL("i", ID("number"), DOT_("floor"), DOT_("toInt")), LF)
MAIN_OK(valmem_to_string, VAL("x", LIT_INT(1)), LF,
        VAL("s", ID("x"), DOT_("toString")), LF)
MAIN_OK(valmem_parenthesized_receiver, VAL("i", LP, LIT_DBL(1.5), RP,
        DOT_("toInt")), LF)
MAIN_OK(valmem_in_condition, VAL("s", LIT_STR("abc")), LF, KW(IF), ID("s"),
        DOT_("length"), TY(GT), LIT_INT(2), KW(THEN), BLK(PRINT(ID("s")), LF),
        KW(ELSE), BLK(LP, RP, LF))
MAIN_OK(valmem_as_statement, VAL("x", LIT_INT(1)), LF, ID("x"),
        DOT_("toString"), LF)
FN_OK(valmem_in_return, STRING, VAL("a", LIT_INT(1)), LF, KW(RETURN), LP,
      ID("a"), TY(PLUS), LIT_INT(1), RP, DOT_("toString"), LF)
MAIN_OK(valmem_in_assignment, VAR("n", LIT_INT(0)), LF,
        SET("n", LIT_STR("ab"), DOT_("length"), TY(PLUS), ID("n")), LF)

MAIN_BAD(valmem_assignment_to_member, ID("x"), DOT_("length"), TY(ASSIGN),
         LIT_INT(1), LF)

/* ================================================================== */
/* EXTKW                                                               */
/* ================================================================== */

#define EXT_HDR(recv, ty) KW(EXTENSION), LP, ID(recv), TY(COLON), KW(ty), RP

/* spec 5.9 example */
OK_TEST(extkw_spec_example, PROLOG, EXT_HDR("value", INT),
        BLK(KW(DEF), ID("twice"), TY(COLON), KW(INT), TY(ASSIGN), ID("value"),
            TY(MUL), LIT_INT(2), LF,
            HDR("foo", STRING), LIT_STR("foo"), TY(PLUS), ID("value"),
            DOT_("toString"), LF,
            HDR_P("plus", INT, PARAM("other", INT)), ID("value"), TY(PLUS),
            ID("other"), LF),
        KW(DEF), ID("someFn"), LP, RP, TY(ASSIGN),
        BLK(KW(VAL), ID("x"), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(6), LF,
            VAL("y", ID("x"), DOT_("twice")), LF,
            VAL("z", ID("x"), DOT_("foo"), LP, RP), LF,
            VAL("w", ID("x"), DOT_("plus"), LP, LIT_INT(12), RP), LF),
        MAIN_HDR("run"), BLK(CALL0("someFn"), LF))
OK_TEST(extkw_single_method, PROLOG, EXT_HDR("v", INT),
        BLK(HDR_P("plus", INT, PARAM("o", INT)), ID("v"), TY(PLUS), ID("o"),
            LF),
        MAIN_HDR("run"), BLK(PRINT(LP, LIT_INT(1), RP, DOT_("plus"), LP, LIT_INT(2),
                                   RP), LF))
OK_TEST(extkw_method_with_block_body, PROLOG, EXT_HDR("s", STRING),
        BLK(HDR("shout", STRING),
            BLK(VAL("t", ID("s"), TY(PLUS), LIT_STR("!")), LF, ID("t"), LF),
            HDR("len", INT), ID("s"), DOT_("length"), LF),
        MAIN_HDR("run"), BLK(PRINT(LIT_STR("a"), DOT_("shout"), LP, RP), LF))
OK_TEST(extkw_last_method_block_body, PROLOG, EXT_HDR("d", DOUBLE),
        BLK(HDR("half", DOUBLE), BLK(ID("d"), TY(DIV), LIT_DBL(2.0), LF)),
        MAIN_HDR("run"), LP, RP, LF)
OK_TEST(extkw_at_eof_without_newline, PROLOG, MAIN_HDR("run"), LP, RP, LF,
        EXT_HDR("v", INT), LF, INDENT, KW(DEF), ID("twice"), TY(COLON),
        KW(INT), TY(ASSIGN), ID("v"), TY(MUL), LIT_INT(2), DEDENT)
OK_TEST(extkw_two_extensions, PROLOG,
        EXT_HDR("v", INT), BLK(KW(DEF), ID("twice"), TY(COLON), KW(INT),
                               TY(ASSIGN), ID("v"), TY(MUL), LIT_INT(2), LF),
        EXT_HDR("b", BOOLEAN), BLK(KW(DEF), ID("flip"), TY(COLON), KW(BOOLEAN),
                                   TY(ASSIGN), TY(NOT), ID("b"), LF),
        MAIN_HDR("run"), LP, RP, LF)
OK_TEST(extkw_between_functions, PROLOG, HDR("a", INT), LIT_INT(1), LF,
        EXT_HDR("v", INT), BLK(HDR("foo", INT), ID("v"), LF),
        HDR("b", INT), LIT_INT(2), LF)
OK_TEST(extkw_method_several_params, PROLOG, EXT_HDR("v", INT),
        BLK(HDR_P("clamp", INT, PARAM("lo", INT), COMMA, PARAM("hi", INT)),
            ID("v"), LF),
        MAIN_HDR("run"), BLK(PRINT(LP, LIT_INT(5), RP, DOT_("clamp"), LP, LIT_INT(1),
                                   COMMA, LIT_INT(3), RP), LF))
OK_TEST(extkw_calls_in_expressions, PROLOG, EXT_HDR("v", INT),
        BLK(KW(DEF), ID("twice"), TY(COLON), KW(INT), TY(ASSIGN), ID("v"),
            TY(MUL), LIT_INT(2), LF,
            HDR_P("plus", INT, PARAM("o", INT)), ID("v"), TY(PLUS), ID("o"),
            LF),
        MAIN_HDR("run"),
        BLK(VAL("x", LIT_INT(3)), LF,
            VAL("y", ID("x"), DOT_("plus"), LP, ID("x"), DOT_("twice"), RP,
                DOT_("twice"), TY(PLUS), LIT_INT(1)), LF,
            KW(IF), ID("x"), DOT_("twice"), TY(GT), LIT_INT(4), KW(THEN),
            BLK(PRINT(ID("y")), LF), KW(ELSE), BLK(LP, RP, LF)))

BAD_TEST(extkw_missing_receiver, PROLOG, KW(EXTENSION),
         BLK(HDR("foo", INT), LIT_INT(1), LF))
BAD_TEST(extkw_empty_receiver, PROLOG, KW(EXTENSION), LP, RP,
         BLK(HDR("foo", INT), LIT_INT(1), LF))
BAD_TEST(extkw_receiver_without_type, PROLOG, KW(EXTENSION), LP, ID("v"), RP,
         BLK(HDR("foo", INT), LIT_INT(1), LF))
BAD_TEST(extkw_receiver_without_parens, PROLOG, KW(EXTENSION), ID("v"),
         TY(COLON), KW(INT), BLK(HDR("foo", INT), LIT_INT(1), LF))
BAD_TEST(extkw_two_receivers, PROLOG, KW(EXTENSION), LP, PARAM("a", INT), COMMA,
         PARAM("b", INT), RP, BLK(HDR("foo", INT), LIT_INT(1), LF))
BAD_TEST(extkw_receiver_keyword_name, PROLOG, KW(EXTENSION), LP, KW(DEF),
         TY(COLON), KW(INT), RP, BLK(HDR("foo", INT), LIT_INT(1), LF))
BAD_TEST(extkw_without_body, PROLOG, EXT_HDR("v", INT), LF)
BAD_TEST(extkw_without_body_at_eof, PROLOG, EXT_HDR("v", INT))
BAD_TEST(extkw_body_not_indented, PROLOG, EXT_HDR("v", INT), LF,
         HDR("foo", INT), LIT_INT(1), LF)
BAD_TEST(extkw_body_contains_val, PROLOG, EXT_HDR("v", INT),
         BLK(VAL("x", LIT_INT(1)), LF))
BAD_TEST(extkw_body_contains_expression, PROLOG, EXT_HDR("v", INT),
         BLK(ID("v"), TY(PLUS), LIT_INT(1), LF))
BAD_TEST(extkw_body_def_then_val, PROLOG, EXT_HDR("v", INT),
         BLK(HDR("foo", INT), LIT_INT(1), LF, VAL("x", LIT_INT(1)), LF))
BAD_TEST(extkw_inside_function, PROLOG, MAIN_HDR("run"),
         BLK(EXT_HDR("v", INT), BLK(HDR("foo", INT), LIT_INT(1), LF)))
BAD_TEST(extkw_after_main_annotation, PROLOG, TY(AT), ID("main"),
         EXT_HDR("v", INT), BLK(HDR("foo", INT), LIT_INT(1), LF))

/* ================================================================== */
/* PARAMLISTS                                                          */
/* ================================================================== */

/* spec 5.10 example */
OK_TEST(paramlists_spec_example, PROLOG,
        KW(DEF), ID("answer"), TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(42), LF,
        HDR("answerWithParens", INT), LIT_INT(42), LF,
        KW(DEF), ID("add"), LP, PARAM("a", INT), RP, LP, PARAM("b", INT), RP,
        LP, PARAM("c", INT), RP, TY(COLON), KW(INT), TY(ASSIGN), ID("a"),
        TY(PLUS), ID("b"), TY(PLUS), ID("c"), LF,
        KW(DEF), ID("offset"), LP, RP, LP, PARAM("value", INT), RP, TY(COLON),
        KW(INT), TY(ASSIGN), ID("value"), TY(PLUS), LIT_INT(1), LF,
        MAIN_HDR("run"),
        BLK(VAL("x", ID("answer")), LF,
            VAL("y", CALL0("answerWithParens")), LF,
            VAL("sum", ID("add"), LP, ID("x"), RP, LP, ID("y"), RP, LP,
                LIT_INT(1), RP), LF,
            VAL("result", ID("offset"), LP, RP, LP, ID("sum"), RP), LF,
            PRINT(ID("result")), LF))
OK_TEST(paramlists_no_list_no_type, PROLOG, KW(DEF), ID("answer"), TY(ASSIGN),
        LIT_INT(42), LF)
OK_TEST(paramlists_no_list_block_body, PROLOG, KW(DEF), ID("answer"),
        TY(COLON), KW(INT), TY(ASSIGN), BLK(VAL("a", LIT_INT(40)), LF, ID("a"),
        TY(PLUS), LIT_INT(2), LF))
OK_TEST(paramlists_two_empty_lists, PROLOG, KW(DEF), ID("f"), LP, RP, LP, RP,
        TY(COLON), KW(INT), TY(ASSIGN), LIT_INT(1), LF)
OK_TEST(paramlists_several_params_per_list, PROLOG, KW(DEF), ID("f"), LP,
        PARAM("a", INT), RP, LP, PARAM("b", INT), COMMA, PARAM("c", STRING),
        RP, TY(ASSIGN), ID("a"), LF)
OK_TEST(paramlists_trailing_comma_in_second_list, PROLOG, KW(DEF), ID("f"), LP,
        PARAM("a", INT), RP, LP, PARAM("b", INT), COMMA, RP_NL, TY(COLON),
        KW(INT), TY(ASSIGN), ID("b"), LF)
MAIN_OK(paramlists_call_as_statement, ID("add"), LP, LIT_INT(1), RP, LP,
        LIT_INT(2), RP, LP, LIT_INT(3), RP, LF)
MAIN_OK(paramlists_parameterless_in_expression, VAL("z", ID("answer"),
        TY(PLUS), LIT_INT(1)), LF)
MAIN_OK(paramlists_parameterless_as_argument, PRINT(ID("answer")), LF)
MAIN_OK(paramlists_call_in_assignment, VAR("s", LIT_INT(0)), LF,
        SET("s", ID("offset"), LP, RP, LP, ID("s"), RP), LF)
OK_TEST(paramlists_extension_method, PROLOG, EXT_HDR("v", INT),
        BLK(KW(DEF), ID("addTwo"), LP, PARAM("a", INT), RP, LP,
            PARAM("b", INT), RP, TY(COLON), KW(INT), TY(ASSIGN), ID("v"),
            TY(PLUS), ID("a"), TY(PLUS), ID("b"), LF),
        MAIN_HDR("run"),
        BLK(PRINT(LP, LIT_INT(1), RP, DOT_("addTwo"), LP, LIT_INT(2), RP, LP,
                  LIT_INT(3), RP), LF))

BAD_TEST(paramlists_second_list_unclosed, PROLOG, KW(DEF), ID("f"), LP,
         PARAM("a", INT), RP, LP, PARAM("b", INT), TY(COLON), KW(INT),
         TY(ASSIGN), ID("a"), LF)
BAD_TEST(paramlists_second_list_bad_param, PROLOG, KW(DEF), ID("f"), LP,
         PARAM("a", INT), RP, LP, ID("b"), RP, TY(COLON), KW(INT), TY(ASSIGN),
         ID("a"), LF)
BAD_TEST(paramlists_second_list_only_comma, PROLOG, KW(DEF), ID("f"), LP, RP,
         LP, COMMA, RP, TY(ASSIGN), LIT_INT(1), LF)
BAD_TEST(paramlists_type_between_lists, PROLOG, KW(DEF), ID("f"), LP,
         PARAM("a", INT), RP, TY(COLON), KW(INT), LP, PARAM("b", INT), RP,
         TY(ASSIGN), ID("a"), LF)

/* ================================================================== */
/* INTERPOLATEDS                                                       */
/* ================================================================== */

/* spec 5.6 example */
MAIN_OK(interp_spec_example, VAL("name", LIT_STR("IFJ")), LF,
        VAL("n", LIT_INT(26)), LF,
        PRINT(INTERP("$name${n + 1} costs $$0")), LF,
        PRINT(INTERP("He said \"hello\", $name.\nSecond line.")), LF)
MAIN_OK(interp_val_init, VAL("s", INTERP("x = $x")), LF)
MAIN_OK(interp_concat, VAL("s", INTERP("a"), TY(PLUS), LIT_STR("b")), LF)
FN_OK(interp_return, STRING, KW(RETURN), INTERP("v=$v"), LF)
OK_TEST(interp_one_line_body, PROLOG, HDR_P("greet", STRING,
        PARAM("who", STRING)), INTERP("hello $who"), LF)


/* ================================================================== */
/* Lexical / internal errors reported by the scanner                   */
/* ================================================================== */

#define SMALL_PROGRAM PROLOG, MAIN_HDR("run"), PRINT(LIT_INT(42)), LF

START_TEST(scanner_error_on_first_token) {
  mock_fail_at(0);
  PUSH(SMALL_PROGRAM);
  parse();
}
END_TEST

START_TEST(scanner_error_on_empty_input) {
  mock_fail_at(0);
  parse();
}
END_TEST

/* failure at every position of a valid program, including the final EOF */
START_TEST(scanner_error_at_any_position) {
  mock_fail_at(_i);
  PUSH(SMALL_PROGRAM);
  parse();
}
END_TEST

START_TEST(scanner_error_inside_block) {
  /* 5 prolog + 9 header + LF INDENT = 16 tokens before `print` */
  mock_fail_at(18);
  PUSH(PROLOG, MAIN_HDR("run"), BLK(PRINT(LIT_INT(1)), LF));
  parse();
}
END_TEST

/* spec 6: an internal error (99) must not be turned into a lexical one */
START_TEST(scanner_internal_error_on_first_token) {
  mock_fail_with(0, INTERN_ERR);
  PUSH(SMALL_PROGRAM);
  parse();
}
END_TEST

START_TEST(scanner_internal_error_in_middle) {
  mock_fail_with(8, INTERN_ERR);
  PUSH(SMALL_PROGRAM);
  parse();
}
END_TEST

/* ================================================================== */
/* Regression tests for obvious failure modes                          */
/* ================================================================== */

/* ')' of a non-empty parameter list consumed only once */
OK_TEST(regress_single_param_closes_paren_once, PROLOG,
        HDR_P("f", INT, PARAM("a", INT)), ID("a"), LF)
/* spec 1.2: no terminator needed before EOF */
OK_TEST(regress_eof_after_operator_expression, PROLOG, HDR("f", INT),
        LIT_INT(1), TY(PLUS), LIT_INT(2))
OK_TEST(regress_eof_after_parenthesized_body, PROLOG, HDR("f", INT), LP,
        LIT_INT(1), RP)
OK_TEST(regress_eof_after_call_body, PROLOG, HDR("f", UNIT), PRINT(LIT_INT(1)))
/* several blocks closed at once, then the next function */
OK_TEST(regress_double_dedent_then_def, PROLOG, MAIN_HDR("run"),
        BLK(VAR("i", LIT_INT(1)), LF, KW(WHILE), GT_("i", 0), KW(DO),
            BLK(SET("i", ID("i"), TY(MINUS), LIT_INT(1)), LF)),
        HDR("g", INT), LIT_INT(1), LF)
OK_TEST(regress_triple_dedent_at_eof, PROLOG, MAIN_HDR("run"), LF, INDENT,
        VAR("j", LIT_INT(1)), LF, KW(WHILE), GT_("i", 0), KW(DO), LF, INDENT, KW(WHILE), GT_("j", 0),
        KW(DO), LF, INDENT, SET("j", LIT_INT(0)), LF, DEDENT, DEDENT, DEDENT)
/* the parser must not quit after the first function */
BAD_TEST(regress_garbage_after_block_function, PROLOG, HDR("f", INT),
         BLK(LIT_INT(1), LF), LIT_INT(2), LF)
BAD_TEST(regress_garbage_after_last_dedent, PROLOG, MAIN_HDR("run"),
         BLK(PRINT(LIT_INT(1)), LF), RP)
/* the parser must not quit after the first statement */
MAIN_BAD(regress_error_in_last_statement, PRINT(LIT_INT(1)), LF,
         PRINT(LIT_INT(2)), LF, VAL("x", TY(MUL)), LF)
MAIN_BAD(regress_error_after_nested_block, KW(WHILE), GT_("i", 0), KW(DO),
         BLK(PRINT(ID("i")), LF), VAL("x", TY(MUL)), LF)

START_TEST(regress_deeply_nested_parentheses) {
  PUSH(PROLOG, HDR("f", INT));
  for (int i = 0; i < 300; i++)
    PUSH(LP);
  PUSH(LIT_INT(1));
  for (int i = 0; i < 300; i++)
    PUSH(RP);
  PUSH(LF);
  run_accepting();
}
END_TEST

START_TEST(regress_long_expression_chain) {
  PUSH(PROLOG, HDR("f", INT), LIT_INT(1));
  for (int i = 0; i < 1000; i++)
    PUSH(TY(PLUS), LIT_INT(1));
  PUSH(LF);
  run_accepting();
}
END_TEST

START_TEST(regress_many_functions) {
  static char names[100][8];
  PUSH(PROLOG);
  for (int i = 0; i < 100; i++) {
    snprintf(names[i], sizeof names[i], "f%d", i);
    if (i % 2)
      PUSH(HDR(names[i], INT), LIT_INT(i), LF);
    else
      PUSH(HDR(names[i], INT), BLK(LIT_INT(i), LF));
  }
  run_accepting();
}
END_TEST

START_TEST(regress_long_parameter_list) {
  static char names[100][8];
  PUSH(PROLOG, KW(DEF), ID("f"), LP);
  for (int i = 0; i < 100; i++) {
    snprintf(names[i], sizeof names[i], "p%d", i);
    if (i > 0)
      PUSH(COMMA);
    PUSH(PARAM(names[i], INT));
  }
  PUSH(RP, TY(COLON), KW(INT), TY(ASSIGN), ID("p0"), LF);
  run_accepting();
}
END_TEST

START_TEST(regress_many_statements) {
  PUSH(PROLOG, MAIN_HDR("run"), LF, INDENT, VAR("x", LIT_INT(0)), LF);
  for (int i = 0; i < 500; i++)
    PUSH(SET("x", ID("x"), TY(PLUS), LIT_INT(i)), LF);
  PUSH(DEDENT);
  run_accepting();
}
END_TEST

START_TEST(regress_deeply_nested_blocks) {
  enum { DEPTH = 40 };
  PUSH(PROLOG, MAIN_HDR("run"), LF, INDENT, VAR("i", LIT_INT(1)), LF);
  for (int i = 0; i < DEPTH; i++)
    PUSH(KW(WHILE), GT_("i", 0), KW(DO), LF, INDENT);
  PUSH(SET("i", LIT_INT(0)), LF);
  for (int i = 0; i < DEPTH; i++)
    PUSH(DEDENT);
  PUSH(PRINT(ID("i")), LF, DEDENT);
  run_accepting();
}
END_TEST

START_TEST(regress_deeply_nested_if_else) {
  enum { DEPTH = 30 };
  PUSH(PROLOG, MAIN_HDR("run"), LF, INDENT);
  for (int i = 0; i < DEPTH; i++)
    PUSH(KW(IF), LT_("x", i), KW(THEN), LF, INDENT);
  PUSH(PRINT(LIT_INT(0)), LF);
  /* each level: close its then-block, then a whole else-block */
  for (int i = 0; i < DEPTH; i++)
    PUSH(DEDENT, KW(ELSE), BLK(PRINT(LIT_INT(i)), LF));
  PUSH(DEDENT); /* end of main body */
  run_accepting();
}
END_TEST

/* ================================================================== */
/* delegation: parser.c hands every expression to parse_expression()   */
/* ================================================================== */

/* Some parse_expression() call must have started at identifier `id`
 * (i.e. parser.c did not eat part of the expression itself) and ended on a
 * token of type `stop` (parser.c continued from where it stopped). */
static const fake_expr_call_t *find_delegated(const char *id,
                                              TokenType stop) {
  const fake_expr_call_t *c = fake_expr_started_at_id(id);
  ck_assert_msg(c != NULL, "no parse_expression() call started at '%s'", id);
  ck_assert_msg(c->stop.type == stop,
                "expression starting at '%s' ended on token %d, expected %d",
                id, (int)c->stop.type, (int)stop);
  return c;
}

/* ... and parser.c passed lookahead_token = NULL */
static void expect_delegated(const char *id, TokenType stop) {
  const fake_expr_call_t *c = find_delegated(id, stop);
  ck_assert_msg(!c->has_second,
                "expression starting at '%s' got a second token (%d), "
                "expected lookahead_token == NULL",
                id, (int)c->second.type);
}

/* ... and parser.c passed the token after `id` as lookahead_token */
static void expect_delegated_2(const char *id, TokenType second,
                               TokenType stop) {
  const fake_expr_call_t *c = find_delegated(id, stop);
  ck_assert_msg(c->has_second,
                "expression statement starting at '%s' was called with "
                "lookahead_token == NULL, expected the token after it",
                id);
  ck_assert_msg(c->second.type == second,
                "expression starting at '%s' got second token %d, "
                "expected %d",
                id, (int)c->second.type, (int)second);
}

/* No parse_expression() call started at `id` (e.g. an assignment target). */
static void expect_not_delegated(const char *id) {
  ck_assert_msg(fake_expr_started_at_id(id) == NULL,
                "parse_expression() was called on '%s', which is not the "
                "start of an expression",
                id);
}

#define DELEG_TEST(name, checks, ...)                                          \
  START_TEST(name) {                                                           \
    PUSH(__VA_ARGS__);                                                         \
    run_accepting();                                                           \
    checks;                                                                    \
  }                                                                            \
  END_TEST

#define IN_MAIN(...) PROLOG, MAIN_HDR("run"), BLK(__VA_ARGS__)

DELEG_TEST(deleg_val_init, expect_delegated("a", TYPE_LF),
           IN_MAIN(VAL("x", ID("a"), TY(PLUS), LIT_INT(1)), LF))
DELEG_TEST(deleg_typed_var_init, expect_delegated("b", TYPE_LF),
           IN_MAIN(KW(VAR), ID("x"), TY(COLON), KW(INT), TY(ASSIGN), ID("b"),
                   TY(MUL), LIT_INT(2), LF))
DELEG_TEST(deleg_assignment_rhs, expect_delegated("r", TYPE_LF),
           IN_MAIN(VAR("x", LIT_INT(0)), LF,
                   SET("x", ID("r"), TY(PLUS), LIT_INT(1)), LF))
DELEG_TEST(deleg_if_condition, expect_delegated("c", KEYWORD_THEN),
           IN_MAIN(KW(IF), ID("c"), TY(LT), LIT_INT(1), KW(THEN),
                   BLK(PRINT(LIT_INT(1)), LF), KW(ELSE),
                   BLK(PRINT(LIT_INT(2)), LF)))
DELEG_TEST(deleg_while_condition, expect_delegated("w", KEYWORD_DO),
           IN_MAIN(VAR("w", LIT_INT(3)), LF, KW(WHILE), ID("w"), TY(GT),
                   LIT_INT(0), KW(DO),
                   BLK(SET("w", ID("w"), TY(MINUS), LIT_INT(1)), LF)))
DELEG_TEST(deleg_return_value, expect_delegated("rv", TYPE_LF),
           PROLOG, HDR("f", INT),
           BLK(VAL("rv", LIT_INT(1)), LF, KW(RETURN), ID("rv"), TY(PLUS),
               LIT_INT(1), LF))
DELEG_TEST(deleg_one_line_body, expect_delegated("ob", TYPE_LF),
           PROLOG, HDR_P("f", INT, PARAM("ob", INT)), ID("ob"), TY(MUL),
           LIT_INT(2), LF)
DELEG_TEST(deleg_one_line_body_at_eof, expect_delegated("ob", TYPE_EOF),
           PROLOG, HDR_P("f", INT, PARAM("ob", INT)), ID("ob"), TY(MUL),
           LIT_INT(2))
DELEG_TEST(deleg_semicolon_separated,
           {
             expect_delegated("s1", TYPE_SEMICOLON);
             expect_delegated("s2", TYPE_LF);
           },
           IN_MAIN(VAL("a", ID("s1")), SEMI, VAL("b", ID("s2")), LF))
DELEG_TEST(deleg_last_statement_before_dedent,
           expect_delegated("z", TYPE_DEDENT),
           PROLOG, MAIN_HDR("run"), LF, INDENT, VAL("x", ID("z")), DEDENT)

/* statements starting with an identifier: (identifier, second token) */
DELEG_TEST(deleg_id_call_statement,
           expect_delegated_2("print", TYPE_LPAREN, TYPE_LF),
           IN_MAIN(PRINT(LIT_INT(1)), LF))
DELEG_TEST(deleg_id_call_no_args, expect_delegated_2("go", TYPE_LPAREN, TYPE_LF),
           IN_MAIN(CALL0("go"), LF))
DELEG_TEST(deleg_id_call_before_dedent,
           expect_delegated_2("last", TYPE_LPAREN, TYPE_DEDENT),
           PROLOG, MAIN_HDR("run"), LF, INDENT, CALL0("last"), DEDENT)
DELEG_TEST(deleg_id_binary_statement,
           expect_delegated_2("bx", TYPE_PLUS, TYPE_LF),
           PROLOG, HDR_P("f", INT, PARAM("bx", INT)),
           BLK(ID("bx"), TY(PLUS), LIT_INT(1), LF))
DELEG_TEST(deleg_id_minus_statement,
           expect_delegated_2("mx", TYPE_MINUS, TYPE_LF),
           PROLOG, HDR_P("f", INT, PARAM("mx", INT)),
           BLK(ID("mx"), TY(MINUS), LIT_INT(1), LF))
DELEG_TEST(deleg_id_compare_statement,
           expect_delegated_2("cx", TYPE_LT, TYPE_LF),
           PROLOG, HDR_P("f", BOOLEAN, PARAM("cx", INT)),
           BLK(ID("cx"), TY(LT), LIT_INT(3), LF))
/* a bare identifier: the second token already ends the expression */
DELEG_TEST(deleg_bare_id_statement,
           expect_delegated_2("only", TYPE_LF, TYPE_LF),
           PROLOG, HDR_P("f", INT, PARAM("only", INT)), BLK(ID("only"), LF))
DELEG_TEST(deleg_bare_id_before_dedent,
           expect_delegated_2("only", TYPE_DEDENT, TYPE_DEDENT),
           PROLOG, HDR_P("f", INT, PARAM("only", INT)), LF, INDENT,
           ID("only"), DEDENT)
DELEG_TEST(deleg_bare_id_before_semicolon,
           {
             expect_delegated_2("p1", TYPE_SEMICOLON, TYPE_SEMICOLON);
             expect_delegated_2("p2", TYPE_LF, TYPE_LF);
           },
           PROLOG, HDR_P("f", INT, PARAM("p1", INT), COMMA, PARAM("p2", INT)),
           BLK(ID("p1"), SEMI, ID("p2"), LF))
DELEG_TEST(deleg_id_statements_semicolon,
           {
             expect_delegated_2("first", TYPE_LPAREN, TYPE_SEMICOLON);
             expect_delegated_2("second", TYPE_LPAREN, TYPE_LF);
           },
           IN_MAIN(CALL0("first"), SEMI, CALL0("second"), LF))
/* assignment: the target is not an expression, the right side is a normal
 * expression without a second token */
DELEG_TEST(deleg_assignment_target_not_delegated,
           {
             expect_not_delegated("tgt");
             expect_delegated("val", TYPE_LF);
           },
           IN_MAIN(VAR("tgt", LIT_INT(0)), LF,
                   SET("tgt", ID("val"), TY(MUL), LIT_INT(2)), LF))
DELEG_TEST(deleg_assignment_then_call,
           {
             expect_not_delegated("a1");
             expect_delegated("rhs", TYPE_LF);
             expect_delegated_2("print", TYPE_LPAREN, TYPE_LF);
           },
           IN_MAIN(VAR("a1", LIT_INT(0)), LF, SET("a1", ID("rhs")), LF,
                   PRINT(ID("a1")), LF))
/* parser.c continues with the token after the expression statement */
DELEG_TEST(deleg_id_statement_then_val,
           {
             expect_delegated_2("print", TYPE_LPAREN, TYPE_LF);
             expect_delegated("after", TYPE_LF);
           },
           IN_MAIN(PRINT(LIT_INT(1)), LF, VAL("v", ID("after")), LF))

/* the fake stops before `5`; parser.c must reject what is left */
MAIN_BAD(stmt_id_then_literal, ID("x"), LIT_INT(5), LF)
MAIN_BAD(stmt_id_then_id, ID("x"), ID("y"), LF)
MAIN_BAD(stmt_call_then_id, CALL0("f"), ID("y"), LF)
MAIN_BAD(stmt_id_then_colon, ID("x"), TY(COLON), KW(INT), LF)

/* scanner error on the token after the identifier: parser.c reads it */
START_TEST(stmt_lex_error_after_identifier) {
  PUSH(PROLOG, MAIN_HDR("run"), LF, INDENT, ID("x"), TY(PLUS), LIT_INT(1),
       LF, DEDENT);
  /* PROLOG = 5 tokens, MAIN_HDR = 9, LF INDENT = 2, ID("x") = 1:
   * call 17 reads the token after `x` */
  mock_fail_at(17);
  parse();
}
END_TEST

/* EXTKW: method call statement */
DELEG_TEST(deleg_id_method_statement,
           expect_delegated_2("obj", TYPE_DOT, TYPE_LF),
           IN_MAIN(VAL("obj", LIT_INT(1)), LF, ID("obj"), DOT_("foo"), LP, RP,
                   LF))

/* BOOLTHEN */
DELEG_TEST(deleg_if_without_else_condition,
           expect_delegated("flag", KEYWORD_THEN),
           IN_MAIN(KW(IF), ID("flag"), TY(AND), KW(TRUE), KW(THEN),
                   BLK(PRINT(LIT_INT(1)), LF)))

/* CONTROL */
DELEG_TEST(deleg_if_expression_parts,
           {
             expect_delegated("ic", KEYWORD_THEN);
             expect_delegated("it", KEYWORD_ELSE);
             expect_delegated("ie", TYPE_LF);
           },
           IN_MAIN(VAL("y", KW(IF), ID("ic"), TY(LT), LIT_INT(0), KW(THEN),
                       ID("it"), KW(ELSE), ID("ie")), LF))
DELEG_TEST(deleg_for_bounds_and_step,
           {
             expect_delegated("lo", TYPE_IDENTIFIER); /* stops at `to` */
             expect_delegated("hi", TYPE_IDENTIFIER); /* stops at `by` */
             expect_delegated("st", KEYWORD_DO);
           },
           IN_MAIN(KW(FOR), ID("i"), TY(ARROW), ID("lo"), TO, ID("hi"), BY,
                   ID("st"), KW(DO), BLK(PRINT(ID("i")), LF)))
DELEG_TEST(deleg_for_until_bound, expect_delegated("hi", KEYWORD_DO),
           IN_MAIN(KW(FOR), ID("i"), TY(ARROW), LIT_INT(0), UNTIL, ID("hi"),
                   KW(DO), BLK(PRINT(ID("i")), LF)))
DELEG_TEST(deleg_for_guard, expect_delegated("g1", TYPE_LF),
           IN_MAIN(KW(FOR), LF, INDENT, ID("i"), TY(ARROW), LIT_INT(1), TO,
                   LIT_INT(5), LF, KW(IF), ID("g1"), TY(NEQ), LIT_INT(3), LF,
                   DEDENT, KW(DO), BLK(PRINT(ID("i")), LF)))

/* parser.c continues from the token parse_expression() left behind, also
 * across several functions */
START_TEST(deleg_parser_continues_after_expression) {
  PUSH(PROLOG, HDR("f", INT), ID("a"), TY(PLUS), LIT_INT(1), LF,
       HDR("g", INT), ID("b"), LF);
  run_accepting();
  ck_assert_uint_ge(fake_expr_calls(), 2);
  expect_delegated("a", TYPE_LF);
  expect_delegated("b", TYPE_LF);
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

static void reset_mocks(void) {
  mock_reset();
  fake_expr_reset();
}

static TCase *new_tcase(Suite *s, const char *name, const char *tag) {
  TCase *tc = tcase_create(name);
  tcase_set_tags(tc, tag);
  tcase_set_timeout(tc, 5); /* catches infinite loops */
  tcase_add_checked_fixture(tc, reset_mocks, NULL);
  suite_add_tcase(s, tc);
  return tc;
}

static Suite *parser_suite(void) {
  Suite *s = suite_create("parser");
  TCase *tc;

  tc = new_tcase(s, "prolog", "base");
  ADD_ALL(tc, prolog_then_main, prolog_only, prolog_only_without_newline);
  ADD_BAD(tc, prolog_empty_input, prolog_missing, prolog_missing_import,
          prolog_missing_dot, prolog_missing_star, prolog_wrong_wildcard,
          prolog_missing_module, prolog_wrong_module, prolog_module_wrong_case,
          prolog_module_prefix_only, prolog_module_as_string,
          prolog_extra_token, prolog_same_line_as_def, prolog_twice,
          prolog_after_function, prolog_import_as_identifier);

  tc = new_tcase(s, "functions", "base");
  ADD_ALL(tc, fn_returns_int, fn_returns_double, fn_returns_string,
          fn_returns_unit, fn_return_type_omitted,
          fn_return_type_omitted_with_params, fn_one_param, fn_two_params,
          fn_params_of_all_types, fn_params_trailing_comma,
          fn_underscore_and_digit_names, fn_one_line_body_is_call,
          fn_one_line_body_is_call_without_args,
          fn_one_line_body_is_expression, fn_one_line_body_at_eof,
          fn_block_body_single_expression, fn_block_body_several_statements,
          fn_block_body_at_eof_without_newline,
          fn_block_body_return_type_omitted, main_same_line, main_own_line,
          main_function_called_main, main_with_block, main_own_line_with_block,
          two_one_line_functions, block_function_then_one_line,
          one_line_function_then_block, two_block_functions, helper_then_main,
          main_then_helper, spec_example_factorial);

  tc = new_tcase(s, "functions_invalid", "base");
  ADD_BAD(tc, annotation_not_main, annotation_without_name,
          annotation_main_as_string, annotation_without_function,
          annotation_without_function_at_eof, annotation_before_val,
          def_without_name, def_name_is_keyword, def_name_is_type_keyword,
          def_name_is_literal, def_name_is_string, def_missing_open_paren,
          def_missing_close_paren, def_extra_close_paren,
          def_colon_without_type, def_type_without_colon,
          def_return_type_not_a_type, def_return_type_literal,
          def_missing_assign, def_eq_instead_of_assign, def_missing_body,
          def_missing_body_at_eof, def_empty_block, def_block_not_indented,
          def_body_then_garbage_same_line, def_one_line_body_then_indent, def_body_keyword);
  ADD_BAD(tc, fn_params_trailing_comma_one_line, param_without_type, param_colon_without_type,
          param_without_colon, param_without_name, param_name_is_keyword,
          param_type_not_a_type, param_type_literal, param_with_default_value,
          params_double_comma, params_leading_comma, params_missing_comma,
          params_lone_comma, params_semicolon_separator);
  ADD_BAD(tc, top_level_val, top_level_var, top_level_expression,
          top_level_call, top_level_assignment, top_level_return,
          top_level_while, top_level_if, top_level_indented_def,
          top_level_garbage_after_function, top_level_second_function_invalid);

  tc = new_tcase(s, "statements", "base");
  ADD_ALL(tc, stmt_val_untyped, stmt_val_typed_int, stmt_val_typed_double,
          stmt_val_typed_string, stmt_val_typed_unit, stmt_var_untyped,
          stmt_var_typed, stmt_val_expression, stmt_val_init_call,
          stmt_val_init_call_with_args, stmt_assignment, stmt_assignment_call,
          stmt_assignment_unit, stmt_call_no_args, stmt_call_term_args,
          stmt_call_unit_arg, stmt_expression_identifier,
          stmt_expression_arithmetic, stmt_expression_parenthesized,
          stmt_unit_literal, stmt_return_bare, stmt_return_bare_then_more,
          stmt_return_value, stmt_return_expression, stmt_return_call,
          stmt_semicolon_two, stmt_semicolon_three, stmt_semicolon_and_lines,
          stmt_many_lines, eof_after_val, eof_after_assignment, eof_after_call,
          eof_after_bare_return, eof_after_return_value,
          eof_after_semicolon_list);

  tc = new_tcase(s, "statements_invalid", "base");
  ADD_BAD(tc, stmt_val_without_init, stmt_val_without_init_untyped,
          stmt_val_empty_rhs, stmt_val_without_name, stmt_val_name_keyword,
          stmt_val_name_literal, stmt_val_colon_without_type,
          stmt_val_type_without_colon, stmt_val_type_not_a_type,
          stmt_val_eq_instead_of_assign, stmt_val_two_names,
          stmt_var_without_name, stmt_var_without_init,
          stmt_assignment_empty_rhs, stmt_assignment_double_assign,
          stmt_assignment_to_literal, stmt_assignment_to_expression,
          stmt_assignment_compound, stmt_two_without_separator,
          stmt_adjacent_literals, stmt_adjacent_identifiers,
          stmt_extra_close_paren, stmt_line_starts_with_operator,
          stmt_unexpected_indent, stmt_return_return, stmt_return_assign,
          stmt_call_unclosed, stmt_call_double_comma, stmt_call_only_comma,
          stmt_call_missing_comma, stmt_nested_def,
          stmt_nested_main_annotation, stmt_import, stmt_lone_then,
          stmt_lone_do, stmt_type_keyword);

  tc = new_tcase(s, "if_else", "base");
  ADD_ALL(tc, if_else_basic, if_else_unit_branch, if_else_several_statements,
          if_else_then_statement, if_else_nested_in_then,
          if_else_nested_in_else, if_else_nested_then_statement,
          if_condition_on_arithmetic, if_condition_parenthesized,
          if_condition_strings, if_else_returns, if_else_at_eof);
  ADD_BAD(tc, if_missing_condition, if_missing_then, if_then_body_missing,
          if_then_body_not_indented, if_else_body_missing,
          if_else_inside_then_block, if_else_after_other_statement,
          if_lone_else, if_double_else);

  tc = new_tcase(s, "while", "base");
  ADD_ALL(tc, while_basic, while_several_statements, while_then_statement,
          while_nested, while_inside_if, if_inside_while,
          while_condition_parenthesized, while_condition_complex);
  ADD_BAD(tc, while_missing_do, while_missing_condition, while_missing_body,
          while_body_not_indented, while_do_on_next_line,
          while_then_instead_of_do,
          while_empty_block);

  tc = new_tcase(s, "funexp", "FUNEXP");
  ADD_ALL(tc, funexp_spec_example, funexp_call_expression_args,
          funexp_call_trailing_comma, funexp_in_if_condition,
          funexp_in_while_condition, funexp_in_assignment, funexp_in_return,
          funexp_one_line_body, funexp_recursion);

  tc = new_tcase(s, "boolthen", "BOOLTHEN");
  ADD_ALL(tc, bool_val_literals, bool_val_typed, bool_val_expression,
          bool_store_relation, bool_param_and_return, bool_return_relation,
          bool_return_true, bool_condition_variable, bool_condition_and_or,
          bool_while_flag, bool_while_not, bool_if_without_else,
          bool_if_without_else_then_statement, bool_if_without_else_twice,
          bool_if_without_else_nested, bool_else_if, bool_else_if_else,
          bool_else_if_chain);
  ADD_BAD(tc, bool_else_if_missing_then, bool_else_if_missing_condition,
          bool_val_empty_rhs,
          bool_name_is_true);

  tc = new_tcase(s, "control_if", "CONTROL");
  ADD_ALL(tc, control_if_expression_one_line, control_if_expression_blocks,
          control_if_expression_mixed,
          control_if_expression_block_then_one_line_else,
          control_if_expression_else_if, control_if_expression_in_assignment,
          control_if_expression_in_return,
          control_if_expression_function_body, control_if_statement_one_line,
          control_if_statement_block_then_one_line_else,
          control_if_statement_one_line_then_block_else);
  ADD_BAD(tc, control_if_expression_else_without_body,
          control_if_expression_then_without_body,
          control_if_expression_double_else,
          control_if_expression_missing_then);

  tc = new_tcase(s, "control_for", "CONTROL");
  ADD_ALL(tc, control_for_to_by, control_for_to, control_for_until,
          control_for_negative_step, control_for_expression_bounds,
          control_for_parenthesized_bounds, control_for_one_line_body,
          control_for_several_statements, control_for_then_statement,
          control_for_nested, control_for_inside_while,
          control_for_call_bound, control_for_at_eof,
          control_for_multiline_two_guards, control_for_multiline_no_guard,
          control_for_multiline_one_guard,
          control_for_multiline_one_line_body,
          control_for_multiline_bool_guard);
  ADD_BAD(tc, control_for_missing_arrow, control_for_assign_instead_of_arrow,
          control_for_missing_range_word, control_for_unknown_range_word,
          control_for_missing_upper_bound, control_for_missing_lower_bound,
          control_for_missing_step, control_for_two_steps,
          control_for_missing_do, control_for_literal_variable,
          control_for_keyword_variable, control_for_missing_body,
          control_for_empty_block, control_for_multiline_no_generator,
          control_for_multiline_not_indented,
          control_for_multiline_two_generators,
          control_for_multiline_guard_without_if,
          control_for_multiline_empty_guard, control_for_multiline_missing_do);

  tc = new_tcase(s, "valmem", "VALMEM");
  ADD_ALL(tc, valmem_string_length, valmem_chain, valmem_to_string,
          valmem_parenthesized_receiver, valmem_in_condition,
          valmem_as_statement, valmem_in_return, valmem_in_assignment);
  ADD_BAD(tc,
          valmem_assignment_to_member);

  tc = new_tcase(s, "extkw", "EXTKW");
  ADD_ALL(tc, extkw_spec_example, extkw_single_method,
          extkw_method_with_block_body, extkw_last_method_block_body,
          extkw_at_eof_without_newline, extkw_two_extensions,
          extkw_between_functions, extkw_method_several_params,
          extkw_calls_in_expressions);
  ADD_BAD(tc, extkw_missing_receiver, extkw_empty_receiver,
          extkw_receiver_without_type, extkw_receiver_without_parens,
          extkw_two_receivers, extkw_receiver_keyword_name, extkw_without_body,
          extkw_without_body_at_eof, extkw_body_not_indented,
          extkw_body_contains_val, extkw_body_contains_expression,
          extkw_body_def_then_val, extkw_inside_function,
          extkw_after_main_annotation);

  tc = new_tcase(s, "paramlists", "PARAMLISTS");
  ADD_ALL(tc, paramlists_spec_example, paramlists_no_list_no_type,
          paramlists_no_list_block_body, paramlists_two_empty_lists,
          paramlists_several_params_per_list,
          paramlists_trailing_comma_in_second_list,
          paramlists_call_as_statement, paramlists_parameterless_in_expression,
          paramlists_parameterless_as_argument, paramlists_call_in_assignment);
  ADD_BAD(tc, paramlists_second_list_unclosed,
          paramlists_second_list_bad_param, paramlists_second_list_only_comma,
          paramlists_type_between_lists);

  tc = new_tcase(s, "paramlists_extkw", "PARAMLISTS EXTKW");
  ADD_ALL(tc, paramlists_extension_method);

  tc = new_tcase(s, "interpolateds", "INTERPOLATEDS");
  ADD_ALL(tc, interp_spec_example, interp_val_init, interp_concat,
          interp_return, interp_one_line_body);

  tc = new_tcase(s, "scanner_errors", "base");
  ADD_ALL_EXIT(tc, SCANNER_ERR, scanner_error_on_first_token,
               scanner_error_on_empty_input, scanner_error_inside_block);
  /* SMALL_PROGRAM has 19 tokens; call 19 fetches the final EOF */
  tcase_add_loop_exit_test(tc, scanner_error_at_any_position, SCANNER_ERR, 0,
                           NTOK(SMALL_PROGRAM) + 1);
  ADD_ALL_EXIT(tc, INTERN_ERR, scanner_internal_error_on_first_token,
               scanner_internal_error_in_middle);

  tc = new_tcase(s, "regressions", "base");
  ADD_ALL(tc, regress_single_param_closes_paren_once,
          regress_eof_after_operator_expression,
          regress_eof_after_parenthesized_body, regress_eof_after_call_body,
          regress_double_dedent_then_def, regress_triple_dedent_at_eof,
          regress_deeply_nested_parentheses, regress_long_expression_chain,
          regress_many_functions, regress_long_parameter_list,
          regress_many_statements, regress_deeply_nested_blocks,
          regress_deeply_nested_if_else);
  ADD_BAD(tc, regress_garbage_after_block_function,
          regress_garbage_after_last_dedent, regress_error_in_last_statement,
          regress_error_after_nested_block);

  tc = new_tcase(s, "delegation", "delegation");
  ADD_ALL(tc, deleg_val_init, deleg_typed_var_init, deleg_assignment_rhs,
          deleg_if_condition, deleg_while_condition, deleg_return_value,
          deleg_one_line_body, deleg_one_line_body_at_eof,
          deleg_semicolon_separated, deleg_last_statement_before_dedent,
          deleg_parser_continues_after_expression);

  tc = new_tcase(s, "delegation_id_statement", "delegation");
  ADD_ALL(tc, deleg_id_call_statement, deleg_id_call_no_args,
          deleg_id_call_before_dedent, deleg_id_binary_statement,
          deleg_id_minus_statement, deleg_id_compare_statement,
          deleg_bare_id_statement, deleg_bare_id_before_dedent,
          deleg_bare_id_before_semicolon, deleg_id_statements_semicolon,
          deleg_assignment_target_not_delegated, deleg_assignment_then_call,
          deleg_id_statement_then_val);

  tc = new_tcase(s, "id_statement_errors", "base");
  ADD_BAD(tc, stmt_id_then_literal, stmt_id_then_id, stmt_call_then_id,
          stmt_id_then_colon);
  tcase_add_exit_test(tc, stmt_lex_error_after_identifier, SCANNER_ERR);

  tc = new_tcase(s, "delegation_extkw", "delegation EXTKW");
  ADD_ALL(tc, deleg_id_method_statement);

  tc = new_tcase(s, "delegation_boolthen", "delegation BOOLTHEN");
  ADD_ALL(tc, deleg_if_without_else_condition);

  tc = new_tcase(s, "delegation_control", "delegation CONTROL");
  ADD_ALL(tc, deleg_if_expression_parts, deleg_for_bounds_and_step,
          deleg_for_until_bound, deleg_for_guard);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(parser_suite());
  /* exit()-based error reporting requires forking */
  srunner_set_fork_status(sr, CK_FORK);
  /* honours CK_VERBOSITY, CK_RUN_CASE, CK_INCLUDE_TAGS, CK_EXCLUDE_TAGS */
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

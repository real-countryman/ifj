/**
 * @file tests/parser/expression/test_semantic.c
 * @brief TDD tests of the semantic output of parse_expression(): item types,
 *        implicit Int->Double conversions, the type of the whole expression
 *        and semantic errors. The scanner and the symtable are mocked.
 *
 *     int parse_expression(token_t *next_token, token_t *lookahead_token,
 *                          postfix_t *output);
 *
 * Contract (see src/parser/expression.h):
 *   output->tokens[0 .. token_cnt-1]  postfix order (test_postfix.c)
 *   output->expr_type                 type of the whole expression
 *   every item:
 *     token                literal / identifier / operator; () -> TYPE_UNIT
 *     identifier_type      LITERAL (literal, variable), FUNC (call, also a
 *                          parameterless function), VALMEM (built-in member),
 *                          EXTKW (extension method)
 *     type                 result type of the item (an operator: its result,
 *                          a call: return type, a comparison: Boolean)
 *     impl_int_conversion  INT2FLOAT the value after this item; set on the
 *                          LAST item of an Int operand whose partner (or
 *                          parameter) is Double; the item keeps type Int
 *     uminus               TYPE_MINUS used as unary minus
 *
 * Why codegen needs all of this (Specifikace IFJ26, section 7):
 *   - ADD/SUB/MUL/LT/GT/EQ need both operands of the same type -> conversions
 *   - IDIV (Int) and DIV (Double) are different instructions   -> item type
 *   - String + String is CONCAT, not ADD                         -> item type
 *   - there is no negation instruction: -x is 0 - x or 0.0 - x   -> uminus+type
 *   - a call needs to know where its arguments end              -> FUNC/EXTKW
 *
 * Symtable (src/symtable/symtable.h, mocked in mock_symtable.c):
 *   - expression.c only READS it; adding symbols is the caller's job
 *   - variables and functions: find_global(symtable, name) (all scopes)
 *   - extension methods: find_global(symtable, key) with
 *     ext_method_key(key, size, receiver_type, name), e.g. "Int.twice"
 *   - func_info_t: parameterless / param_list_count / param_list_sizes
 *     (PARAMLISTS), receiver_type (EXTKW), VAL_ANY parameters (print, toStr)
 *
 * Error codes (Specifikace, section 6 / error.h):
 *   3 SEM_ERR_UNDEF  calling a variable (undefined names: see below)
 *   5 SEM_ERR_ARGS   wrong number / type of arguments, wrong number of
 *                    argument lists (PARAMLISTS)
 *   6 SEM_ERR_COMP   type mismatch of operands
 *
 * Assumptions that the spec does not state word for word (marked ASSUMED;
 * change them if the team decides otherwise):
 *   - an Int argument for a Double parameter is widened (Int->Double is the
 *     only implicit conversion and applies wherever Double is expected);
 *     a VAL_ANY parameter takes any type without conversion
 *   - calling a variable (x(1)) is error 3: there is no such function
 *   - a function with a parameter list used without one (readInt) and a
 *     parameterless function / method called with one (answer(), x.twice())
 *     are error 5, like a wrong number of argument lists in PARAMLISTS
 *   - member receivers are not converted
 *
 * Forward references (spec 2.3, 5.9, 5.10): a failed lookup is NOT an
 * error here. Functions may be called before their definition, extension
 * methods are visible regardless of order, and a parameterless function
 * is called by its bare name. So:
 *   - an undefined name (with or without argument lists) is a FUNC item of
 *     type UNKNOWN; its arguments are emitted but not checked/converted
 *   - an undefined member - also a built-in member name on a receiver type
 *     without it ("abc".toInt, x.floor on Int) or with an argument list
 *     (s.length()) - is an EXTKW item of type UNKNOWN
 *   - the parser reports error 3 at the end for names that stay undefined
 * UNKNOWN in operators (ASSUMED, permissive):
 *   - + - * / and unary minus give UNKNOWN; < <= > >= == != && || ! give
 *     Boolean; no conversion flag is set next to an UNKNOWN operand
 *   - still error 6: arithmetic / ordering with a Boolean or Unit operand,
 *     && / || with a known non-Boolean operand
 *   - a known function / method accepts an UNKNOWN argument (the count and
 *     the other arguments are still checked)
 *   - toString of an UNKNOWN receiver is VALMEM String, any other member
 *     of it is EXTKW UNKNOWN
 *
 * Not covered: ALGEBDT, LISTS, INTERPOLATEDS, LAMBDAS (not implemented).
 * CONTROL needs no new expression syntax: the tests check that expressions
 * end at else / to / until / by / do and report their type (the caller
 * checks that range bounds are Int and conditions Boolean).
 *
 * Tags: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW PARAMLISTS, e.g.
 *     make test-semantic EXCLUDE="EXTKW PARAMLISTS"
 *     make test-semantic CASE=conversion
 */

#include "expr_test_common.h"

/* OK(name, symbols, (input...), (expected postfix...), expr_type) */
#define OK(name, syms, input, expected, type)                                  \
  OK_UNTIL(name, syms, LF, input, expected, type)

/* OK_UNTIL(name, symbols, follow token, (input...), (expected...), type) */
#define OK_UNTIL(name, syms, follow, input, expected, type)                    \
  START_TEST(name) {                                                           \
    syms;                                                                      \
    PUSH(UNPAREN input, follow, SENTINEL);                                     \
    parse_ok_until(follow);                                                    \
    exp_item_t exp_[] = {UNPAREN expected};                                    \
    check_items(exp_, sizeof exp_ / sizeof exp_[0], true);                     \
    check_type(type);                                                          \
  }                                                                            \
  END_TEST

/* ERR(name, symbols, (input...)); the exit code is given at registration */
#define ERR(name, syms, input)                                                 \
  START_TEST(name) {                                                           \
    syms;                                                                      \
    PUSH(UNPAREN input, LF, SENTINEL);                                         \
    parse_expect_exit();                                                       \
  }                                                                            \
  END_TEST

/* ================================================================== */
/* base: terms (types come from literals and from the symtable)        */
/* ================================================================== */

OK(term_int, NOSYMS, (N(42)), (I(42)), VAL_INT)
OK(term_double, NOSYMS, (D(1.5)), (DB(1.5)), VAL_DOUBLE)
OK(term_string, NOSYMS, (S("abc")), (ST("abc")), VAL_STRING)
/* () is the Unit literal; it appears in the postfix as one TYPE_UNIT item */
OK(term_unit, NOSYMS, (LP, RP), (E_UNIT), VAL_UNIT)
OK(term_var_int, V("x", VAL_INT), (ID("x")), (VAR("x", VAL_INT)), VAL_INT)
OK(term_var_double, V("x", VAL_DOUBLE), (ID("x")), (VAR("x", VAL_DOUBLE)),
   VAL_DOUBLE)
OK(term_var_string, V("s", VAL_STRING), (ID("s")), (VAR("s", VAL_STRING)),
   VAL_STRING)
OK(term_var_unit, V("u", VAL_UNIT), (ID("u")), (VAR("u", VAL_UNIT)), VAL_UNIT)
/* variable from an enclosing block: needs find_global, not find_local */
OK(term_var_outer_scope, V_OUTER("x", VAL_DOUBLE), (ID("x")),
   (VAR("x", VAL_DOUBLE)), VAL_DOUBLE)
/* shadowing: the innermost definition decides the type */
OK(term_var_shadowed, (V_OUTER("x", VAL_STRING), V("x", VAL_INT)), (ID("x")),
   (VAR("x", VAL_INT)), VAL_INT)
OK(term_paren_var, V("x", VAL_INT), (LP, LP, ID("x"), RP, RP),
   (VAR("x", VAL_INT)), VAL_INT)

/* ================================================================== */
/* base: arithmetic without conversions                                */
/* ================================================================== */

OK(arith_int_add, NOSYMS, (N(1), ADD, N(2)), (I(1), I(2), OP(PLUS, VAL_INT)),
   VAL_INT)
OK(arith_int_sub, NOSYMS, (N(1), SUB, N(2)), (I(1), I(2), OP(MINUS, VAL_INT)),
   VAL_INT)
OK(arith_double_mul, NOSYMS, (D(1.5), MUL, D(2.5)),
   (DB(1.5), DB(2.5), OP(MUL, VAL_DOUBLE)), VAL_DOUBLE)
/* Int / Int is integer division (IDIV), result Int */
OK(arith_int_div, NOSYMS, (N(7), DIV, N(2)), (I(7), I(2), OP(DIV, VAL_INT)),
   VAL_INT)
/* division by zero is a run-time error, not a compile-time one */
OK(arith_int_div_zero, NOSYMS, (N(1), DIV, N(0)),
   (I(1), I(0), OP(DIV, VAL_INT)), VAL_INT)
/* Double / Double is DIV, result Double */
OK(arith_double_div, NOSYMS, (D(7.0), DIV, D(2.0)),
   (DB(7.0), DB(2.0), OP(DIV, VAL_DOUBLE)), VAL_DOUBLE)
/* String + String is concatenation (CONCAT), result String */
OK(arith_concat, NOSYMS, (S("a"), ADD, S("b")),
   (ST("a"), ST("b"), OP(PLUS, VAL_STRING)), VAL_STRING)
OK(arith_concat_vars, (V("a", VAL_STRING), V("b", VAL_STRING)),
   (ID("a"), ADD, ID("b"), ADD, S("!")),
   (VAR("a", VAL_STRING), VAR("b", VAL_STRING), OP(PLUS, VAL_STRING), ST("!"),
    OP(PLUS, VAL_STRING)),
   VAL_STRING)
OK(arith_int_vars, (V("x", VAL_INT), V("y", VAL_INT)),
   (ID("x"), SUB, ID("y"), MUL, N(3)),
   (VAR("x", VAL_INT), VAR("y", VAL_INT), I(3), OP(MUL, VAL_INT),
    OP(MINUS, VAL_INT)),
   VAL_INT)
/* the type of every inner operator is its own: (1 + 2) * 3 */
OK(arith_inner_types, NOSYMS, (LP, N(1), ADD, N(2), RP, MUL, N(3)),
   (I(1), I(2), OP(PLUS, VAL_INT), I(3), OP(MUL, VAL_INT)), VAL_INT)

/* ================================================================== */
/* base: implicit Int -> Double conversion                             */
/*   the flag is on the LAST item of the Int operand; the item keeps   */
/*   its own type (Int), the operator gets Double                      */
/* ================================================================== */

/* 1 + 2.5  ->  1^D 2.5 + */
OK(conv_left_literal, NOSYMS, (N(1), ADD, D(2.5)),
   (cv(I(1)), DB(2.5), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
/* 2.5 + 1  ->  2.5 1^D + */
OK(conv_right_literal, NOSYMS, (D(2.5), ADD, N(1)),
   (DB(2.5), cv(I(1)), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
OK(conv_sub, NOSYMS, (D(2.5), SUB, N(1)),
   (DB(2.5), cv(I(1)), OP(MINUS, VAL_DOUBLE)), VAL_DOUBLE)
OK(conv_mul, NOSYMS, (N(2), MUL, D(2.5)),
   (cv(I(2)), DB(2.5), OP(MUL, VAL_DOUBLE)), VAL_DOUBLE)
/* Int / Double is DIV (Double) */
OK(conv_div, NOSYMS, (N(1), DIV, D(0.5)),
   (cv(I(1)), DB(0.5), OP(DIV, VAL_DOUBLE)), VAL_DOUBLE)
/* types of variables come from the symtable */
OK(conv_vars, (V("i", VAL_INT), V("d", VAL_DOUBLE)), (ID("i"), MUL, ID("d")),
   (cv(VAR("i", VAL_INT)), VAR("d", VAL_DOUBLE), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* parentheses add no item: (1) + 2.5  ->  1^D 2.5 + */
OK(conv_parenthesized_literal, NOSYMS, (LP, N(1), RP, ADD, D(2.5)),
   (cv(I(1)), DB(2.5), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
/* (1 + 2) * 2.5  ->  1 2 +^D 2.5 *   (whole Int subexpression converted) */
OK(conv_subexpression, NOSYMS, (LP, N(1), ADD, N(2), RP, MUL, D(2.5)),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), DB(2.5), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 1.5 * (2 + 3)  ->  1.5 2 3 +^D *   (Int subexpression on the right) */
OK(conv_right_subexpression, NOSYMS, (D(1.5), MUL, LP, N(2), ADD, N(3), RP),
   (DB(1.5), I(2), I(3), cv(OP(PLUS, VAL_INT)), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 2 * (3 + 1.5)  ->  2^D 3^D 1.5 + *   (left operand is a single item,
 * right operand is three items) */
OK(conv_left_term_right_subexpression, NOSYMS,
   (N(2), MUL, LP, N(3), ADD, D(1.5), RP),
   (cv(I(2)), cv(I(3)), DB(1.5), OP(PLUS, VAL_DOUBLE), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* (1 + 2) * (3 + 0.5)  ->  1 2 +^D 3^D 0.5 + * */
OK(conv_both_subexpressions, NOSYMS,
   (LP, N(1), ADD, N(2), RP, MUL, LP, N(3), ADD, D(0.5), RP),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), cv(I(3)), DB(0.5),
    OP(PLUS, VAL_DOUBLE), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 1 + 2 + 2.5  ->  1 2 +^D 2.5 +   (left assoc: Int sum first) */
OK(conv_after_int_sum, NOSYMS, (N(1), ADD, N(2), ADD, D(2.5)),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 2.5 + 1 + 2  ->  2.5 1^D + 2^D +   (every Int is converted) */
OK(conv_chain, NOSYMS, (D(2.5), ADD, N(1), ADD, N(2)),
   (DB(2.5), cv(I(1)), OP(PLUS, VAL_DOUBLE), cv(I(2)), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 5 / 5 / 0.2  ->  5 5 /^D 0.2 /   (first IDIV = 1, then DIV = 5.0) */
OK(conv_int_div_then_double_div, NOSYMS, (N(5), DIV, N(5), DIV, D(0.2)),
   (I(5), I(5), cv(OP(DIV, VAL_INT)), DB(0.2), OP(DIV, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 0.2 / 5 / 5  ->  0.2 5^D / 5^D /   (both DIV) */
OK(conv_double_div_chain, NOSYMS, (D(0.2), DIV, N(5), DIV, N(5)),
   (DB(0.2), cv(I(5)), OP(DIV, VAL_DOUBLE), cv(I(5)), OP(DIV, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 1 + 2 * 2.5  ->  1^D 2^D 2.5 * +  (Int operands converted in place) */
OK(conv_precedence, NOSYMS, (N(1), ADD, N(2), MUL, D(2.5)),
   (cv(I(1)), cv(I(2)), DB(2.5), OP(MUL, VAL_DOUBLE), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* x * 2 + y * 0.5  ->  x 2 *^D y^D 0.5 * + */
OK(conv_two_products, (V("x", VAL_INT), V("y", VAL_INT)),
   (ID("x"), MUL, N(2), ADD, ID("y"), MUL, D(0.5)),
   (VAR("x", VAL_INT), I(2), cv(OP(MUL, VAL_INT)), cv(VAR("y", VAL_INT)),
    DB(0.5), OP(MUL, VAL_DOUBLE), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* -1 + 2.5  ->  1 -u^D 2.5 +   (last item of the Int operand is the -u) */
OK(conv_uminus_operand, NOSYMS, (NEG, N(1), ADD, D(2.5)),
   (I(1), cv(UMINUS_(VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
/* relational operators on Int and Double compare as Double */
OK(conv_lt, NOSYMS, (N(1), LT, D(2.5)),
   (cv(I(1)), DB(2.5), OP(LT, VAL_BOOLEAN)), VAL_BOOLEAN)
OK(conv_ge, NOSYMS, (D(2.5), GE, N(1)),
   (DB(2.5), cv(I(1)), OP(GEQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* 1 + 2 < 2.5  ->  1 2 +^D 2.5 < */
OK(conv_lt_of_sum, NOSYMS, (N(1), ADD, N(2), LT, D(2.5)),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), DB(2.5), OP(LT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* EQ needs the same type: 2.5 == 1  ->  2.5 1^D == */
OK(conv_eq, NOSYMS, (D(2.5), EQ, N(1)),
   (DB(2.5), cv(I(1)), OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
OK(conv_ne, (V("i", VAL_INT), V("d", VAL_DOUBLE)), (ID("i"), NE, ID("d")),
   (cv(VAR("i", VAL_INT)), VAR("d", VAL_DOUBLE), OP(NEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* no conversion when both are Int */
OK(conv_none_int_eq, NOSYMS, (N(1), EQ, N(2)),
   (I(1), I(2), OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)

/* ================================================================== */
/* base: unary minus (only numbers, keeps the type)                    */
/* ================================================================== */

OK(uminus_int, V("x", VAL_INT), (NEG, ID("x")),
   (VAR("x", VAL_INT), UMINUS_(VAL_INT)), VAL_INT)
OK(uminus_double, NOSYMS, (NEG, D(2.5)), (DB(2.5), UMINUS_(VAL_DOUBLE)),
   VAL_DOUBLE)
OK(uminus_twice, NOSYMS, (NEG, NEG, N(2)),
   (I(2), UMINUS_(VAL_INT), UMINUS_(VAL_INT)), VAL_INT)
/* 1 - -2: the first '-' is binary, the second unary */
OK(uminus_after_binary, NOSYMS, (N(1), SUB, NEG, N(2)),
   (I(1), I(2), UMINUS_(VAL_INT), OP(MINUS, VAL_INT)), VAL_INT)
/* -(1.5 + 2)  ->  1.5 2^D + -u */
OK(uminus_of_subexpression, NOSYMS, (NEG, LP, D(1.5), ADD, N(2), RP),
   (DB(1.5), cv(I(2)), OP(PLUS, VAL_DOUBLE), UMINUS_(VAL_DOUBLE)), VAL_DOUBLE)
/* 2.5 * -x  ->  2.5 x -u^D * */
OK(uminus_converted_right, V("x", VAL_INT), (D(2.5), MUL, NEG, ID("x")),
   (DB(2.5), VAR("x", VAL_INT), cv(UMINUS_(VAL_INT)), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)

/* ================================================================== */
/* base: relational operators                                          */
/* ================================================================== */

OK(rel_int_lt, NOSYMS, (N(1), LT, N(2)), (I(1), I(2), OP(LT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
OK(rel_le, NOSYMS, (N(1), LE, N(2)), (I(1), I(2), OP(LEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
OK(rel_gt_doubles, NOSYMS, (D(1.5), GT, D(2.5)),
   (DB(1.5), DB(2.5), OP(GT, VAL_BOOLEAN)), VAL_BOOLEAN)
/* strings compare lexicographically */
OK(rel_strings_lt, NOSYMS, (S("a"), LT, S("b")),
   (ST("a"), ST("b"), OP(LT, VAL_BOOLEAN)), VAL_BOOLEAN)
OK(rel_strings_ge, (V("a", VAL_STRING), V("b", VAL_STRING)),
   (ID("a"), GE, ID("b")),
   (VAR("a", VAL_STRING), VAR("b", VAL_STRING), OP(GEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
OK(rel_strings_eq, NOSYMS, (S("a"), EQ, S("b")),
   (ST("a"), ST("b"), OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* == and != work on any two values of the same type, Unit included */
OK(rel_unit_eq, V("u", VAL_UNIT), (ID("u"), EQ, LP, RP),
   (VAR("u", VAL_UNIT), E_UNIT, OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
OK(rel_unit_ne, NOSYMS, (LP, RP, NE, LP, RP),
   (E_UNIT, E_UNIT, OP(NEQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* arithmetic operand types stay visible on the inner operators */
OK(rel_of_arith, (V("x", VAL_INT)), (ID("x"), ADD, N(1), LT, N(10)),
   (VAR("x", VAL_INT), I(1), OP(PLUS, VAL_INT), I(10), OP(LT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
OK(rel_concat_eq, V("s", VAL_STRING), (ID("s"), ADD, S("x"), NE, S("ax")),
   (VAR("s", VAL_STRING), ST("x"), OP(PLUS, VAL_STRING), ST("ax"),
    OP(NEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)

/* ================================================================== */
/* base: function call as the whole expression (term arguments)       */
/* ================================================================== */

/* readInt()  ->  readInt() */
OK(call_no_args, BUILTINS, (ID("readInt"), LP, RP),
   (CALL("readInt", VAL_INT)), VAL_INT)
OK(call_read_line, BUILTINS, (ID("readLine"), LP, RP),
   (CALL("readLine", VAL_STRING)), VAL_STRING)
OK(call_read_double, BUILTINS, (ID("readDouble"), LP, RP),
   (CALL("readDouble", VAL_DOUBLE)), VAL_DOUBLE)
/* arguments come before the call, left to right */
OK(call_term_args,
   (F("f", VAL_STRING, 2, VAL_INT, VAL_INT), V("x", VAL_INT)),
   (ID("f"), LP, N(1), COMMA, ID("x"), RP),
   (I(1), VAR("x", VAL_INT), CALL("f", VAL_STRING)), VAL_STRING)
OK(call_builtin_substr, BUILTINS,
   (ID("subStr"), LP, S("abc"), COMMA, N(0), COMMA, N(2), RP),
   (ST("abc"), I(0), I(2), CALL("subStr", VAL_STRING)), VAL_STRING)
OK(call_builtin_ord, BUILTINS, (ID("ord"), LP, S("a"), COMMA, N(0), RP),
   (ST("a"), I(0), CALL("ord", VAL_INT)), VAL_INT)
OK(call_builtin_chr, BUILTINS, (ID("chr"), LP, N(65), RP),
   (I(65), CALL("chr", VAL_STRING)), VAL_STRING)
OK(call_builtin_strlength_var, (BUILTINS, V("s", VAL_STRING)),
   (ID("strLength"), LP, ID("s"), RP),
   (VAR("s", VAL_STRING), CALL("strLength", VAL_INT)), VAL_INT)
OK(call_builtin_toint, BUILTINS, (ID("toInt"), LP, D(2.5), RP),
   (DB(2.5), CALL("toInt", VAL_INT)), VAL_INT)
OK(call_returns_unit, F("g", VAL_UNIT, 0), (ID("g"), LP, RP),
   (CALL("g", VAL_UNIT)), VAL_UNIT)
OK(call_unit_param, F("g", VAL_UNIT, 1, VAL_UNIT), (ID("g"), LP, LP, RP, RP),
   (E_UNIT, CALL("g", VAL_UNIT)), VAL_UNIT)
/* ASSUMED: Int argument for a Double parameter is widened */
OK(call_arg_int_to_double, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), RP), (cv(I(1)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
OK(call_arg_var_int_to_double, (F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
                                V("x", VAL_INT)),
   (ID("f"), LP, ID("x"), RP), (cv(VAR("x", VAL_INT)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* only the second argument is converted: f(1, 2) with f(Int, Double) */
OK(call_second_arg_converted, F("f", VAL_INT, 2, VAL_INT, VAL_DOUBLE),
   (ID("f"), LP, N(1), COMMA, N(2), RP),
   (I(1), cv(I(2)), CALL("f", VAL_INT)), VAL_INT)
OK(call_builtin_toint_of_int, BUILTINS, (ID("toInt"), LP, N(2), RP),
   (cv(I(2)), CALL("toInt", VAL_INT)), VAL_INT)
/* Any parameters (print, toStr) take every type without conversion */
OK(call_print_string, BUILTINS, (ID("print"), LP, S("hi"), RP),
   (ST("hi"), CALL("print", VAL_UNIT)), VAL_UNIT)
OK(call_print_unit, BUILTINS, (ID("print"), LP, LP, RP, RP),
   (E_UNIT, CALL("print", VAL_UNIT)), VAL_UNIT)
OK(call_tostr_int, BUILTINS, (ID("toStr"), LP, N(1), RP),
   (I(1), CALL("toStr", VAL_STRING)), VAL_STRING)
OK(call_tostr_double_var, (BUILTINS, V("d", VAL_DOUBLE)),
   (ID("toStr"), LP, ID("d"), RP),
   (VAR("d", VAL_DOUBLE), CALL("toStr", VAL_STRING)), VAL_STRING)
/* parenthesised call */
OK(call_in_parens, BUILTINS, (LP, ID("readInt"), LP, RP, RP),
   (CALL("readInt", VAL_INT)), VAL_INT)
/* an argument variable from an enclosing block */
OK(call_arg_from_outer_scope, (V_OUTER("n", VAL_INT),
                                      F("g", VAL_STRING, 1, VAL_INT)),
   (ID("g"), LP, ID("n"), RP), (VAR("n", VAL_INT), CALL("g", VAL_STRING)),
   VAL_STRING)

/* ================================================================== */
/* FUNEXP: calls inside expressions, expression arguments             */
/* ================================================================== */

/* 2 * f(3)  ->  2 3 f() * */
OK(funexp_call_operand, F("f", VAL_INT, 1, VAL_INT),
   (N(2), MUL, ID("f"), LP, N(3), RP),
   (I(2), I(3), CALL("f", VAL_INT), OP(MUL, VAL_INT)), VAL_INT)
/* f(1 + 2, 3)  ->  1 2 + 3 f() */
OK(funexp_expr_arg, F("f", VAL_INT, 2, VAL_INT, VAL_INT),
   (ID("f"), LP, N(1), ADD, N(2), COMMA, N(3), RP),
   (I(1), I(2), OP(PLUS, VAL_INT), I(3), CALL("f", VAL_INT)), VAL_INT)
/* f(g(1))  ->  1 g() f() */
OK(funexp_nested, (F("f", VAL_STRING, 1, VAL_INT), F("g", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("g"), LP, N(1), RP, RP),
   (I(1), CALL("g", VAL_INT), CALL("f", VAL_STRING)), VAL_STRING)
/* strLength("ab") + 1 */
OK(funexp_builtin_plus, BUILTINS,
   (ID("strLength"), LP, S("ab"), RP, ADD, N(1)),
   (ST("ab"), CALL("strLength", VAL_INT), I(1), OP(PLUS, VAL_INT)), VAL_INT)
/* f(1) + 2.5  ->  1 f()^D 2.5 +   (Int result of the call converted) */
OK(funexp_call_converted, F("f", VAL_INT, 1, VAL_INT),
   (ID("f"), LP, N(1), RP, ADD, D(2.5)),
   (I(1), cv(CALL("f", VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
/* f(1) * g(2) with f: Int, g: Double  ->  1 f()^D 2 g() * */
OK(funexp_two_calls_converted,
   (F("f", VAL_INT, 1, VAL_INT), F("g", VAL_DOUBLE, 1, VAL_INT)),
   (ID("f"), LP, N(1), RP, MUL, ID("g"), LP, N(2), RP),
   (I(1), cv(CALL("f", VAL_INT)), I(2), CALL("g", VAL_DOUBLE),
    OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* toInt(2.5) / 2 is an integer division */
OK(funexp_toint_div, BUILTINS, (ID("toInt"), LP, D(2.5), RP, DIV, N(2)),
   (DB(2.5), CALL("toInt", VAL_INT), I(2), OP(DIV, VAL_INT)), VAL_INT)
/* the Int argument expression is converted as a whole: f(1 + 2) */
OK(funexp_arg_expr_converted, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), ADD, N(2), RP),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* the argument is Double already: f(1 + 2.5)  ->  1^D 2.5 + f() */
OK(funexp_arg_double_expr, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), ADD, D(2.5), RP),
   (cv(I(1)), DB(2.5), OP(PLUS, VAL_DOUBLE), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(g()) with f(Double), g(): Int  ->  g()^D f() */
OK(funexp_call_arg_converted,
   (F("f", VAL_DOUBLE, 1, VAL_DOUBLE), F("g", VAL_INT, 0)),
   (ID("f"), LP, ID("g"), LP, RP, RP),
   (cv(CALL("g", VAL_INT)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* a variable and a call in one expression: x + f(x) */
OK(funexp_var_and_call, (V("x", VAL_INT), F("f", VAL_INT, 1, VAL_INT)),
   (ID("x"), ADD, ID("f"), LP, ID("x"), RP),
   (VAR("x", VAL_INT), VAR("x", VAL_INT), CALL("f", VAL_INT),
    OP(PLUS, VAL_INT)),
   VAL_INT)
/* -f(1)  ->  1 f() -u */
OK(funexp_neg_call, F("f", VAL_DOUBLE, 1, VAL_INT),
   (NEG, ID("f"), LP, N(1), RP),
   (I(1), CALL("f", VAL_DOUBLE), UMINUS_(VAL_DOUBLE)), VAL_DOUBLE)
/* readInt() < 10 */
OK(funexp_call_compare, BUILTINS, (ID("readInt"), LP, RP, LT, N(10)),
   (CALL("readInt", VAL_INT), I(10), OP(LT, VAL_BOOLEAN)), VAL_BOOLEAN)
/* g() == ()   (Unit values compare) */
OK(funexp_unit_call_eq, F("g", VAL_UNIT, 0), (ID("g"), LP, RP, EQ, LP, RP),
   (CALL("g", VAL_UNIT), E_UNIT, OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* toStr(1 + 2.5)  ->  1^D 2.5 + toStr()   (Any: no conversion of the arg) */
OK(funexp_tostr_expr, BUILTINS, (ID("toStr"), LP, N(1), ADD, D(2.5), RP),
   (cv(I(1)), DB(2.5), OP(PLUS, VAL_DOUBLE), CALL("toStr", VAL_STRING)),
   VAL_STRING)
/* print(toStr(result + strLength(subStr("abcd", 1, 3))))  (spec example) */
OK(funexp_spec_example, (BUILTINS, V("result", VAL_INT)),
   (ID("print"), LP, ID("toStr"), LP, ID("result"), ADD, ID("strLength"), LP,
    ID("subStr"), LP, S("abcd"), COMMA, N(1), COMMA, N(3), RP, RP, RP, RP),
   (VAR("result", VAL_INT), ST("abcd"), I(1), I(3),
    CALL("subStr", VAL_STRING), CALL("strLength", VAL_INT), OP(PLUS, VAL_INT),
    CALL("toStr", VAL_STRING), CALL("print", VAL_UNIT)),
   VAL_UNIT)

/* ================================================================== */
/* BOOLTHEN                                                            */
/* ================================================================== */

OK(bool_true, NOSYMS, (TRUE_), (E_TRUE), VAL_BOOLEAN)
OK(bool_false, NOSYMS, (FALSE_), (E_FALSE), VAL_BOOLEAN)
OK(bool_not, NOSYMS, (NOT, FALSE_), (E_FALSE, OP(NOT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
OK(bool_var, V("b", VAL_BOOLEAN), (ID("b"), OR, FALSE_),
   (VAR("b", VAL_BOOLEAN), E_FALSE, OP(OR, VAL_BOOLEAN)), VAL_BOOLEAN)
/* x < 1 && b */
OK(bool_and_of_compare, (V("x", VAL_INT), V("b", VAL_BOOLEAN)),
   (ID("x"), LT, N(1), AND, ID("b")),
   (VAR("x", VAL_INT), I(1), OP(LT, VAL_BOOLEAN), VAR("b", VAL_BOOLEAN),
    OP(AND, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* Booleans compare with == and != */
OK(bool_ne, NOSYMS, (TRUE_, NE, FALSE_),
   (E_TRUE, E_FALSE, OP(NEQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* a < b == c < d: two Boolean comparisons compared with == */
OK(bool_eq_of_compares,
   (V("a", VAL_INT), V("b", VAL_INT), V("c", VAL_DOUBLE), V("d", VAL_DOUBLE)),
   (ID("a"), LT, ID("b"), EQ, ID("c"), LT, ID("d")),
   (VAR("a", VAL_INT), VAR("b", VAL_INT), OP(LT, VAL_BOOLEAN),
    VAR("c", VAL_DOUBLE), VAR("d", VAL_DOUBLE), OP(LT, VAL_BOOLEAN),
    OP(EQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* !(1 < 2.5) */
OK(bool_not_compare_conv, NOSYMS, (NOT, LP, N(1), LT, D(2.5), RP),
   (cv(I(1)), DB(2.5), OP(LT, VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* !b || x == 1 && y != 2.5 */
OK(bool_mixed, (V("b", VAL_BOOLEAN), V("x", VAL_INT), V("y", VAL_INT)),
   (NOT, ID("b"), OR, ID("x"), EQ, N(1), AND, ID("y"), NE, D(2.5)),
   (VAR("b", VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN), VAR("x", VAL_INT), I(1),
    OP(EQ, VAL_BOOLEAN), cv(VAR("y", VAL_INT)), DB(2.5), OP(NEQ, VAL_BOOLEAN),
    OP(AND, VAL_BOOLEAN), OP(OR, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* readBoolean() && true   (FUNEXP) */
OK(bool_read_boolean, BUILTINS, (ID("readBoolean"), LP, RP, AND, TRUE_),
   (CALL("readBoolean", VAL_BOOLEAN), E_TRUE, OP(AND, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* a Boolean argument: f(1 < 2)   (FUNEXP) */
OK(bool_call_arg, F("f", VAL_STRING, 1, VAL_BOOLEAN),
   (ID("f"), LP, N(1), LT, N(2), RP),
   (I(1), I(2), OP(LT, VAL_BOOLEAN), CALL("f", VAL_STRING)), VAL_STRING)
OK(bool_tostr, BUILTINS, (ID("toStr"), LP, TRUE_, RP),
   (E_TRUE, CALL("toStr", VAL_STRING)), VAL_STRING)

/* ================================================================== */
/* VALMEM: built-in members (receiver is the item before the member)  */
/*   toString: any -> String, toInt: Double -> Int,                   */
/*   floor: Double -> Double, length: String -> Int                   */
/* ================================================================== */

/* "abc".length  ->  "abc" .length */
OK(member_length, NOSYMS, (S("abc"), DOT, ID("length")),
   (ST("abc"), MEMBER("length", VAL_INT)), VAL_INT)
OK(member_tostring_int, V("x", VAL_INT), (ID("x"), DOT, ID("toString")),
   (VAR("x", VAL_INT), MEMBER("toString", VAL_STRING)), VAL_STRING)
OK(member_tostring_double, V("d", VAL_DOUBLE), (ID("d"), DOT, ID("toString")),
   (VAR("d", VAL_DOUBLE), MEMBER("toString", VAL_STRING)), VAL_STRING)
OK(member_tostring_unit, V("u", VAL_UNIT), (ID("u"), DOT, ID("toString")),
   (VAR("u", VAL_UNIT), MEMBER("toString", VAL_STRING)), VAL_STRING)
OK(member_toint, V("d", VAL_DOUBLE), (ID("d"), DOT, ID("toInt")),
   (VAR("d", VAL_DOUBLE), MEMBER("toInt", VAL_INT)), VAL_INT)
OK(member_floor, V("d", VAL_DOUBLE), (ID("d"), DOT, ID("floor")),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE)), VAL_DOUBLE)
/* d.floor.toInt  ->  d .floor .toInt */
OK(member_chain, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("floor"), DOT, ID("toInt")),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE),
    MEMBER("toInt", VAL_INT)),
   VAL_INT)
/* s.length.toString */
OK(member_chain_tostring, V("s", VAL_STRING),
   (ID("s"), DOT, ID("length"), DOT, ID("toString")),
   (VAR("s", VAL_STRING), MEMBER("length", VAL_INT),
    MEMBER("toString", VAL_STRING)),
   VAL_STRING)
/* (1 + 2).toString */
OK(member_of_parens, NOSYMS, (LP, N(1), ADD, N(2), RP, DOT, ID("toString")),
   (I(1), I(2), OP(PLUS, VAL_INT), MEMBER("toString", VAL_STRING)),
   VAL_STRING)
/* s.length + 1.5  ->  s .length^D 1.5 + */
OK(member_converted, V("s", VAL_STRING),
   (ID("s"), DOT, ID("length"), ADD, D(1.5)),
   (VAR("s", VAL_STRING), cv(MEMBER("length", VAL_INT)), DB(1.5),
    OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* d.floor * 2  ->  d .floor 2^D * */
OK(member_double_times_int, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("floor"), MUL, N(2)),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE), cv(I(2)),
    OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* d.toInt / 2 is an integer division */
OK(member_toint_div, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("toInt"), DIV, N(2)),
   (VAR("d", VAL_DOUBLE), MEMBER("toInt", VAL_INT), I(2), OP(DIV, VAL_INT)),
   VAL_INT)
/* member binds tighter than the operator: 1 + s.length */
OK(member_precedence, V("s", VAL_STRING),
   (N(1), ADD, ID("s"), DOT, ID("length")),
   (I(1), VAR("s", VAL_STRING), MEMBER("length", VAL_INT), OP(PLUS, VAL_INT)),
   VAL_INT)
/* -d.floor  ->  d .floor -u */
OK(member_neg, V("d", VAL_DOUBLE), (NEG, ID("d"), DOT, ID("floor")),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE), UMINUS_(VAL_DOUBLE)),
   VAL_DOUBLE)
/* readLine().length   (FUNEXP) */
OK(member_of_call, BUILTINS, (ID("readLine"), LP, RP, DOT, ID("length")),
   (CALL("readLine", VAL_STRING), MEMBER("length", VAL_INT)), VAL_INT)
/* toInt(d.floor)   (FUNEXP) */
OK(member_as_arg, (BUILTINS, V("d", VAL_DOUBLE)),
   (ID("toInt"), LP, ID("d"), DOT, ID("floor"), RP),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE),
    CALL("toInt", VAL_INT)),
   VAL_INT)
/* b.toString   (BOOLTHEN) */
OK(member_tostring_bool, V("b", VAL_BOOLEAN), (ID("b"), DOT, ID("toString")),
   (VAR("b", VAL_BOOLEAN), MEMBER("toString", VAL_STRING)), VAL_STRING)

/* ================================================================== */
/* EXTKW: extension methods                                            */
/*   extension (value: Int)                                           */
/*     def twice: Int                                                 */
/*     def foo(): String                                              */
/*     def plus(other: Int): Int                                      */
/*     def scale(k: Double): Double                                   */
/* ================================================================== */

#define EXT_INT                                                                \
  (X0(VAL_INT, "twice", VAL_INT), X(VAL_INT, "foo", VAL_STRING, 0),             \
   X(VAL_INT, "plus", VAL_INT, 1, VAL_INT),                                    \
   X(VAL_INT, "scale", VAL_DOUBLE, 1, VAL_DOUBLE), V("x", VAL_INT),             \
   V("y", VAL_INT), V("d", VAL_DOUBLE), V("s", VAL_STRING))

/* x.twice  ->  x ~twice */
OK(ext_parameterless, EXT_INT, (ID("x"), DOT, ID("twice")),
   (VAR("x", VAL_INT), EXT("twice", VAL_INT)), VAL_INT)
/* x.foo()  ->  x ~foo */
OK(ext_empty_list, EXT_INT, (ID("x"), DOT, ID("foo"), LP, RP),
   (VAR("x", VAL_INT), EXT("foo", VAL_STRING)), VAL_STRING)
/* x.plus(12)  ->  x 12 ~plus */
OK(ext_with_arg, EXT_INT, (ID("x"), DOT, ID("plus"), LP, N(12), RP),
   (VAR("x", VAL_INT), I(12), EXT("plus", VAL_INT)), VAL_INT)
/* the argument is widened, never the receiver: x.scale(2) -> x 2^D ~scale */
OK(ext_arg_converted, EXT_INT, (ID("x"), DOT, ID("scale"), LP, N(2), RP),
   (VAR("x", VAL_INT), cv(I(2)), EXT("scale", VAL_DOUBLE)), VAL_DOUBLE)
/* x.twice + 0.5  ->  x ~twice^D 0.5 + */
OK(ext_result_converted, EXT_INT,
   (ID("x"), DOT, ID("twice"), ADD, D(0.5)),
   (VAR("x", VAL_INT), cv(EXT("twice", VAL_INT)), DB(0.5),
    OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* (x + 1).twice: the receiver type is the type of the subexpression */
OK(ext_on_parens, EXT_INT, (LP, ID("x"), ADD, N(1), RP, DOT, ID("twice")),
   (VAR("x", VAL_INT), I(1), OP(PLUS, VAL_INT), EXT("twice", VAL_INT)),
   VAL_INT)
/* x.plus(1).twice */
OK(ext_chain, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, N(1), RP, DOT, ID("twice")),
   (VAR("x", VAL_INT), I(1), EXT("plus", VAL_INT), EXT("twice", VAL_INT)),
   VAL_INT)
/* x.plus(y.twice) */
OK(ext_as_arg, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, ID("y"), DOT, ID("twice"), RP),
   (VAR("x", VAL_INT), VAR("y", VAL_INT), EXT("twice", VAL_INT),
    EXT("plus", VAL_INT)),
   VAL_INT)
/* the receiver type selects the method: half on Int and on Double */
OK(ext_overload_int,
   (X0(VAL_INT, "half", VAL_INT), X0(VAL_DOUBLE, "half", VAL_DOUBLE),
    V("x", VAL_INT)),
   (ID("x"), DOT, ID("half")), (VAR("x", VAL_INT), EXT("half", VAL_INT)),
   VAL_INT)
OK(ext_overload_double,
   (X0(VAL_INT, "half", VAL_INT), X0(VAL_DOUBLE, "half", VAL_DOUBLE),
    V("d", VAL_DOUBLE)),
   (ID("d"), DOT, ID("half")), (VAR("d", VAL_DOUBLE), EXT("half", VAL_DOUBLE)),
   VAL_DOUBLE)
/* a method on String */
OK(ext_on_string,
   (X(VAL_STRING, "pad", VAL_STRING, 2, VAL_INT, VAL_STRING),
    V("s", VAL_STRING)),
   (ID("s"), DOT, ID("pad"), LP, N(1), COMMA, S("-"), RP),
   (VAR("s", VAL_STRING), I(1), ST("-"), EXT("pad", VAL_STRING)), VAL_STRING)
/* an extension method may use the name of a built-in member on a type that
 * does not have that member: Int.length */
OK(ext_named_like_member, (X0(VAL_INT, "length", VAL_STRING), V("x", VAL_INT)),
   (ID("x"), DOT, ID("length")),
   (VAR("x", VAL_INT), EXT("length", VAL_STRING)), VAL_STRING)
/* x.plus(y * 2)   (FUNEXP: expression argument) */
OK(ext_expr_arg, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, ID("y"), MUL, N(2), RP),
   (VAR("x", VAL_INT), VAR("y", VAL_INT), I(2), OP(MUL, VAL_INT),
    EXT("plus", VAL_INT)),
   VAL_INT)
/* readInt().twice   (FUNEXP) */
OK(ext_on_call, (BUILTINS, X0(VAL_INT, "twice", VAL_INT)),
   (ID("readInt"), LP, RP, DOT, ID("twice")),
   (CALL("readInt", VAL_INT), EXT("twice", VAL_INT)), VAL_INT)
/* s.length.twice   (VALMEM: Int result of a member is the receiver) */
OK(ext_on_member, EXT_INT, (ID("s"), DOT, ID("length"), DOT, ID("twice")),
   (VAR("s", VAL_STRING), MEMBER("length", VAL_INT), EXT("twice", VAL_INT)),
   VAL_INT)
/* x.twice.toString   (VALMEM) */
OK(member_on_ext, EXT_INT, (ID("x"), DOT, ID("twice"), DOT, ID("toString")),
   (VAR("x", VAL_INT), EXT("twice", VAL_INT), MEMBER("toString", VAL_STRING)),
   VAL_STRING)

/* ================================================================== */
/* PARAMLISTS                                                          */
/*   def answer: Int = 42                                             */
/*   def add(a: Int)(b: Int)(c: Int): Int                             */
/*   def offset()(value: Int): Int                                    */
/*   def mix(a: Double)(b: Int): Double                               */
/* ================================================================== */

#define PL_SYMS                                                                \
  (F0("answer", VAL_INT),                                                      \
   FL("add", VAL_INT, 3, 1, 1, 1, VAL_INT, VAL_INT, VAL_INT),                   \
   FL("offset", VAL_INT, 2, 0, 1, VAL_INT),                                    \
   FL("mix", VAL_DOUBLE, 2, 1, 1, VAL_DOUBLE, VAL_INT), V("x", VAL_INT),        \
   V("y", VAL_INT))

/* answer  ->  answer() */
OK(pl_parameterless, PL_SYMS, (ID("answer")), (CALL("answer", VAL_INT)),
   VAL_INT)
/* answer * 0.5  ->  answer()^D 0.5 * */
OK(pl_parameterless_converted, PL_SYMS, (ID("answer"), MUL, D(0.5)),
   (cv(CALL("answer", VAL_INT)), DB(0.5), OP(MUL, VAL_DOUBLE)), VAL_DOUBLE)
/* add(x)(y)(1)  ->  x y 1 add() */
OK(pl_three_lists, PL_SYMS,
   (ID("add"), LP, ID("x"), RP, LP, ID("y"), RP, LP, N(1), RP),
   (VAR("x", VAL_INT), VAR("y", VAL_INT), I(1), CALL("add", VAL_INT)),
   VAL_INT)
/* offset()(x)  ->  x offset() */
OK(pl_empty_first_list, PL_SYMS, (ID("offset"), LP, RP, LP, ID("x"), RP),
   (VAR("x", VAL_INT), CALL("offset", VAL_INT)), VAL_INT)
/* f()()  ->  f() */
OK(pl_two_empty_lists, FL("f", VAL_UNIT, 2, 0, 0), (ID("f"), LP, RP, LP, RP),
   (CALL("f", VAL_UNIT)), VAL_UNIT)
/* each list is checked against its own parameters:
 * mix(1)(2)  ->  1^D 2 mix() */
OK(pl_conversion_per_list, PL_SYMS,
   (ID("mix"), LP, N(1), RP, LP, N(2), RP),
   (cv(I(1)), I(2), CALL("mix", VAL_DOUBLE)), VAL_DOUBLE)
/* f(1, 2)(3)  ->  1 2 3 f() */
OK(pl_two_args_then_one,
   FL("f", VAL_STRING, 2, 2, 1, VAL_INT, VAL_STRING, VAL_INT),
   (ID("f"), LP, N(1), COMMA, S("a"), RP, LP, N(3), RP),
   (I(1), ST("a"), I(3), CALL("f", VAL_STRING)), VAL_STRING)
/* f(answer): a parameterless function is allowed as an argument even
 * without FUNEXP */
OK(pl_parameterless_as_arg, (PL_SYMS, F("f", VAL_STRING, 1, VAL_INT)),
   (ID("f"), LP, ID("answer"), RP),
   (CALL("answer", VAL_INT), CALL("f", VAL_STRING)), VAL_STRING)
/* answer + add(1)(2)(3)   (FUNEXP) */
OK(pl_in_arith, PL_SYMS,
   (ID("answer"), ADD, ID("add"), LP, N(1), RP, LP, N(2), RP, LP, N(3), RP),
   (CALL("answer", VAL_INT), I(1), I(2), I(3), CALL("add", VAL_INT),
    OP(PLUS, VAL_INT)),
   VAL_INT)
/* x.between(1)(10)   (EXTKW) */
OK(pl_ext_lists,
   (XL(VAL_INT, "between", VAL_BOOLEAN, 2, 1, 1, VAL_INT, VAL_INT),
    V("x", VAL_INT)),
   (ID("x"), DOT, ID("between"), LP, N(1), RP, LP, N(10), RP),
   (VAR("x", VAL_INT), I(1), I(10), EXT("between", VAL_BOOLEAN)), VAL_BOOLEAN)

/* ================================================================== */
/* implicit Int->Double conversion of ARGUMENTS                        */
/*   The flag goes on the LAST item of every Int argument whose        */
/*   parameter is Double. An argument may span several postfix items  */
/*   (1 2 +, y ~twice, s .length), so its position cannot be computed */
/*   as "one item per argument".                                       */
/* ================================================================== */

/* --- base: term arguments ----------------------------------------- */

/* f(1, 2) with f(Double, Double)  ->  1^D 2^D f() */
OK(conv_arg_both_converted, F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE),
   (ID("f"), LP, N(1), COMMA, N(2), RP),
   (cv(I(1)), cv(I(2)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* f(1, 2) with f(Double, Int)  ->  1^D 2 f() */
OK(conv_arg_first_only, F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_INT),
   (ID("f"), LP, N(1), COMMA, N(2), RP),
   (cv(I(1)), I(2), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* f(1, "a", 2) with f(Double, String, Double)  ->  1^D "a" 2^D f() */
OK(conv_arg_around_string,
   F("f", VAL_UNIT, 3, VAL_DOUBLE, VAL_STRING, VAL_DOUBLE),
   (ID("f"), LP, N(1), COMMA, S("a"), COMMA, N(2), RP),
   (cv(I(1)), ST("a"), cv(I(2)), CALL("f", VAL_UNIT)), VAL_UNIT)
/* a Double argument for a Double parameter is not touched: f(2.5) */
OK(conv_arg_double_untouched, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, D(2.5), RP), (DB(2.5), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* f(d, x) with f(Double, Double), d: Double, x: Int  ->  d x^D f() */
OK(conv_arg_vars_mixed,
   (F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE), V("d", VAL_DOUBLE),
    V("x", VAL_INT)),
   (ID("f"), LP, ID("d"), COMMA, ID("x"), RP),
   (VAR("d", VAL_DOUBLE), cv(VAR("x", VAL_INT)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f((1))  ->  1^D f()   (parentheses produce no item) */
OK(conv_arg_parenthesized, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, LP, N(1), RP, RP), (cv(I(1)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* the converted call result keeps its own flag: f(1) + 2.5 with
 * f(Double): Int  ->  1^D f()^D 2.5 + */
OK(conv_arg_and_result, F("f", VAL_INT, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), RP, ADD, D(2.5)),
   (cv(I(1)), cv(CALL("f", VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* the call item itself is never flagged by its own argument: f(1) + 1 with
 * f(Double): Int  ->  1^D f() 1 + */
OK(conv_arg_call_not_flagged, F("f", VAL_INT, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), RP, ADD, N(1)),
   (cv(I(1)), CALL("f", VAL_INT), I(1), OP(PLUS, VAL_INT)), VAL_INT)

/* --- FUNEXP: expression arguments (several items each) ------------ */

/* f(1 + 2, 3) with f(Double, Int)  ->  1 2 +^D 3 f() */
OK(conv_arg_expr_first, F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_INT),
   (ID("f"), LP, N(1), ADD, N(2), COMMA, N(3), RP),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), I(3), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(1 + 2, 3) with f(Int, Double)  ->  1 2 + 3^D f() */
OK(conv_arg_term_after_expr, F("f", VAL_DOUBLE, 2, VAL_INT, VAL_DOUBLE),
   (ID("f"), LP, N(1), ADD, N(2), COMMA, N(3), RP),
   (I(1), I(2), OP(PLUS, VAL_INT), cv(I(3)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(1, 2 + 3) with f(Int, Double)  ->  1 2 3 +^D f() */
OK(conv_arg_expr_second, F("f", VAL_DOUBLE, 2, VAL_INT, VAL_DOUBLE),
   (ID("f"), LP, N(1), COMMA, N(2), ADD, N(3), RP),
   (I(1), I(2), I(3), cv(OP(PLUS, VAL_INT)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(1 + 2, x * 3) with f(Double, Double)  ->  1 2 +^D x 3 *^D f() */
OK(conv_arg_expr_both,
   (F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE), V("x", VAL_INT)),
   (ID("f"), LP, N(1), ADD, N(2), COMMA, ID("x"), MUL, N(3), RP),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), VAR("x", VAL_INT), I(3),
    cv(OP(MUL, VAL_INT)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* integer division first, then the conversion: f(5 / 2)  ->  5 2 /^D f() */
OK(conv_arg_after_int_div, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, N(5), DIV, N(2), RP),
   (I(5), I(2), cv(OP(DIV, VAL_INT)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* f(-x)  ->  x -u^D f() */
OK(conv_arg_uminus, (F("f", VAL_DOUBLE, 1, VAL_DOUBLE), V("x", VAL_INT)),
   (ID("f"), LP, NEG, ID("x"), RP),
   (VAR("x", VAL_INT), cv(UMINUS_(VAL_INT)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(g(1)) with g(Double): Int, f(Double)  ->  1^D g()^D f() */
OK(conv_arg_nested_both,
   (F("f", VAL_DOUBLE, 1, VAL_DOUBLE), F("g", VAL_INT, 1, VAL_DOUBLE)),
   (ID("f"), LP, ID("g"), LP, N(1), RP, RP),
   (cv(I(1)), cv(CALL("g", VAL_INT)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* f(g(1), 2) with g(Int): Int, f(Double, Double)  ->  1 g()^D 2^D f() */
OK(conv_arg_call_then_term,
   (F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE),
    F("g", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("g"), LP, N(1), RP, COMMA, N(2), RP),
   (I(1), cv(CALL("g", VAL_INT)), cv(I(2)), CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(g(1) + 2) with g(Int): Int  ->  1 g() 2 +^D f() */
OK(conv_arg_call_in_expr,
   (F("f", VAL_DOUBLE, 1, VAL_DOUBLE), F("g", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("g"), LP, N(1), RP, ADD, N(2), RP),
   (I(1), CALL("g", VAL_INT), I(2), cv(OP(PLUS, VAL_INT)),
    CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* a call as an operand of a Double sum: 0.5 + f(1)
 *   with f(Double): Double  ->  0.5 1^D f() + */
OK(conv_arg_call_right_operand, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (D(0.5), ADD, ID("f"), LP, N(1), RP),
   (DB(0.5), cv(I(1)), CALL("f", VAL_DOUBLE), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)

/* --- VALMEM FUNEXP: member result as an argument ------------------ */

/* f(s.length)  ->  s .length^D f() */
OK(conv_arg_member,
   (F("f", VAL_DOUBLE, 1, VAL_DOUBLE), V("s", VAL_STRING)),
   (ID("f"), LP, ID("s"), DOT, ID("length"), RP),
   (VAR("s", VAL_STRING), cv(MEMBER("length", VAL_INT)),
    CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(d.toInt, 1) with f(Double, Double)  ->  d .toInt^D 1^D f() */
OK(conv_arg_member_then_term,
   (F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE), V("d", VAL_DOUBLE)),
   (ID("f"), LP, ID("d"), DOT, ID("toInt"), COMMA, N(1), RP),
   (VAR("d", VAL_DOUBLE), cv(MEMBER("toInt", VAL_INT)), cv(I(1)),
    CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)

/* --- EXTKW: arguments of extension methods ------------------------ */

/* x.scale(y)  ->  x y^D ~scale */
OK(conv_ext_arg_var, EXT_INT, (ID("x"), DOT, ID("scale"), LP, ID("y"), RP),
   (VAR("x", VAL_INT), cv(VAR("y", VAL_INT)), EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.scale(d)  ->  x d ~scale   (Double argument: nothing to convert) */
OK(conv_ext_arg_double, EXT_INT,
   (ID("x"), DOT, ID("scale"), LP, ID("d"), RP),
   (VAR("x", VAL_INT), VAR("d", VAL_DOUBLE), EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.scale(y.twice)  ->  x y ~twice^D ~scale   (two-item argument) */
OK(conv_ext_arg_ext, EXT_INT,
   (ID("x"), DOT, ID("scale"), LP, ID("y"), DOT, ID("twice"), RP),
   (VAR("x", VAL_INT), VAR("y", VAL_INT), cv(EXT("twice", VAL_INT)),
    EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.plus(1).scale(2)  ->  x 1 ~plus 2^D ~scale */
OK(conv_ext_arg_in_chain, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, N(1), RP, DOT, ID("scale"), LP, N(2), RP),
   (VAR("x", VAL_INT), I(1), EXT("plus", VAL_INT), cv(I(2)),
    EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.scale(2) + 1  ->  x 2^D ~scale 1^D + */
OK(conv_ext_arg_then_arith, EXT_INT,
   (ID("x"), DOT, ID("scale"), LP, N(2), RP, ADD, N(1)),
   (VAR("x", VAL_INT), cv(I(2)), EXT("scale", VAL_DOUBLE), cv(I(1)),
    OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* 1 + x.scale(2)  ->  1^D x 2^D ~scale + */
OK(conv_ext_arg_right_operand, EXT_INT,
   (N(1), ADD, ID("x"), DOT, ID("scale"), LP, N(2), RP),
   (cv(I(1)), VAR("x", VAL_INT), cv(I(2)), EXT("scale", VAL_DOUBLE),
    OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* two parameters, only the Double one converted:
 *   extension (value: Int) def mixd(a: Int, b: Double): Double
 *   x.mixd(1, 2)  ->  x 1 2^D ~mixd */
OK(conv_ext_second_arg,
   (X(VAL_INT, "mixd", VAL_DOUBLE, 2, VAL_INT, VAL_DOUBLE), V("x", VAL_INT)),
   (ID("x"), DOT, ID("mixd"), LP, N(1), COMMA, N(2), RP),
   (VAR("x", VAL_INT), I(1), cv(I(2)), EXT("mixd", VAL_DOUBLE)), VAL_DOUBLE)
/* both parameters Double: x.both(1, 2)  ->  x 1^D 2^D ~both */
OK(conv_ext_both_args,
   (X(VAL_INT, "both", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE),
    V("x", VAL_INT)),
   (ID("x"), DOT, ID("both"), LP, N(1), COMMA, N(2), RP),
   (VAR("x", VAL_INT), cv(I(1)), cv(I(2)), EXT("both", VAL_DOUBLE)),
   VAL_DOUBLE)
/* Double receiver, Int argument: d.dscale(2)  ->  d 2^D ~dscale */
OK(conv_ext_double_receiver,
   (X(VAL_DOUBLE, "dscale", VAL_DOUBLE, 1, VAL_DOUBLE), V("d", VAL_DOUBLE)),
   (ID("d"), DOT, ID("dscale"), LP, N(2), RP),
   (VAR("d", VAL_DOUBLE), cv(I(2)), EXT("dscale", VAL_DOUBLE)), VAL_DOUBLE)

/* --- EXTKW FUNEXP ------------------------------------------------- */

/* x.scale(y * 2)  ->  x y 2 *^D ~scale */
OK(conv_ext_expr_arg, EXT_INT,
   (ID("x"), DOT, ID("scale"), LP, ID("y"), MUL, N(2), RP),
   (VAR("x", VAL_INT), VAR("y", VAL_INT), I(2), cv(OP(MUL, VAL_INT)),
    EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.scale(y + 0.5)  ->  x y^D 0.5 + ~scale   (the argument is Double) */
OK(conv_ext_double_expr_arg, EXT_INT,
   (ID("x"), DOT, ID("scale"), LP, ID("y"), ADD, D(0.5), RP),
   (VAR("x", VAL_INT), cv(VAR("y", VAL_INT)), DB(0.5), OP(PLUS, VAL_DOUBLE),
    EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.scale(readInt())  ->  x readInt()^D ~scale */
OK(conv_ext_call_arg, (BUILTINS, EXT_INT),
   (ID("x"), DOT, ID("scale"), LP, ID("readInt"), LP, RP, RP),
   (VAR("x", VAL_INT), cv(CALL("readInt", VAL_INT)),
    EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.mixd(1 + 2, 3 + 4)  ->  x 1 2 + 3 4 +^D ~mixd */
OK(conv_ext_expr_args_second,
   (X(VAL_INT, "mixd", VAL_DOUBLE, 2, VAL_INT, VAL_DOUBLE), V("x", VAL_INT)),
   (ID("x"), DOT, ID("mixd"), LP, N(1), ADD, N(2), COMMA, N(3), ADD, N(4),
    RP),
   (VAR("x", VAL_INT), I(1), I(2), OP(PLUS, VAL_INT), I(3), I(4),
    cv(OP(PLUS, VAL_INT)), EXT("mixd", VAL_DOUBLE)),
   VAL_DOUBLE)
/* f(x.scale(2)) with f(Double)  ->  x 2^D ~scale f() */
OK(conv_ext_inside_call_arg, (EXT_INT, F("f", VAL_DOUBLE, 1, VAL_DOUBLE)),
   (ID("f"), LP, ID("x"), DOT, ID("scale"), LP, N(2), RP, RP),
   (VAR("x", VAL_INT), cv(I(2)), EXT("scale", VAL_DOUBLE),
    CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)

/* --- PARAMLISTS --------------------------------------------------- */

/* def g(a: Int)(b: Double): Double;  g(1)(2)  ->  1 2^D g() */
OK(conv_pl_second_list, FL("g", VAL_DOUBLE, 2, 1, 1, VAL_INT, VAL_DOUBLE),
   (ID("g"), LP, N(1), RP, LP, N(2), RP),
   (I(1), cv(I(2)), CALL("g", VAL_DOUBLE)), VAL_DOUBLE)
/* def h(a: Double, b: Int)(c: Double): Double;  h(1, 2)(3)
 *   ->  1^D 2 3^D h() */
OK(conv_pl_two_args_then_one,
   FL("h", VAL_DOUBLE, 2, 2, 1, VAL_DOUBLE, VAL_INT, VAL_DOUBLE),
   (ID("h"), LP, N(1), COMMA, N(2), RP, LP, N(3), RP),
   (cv(I(1)), I(2), cv(I(3)), CALL("h", VAL_DOUBLE)), VAL_DOUBLE)
/* def e()(v: Double): Double;  e()(x)  ->  x^D e() */
OK(conv_pl_after_empty_list,
   (FL("e", VAL_DOUBLE, 2, 0, 1, VAL_DOUBLE), V("x", VAL_INT)),
   (ID("e"), LP, RP, LP, ID("x"), RP),
   (cv(VAR("x", VAL_INT)), CALL("e", VAL_DOUBLE)), VAL_DOUBLE)
/* a parameterless function as a Double argument: f(answer)
 *   ->  answer()^D f() */
OK(conv_pl_parameterless_arg,
   (PL_SYMS, F("f", VAL_DOUBLE, 1, VAL_DOUBLE)),
   (ID("f"), LP, ID("answer"), RP),
   (cv(CALL("answer", VAL_INT)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)

/* --- PARAMLISTS FUNEXP -------------------------------------------- */

/* mix(1 + 2)(x)  ->  1 2 +^D x mix() */
OK(conv_pl_expr_arg, PL_SYMS,
   (ID("mix"), LP, N(1), ADD, N(2), RP, LP, ID("x"), RP),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), VAR("x", VAL_INT),
    CALL("mix", VAL_DOUBLE)),
   VAL_DOUBLE)
/* g(1 + 2)(3 * 4) with g(Int)(Double)  ->  1 2 + 3 4 *^D g() */
OK(conv_pl_expr_second_list,
   FL("g", VAL_DOUBLE, 2, 1, 1, VAL_INT, VAL_DOUBLE),
   (ID("g"), LP, N(1), ADD, N(2), RP, LP, N(3), MUL, N(4), RP),
   (I(1), I(2), OP(PLUS, VAL_INT), I(3), I(4), cv(OP(MUL, VAL_INT)),
    CALL("g", VAL_DOUBLE)),
   VAL_DOUBLE)

/* --- PARAMLISTS EXTKW --------------------------------------------- */

/* extension (value: Int) def within(lo: Double)(hi: Double): Boolean
 *   x.within(1)(2)  ->  x 1^D 2^D ~within */
OK(conv_pl_ext_lists,
   (XL(VAL_INT, "within", VAL_BOOLEAN, 2, 1, 1, VAL_DOUBLE, VAL_DOUBLE),
    V("x", VAL_INT)),
   (ID("x"), DOT, ID("within"), LP, N(1), RP, LP, N(2), RP),
   (VAR("x", VAL_INT), cv(I(1)), cv(I(2)), EXT("within", VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* extension (value: Int) def span(lo: Int)(hi: Double): Double
 *   x.span(1)(2)  ->  x 1 2^D ~span */
OK(conv_pl_ext_second_list,
   (XL(VAL_INT, "span", VAL_DOUBLE, 2, 1, 1, VAL_INT, VAL_DOUBLE),
    V("x", VAL_INT)),
   (ID("x"), DOT, ID("span"), LP, N(1), RP, LP, N(2), RP),
   (VAR("x", VAL_INT), I(1), cv(I(2)), EXT("span", VAL_DOUBLE)), VAL_DOUBLE)

/* ================================================================== */
/* where an expression ends; the type goes to the caller              */
/* ================================================================== */

/* base: `if cond then`, `while cond do` */
OK_UNTIL(end_then_boolean, V("x", VAL_INT), THEN_, (ID("x"), LT, N(10)),
         (VAR("x", VAL_INT), I(10), OP(LT, VAL_BOOLEAN)), VAL_BOOLEAN)
OK_UNTIL(end_do_boolean, V("x", VAL_DOUBLE), DO_, (ID("x"), GT, N(0)),
         (VAR("x", VAL_DOUBLE), cv(I(0)), OP(GT, VAL_BOOLEAN)), VAL_BOOLEAN)
/* CONTROL: `if x < 0 then 0 - x else x` - branches end at else / LF */
OK_UNTIL(end_else_branch, V("x", VAL_INT), ELSE_, (N(0), SUB, ID("x")),
         (I(0), VAR("x", VAL_INT), OP(MINUS, VAL_INT)), VAL_INT)
/* CONTROL: for ranges `from to|until to [by step] do` */
OK_UNTIL(end_range_from, NOSYMS, TO_, (N(1)), (I(1)), VAL_INT)
OK_UNTIL(end_range_until, V("n", VAL_INT), UNTIL_, (ID("n"), SUB, N(1)),
         (VAR("n", VAL_INT), I(1), OP(MINUS, VAL_INT)), VAL_INT)
OK_UNTIL(end_range_to_by, V("limit", VAL_INT), BY_, (ID("limit")),
         (VAR("limit", VAL_INT)), VAL_INT)
OK_UNTIL(end_range_step, NOSYMS, DO_, (NEG, N(2)),
         (I(2), UMINUS_(VAL_INT)), VAL_INT)
/* the caller reports error 6 for a Double bound; the expression just
 * reports its type */
OK_UNTIL(end_range_double_bound, NOSYMS, TO_, (D(1.5)), (DB(1.5)),
         VAL_DOUBLE)
/* guards `if i != 3` (each on its own line) */
OK(end_guard, V("i", VAL_INT), (ID("i"), NE, N(3)),
   (VAR("i", VAL_INT), I(3), OP(NEQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* to / until / by are not looked up: no symbol named "to" exists */
START_TEST(end_range_word_not_looked_up) {
  mock_sym_var("x", VAL_INT);
  PUSH(ID("x"), TO_, SENTINEL);
  parse_ok_until(TO_);
  ck_assert_msg(!mock_sym_was_looked_up("to"),
                "\"to\" was looked up in the symtable");
  check_type(VAL_INT);
}
END_TEST

/* ================================================================== */
/* forward references: a failed symtable lookup is NOT an error        */
/*                                                                     */
/* Spec 2.3: a function may be called before its definition.           */
/* Spec 5.9: an extension method is visible regardless of the order.   */
/* Spec 5.10: a parameterless function is called by its bare name, so  */
/*   a bare undefined name may be such a forward call.                 */
/* -> the item is emitted with type UNKNOWN (FUNC for a name, EXTKW for */
/*    a member); the parser reports error 3 at the end if nothing of   */
/*    that name was defined.                                           */
/* ================================================================== */

/* bare undefined name: assumed a parameterless function defined later */
OK(undef_var, NOSYMS, (ID("x")), (CALL("x", UNKNOWN)), UNKNOWN)
/* y + x  ->  y x() +   (UNKNOWN operand: UNKNOWN result, no conversion) */
OK(undef_var_in_expr, V("y", VAL_INT), (ID("y"), ADD, ID("x")),
   (VAR("y", VAL_INT), CALL("x", UNKNOWN), OP(PLUS, UNKNOWN)), UNKNOWN)
OK(undef_var_in_parens, NOSYMS, (LP, N(1), ADD, ID("x"), RP),
   (I(1), CALL("x", UNKNOWN), OP(PLUS, UNKNOWN)), UNKNOWN)
OK(undef_func, NOSYMS, (ID("foo"), LP, RP), (CALL("foo", UNKNOWN)), UNKNOWN)
/* a known function accepts an UNKNOWN argument: f(nope) with f(Int) */
OK(undef_func_in_arg, F("f", VAL_INT, 1, VAL_INT),
   (ID("f"), LP, ID("nope"), RP),
   (CALL("nope", UNKNOWN), CALL("f", VAL_INT)), VAL_INT)
/* ASSUMED: calling a VARIABLE is still error 3 - the name is found, and it
 * is not a function */
ERR(undef_call_of_var, V("x", VAL_INT), (ID("x"), LP, N(1), RP))
/* FUNEXP */
OK(undef_func_in_expr, NOSYMS, (N(1), ADD, ID("foo"), LP, RP),
   (I(1), CALL("foo", UNKNOWN), OP(PLUS, UNKNOWN)), UNKNOWN)
/* VALMEM: not a built-in member -> a forward extension method */
OK(undef_member, V("s", VAL_STRING), (ID("s"), DOT, ID("size")),
   (VAR("s", VAL_STRING), EXT("size", UNKNOWN)), UNKNOWN)
/* EXTKW */
OK(undef_ext_method, EXT_INT, (ID("x"), DOT, ID("nope")),
   (VAR("x", VAL_INT), EXT("nope", UNKNOWN)), UNKNOWN)
OK(undef_ext_with_args, EXT_INT, (ID("x"), DOT, ID("nope"), LP, N(1), RP),
   (VAR("x", VAL_INT), I(1), EXT("nope", UNKNOWN)), UNKNOWN)
/* the method is known only for String; Int.shout may still come later */
OK(undef_ext_wrong_receiver,
   (X0(VAL_STRING, "shout", VAL_STRING), V("x", VAL_INT)),
   (ID("x"), DOT, ID("shout")), (VAR("x", VAL_INT), EXT("shout", UNKNOWN)),
   UNKNOWN)
/* an extension method is not a function: twice(x) is a forward call of a
 * FUNCTION named twice (the parser reports 3 if none is defined) */
OK(undef_ext_called_as_function, EXT_INT, (ID("twice"), LP, ID("x"), RP),
   (VAR("x", VAL_INT), CALL("twice", UNKNOWN)), UNKNOWN)

/* --- forward calls: arguments ------------------------------------- */

/* arguments of a forward call are emitted, but not checked or converted:
 * foo(1, x, 2.5)  ->  1 x 2.5 foo() */
OK(fwd_call_args_unconverted, V("x", VAL_INT),
   (ID("foo"), LP, N(1), COMMA, ID("x"), COMMA, D(2.5), RP),
   (I(1), VAR("x", VAL_INT), DB(2.5), CALL("foo", UNKNOWN)), UNKNOWN)
/* FUNEXP: foo(1 + 2)  ->  1 2 + foo() */
OK(fwd_call_expr_arg, NOSYMS, (ID("foo"), LP, N(1), ADD, N(2), RP),
   (I(1), I(2), OP(PLUS, VAL_INT), CALL("foo", UNKNOWN)), UNKNOWN)
/* PARAMLISTS: foo(1)(2)  ->  1 2 foo() */
OK(fwd_call_two_lists, NOSYMS, (ID("foo"), LP, N(1), RP, LP, N(2), RP),
   (I(1), I(2), CALL("foo", UNKNOWN)), UNKNOWN)
/* a forward call as an argument of another forward call */
OK(fwd_call_nested, NOSYMS, (ID("foo"), LP, ID("bar"), LP, RP, RP),
   (CALL("bar", UNKNOWN), CALL("foo", UNKNOWN)), UNKNOWN)
/* an UNKNOWN argument is not converted, the others still are:
 * f(foo(), 1) with f(Double, Double)  ->  foo() 1^D f() */
OK(fwd_known_func_mixed_args, F("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE),
   (ID("f"), LP, ID("foo"), LP, RP, COMMA, N(1), RP),
   (CALL("foo", UNKNOWN), cv(I(1)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* EXTKW: forward method arguments are not converted: x.nope(1, 2.5) */
OK(fwd_ext_args_unconverted, V("x", VAL_INT),
   (ID("x"), DOT, ID("nope"), LP, N(1), COMMA, D(2.5), RP),
   (VAR("x", VAL_INT), I(1), DB(2.5), EXT("nope", UNKNOWN)), UNKNOWN)
/* a known extension method accepts an UNKNOWN argument:
 * x.scale(foo())  ->  x foo() ~scale */
OK(fwd_known_ext_unknown_arg, EXT_INT,
   (ID("x"), DOT, ID("scale"), LP, ID("foo"), LP, RP, RP),
   (VAR("x", VAL_INT), CALL("foo", UNKNOWN), EXT("scale", VAL_DOUBLE)),
   VAL_DOUBLE)

/* --- UNKNOWN in operators (permissive) ----------------------------- */
/*   + - * / and unary minus -> UNKNOWN; comparisons, && || ! -> Boolean; */
/*   no conversion flag next to an UNKNOWN operand                        */

/* foo() + 1.5  ->  foo() 1.5 +   (no ^D anywhere) */
OK(fwd_plus_double, NOSYMS, (ID("foo"), LP, RP, ADD, D(1.5)),
   (CALL("foo", UNKNOWN), DB(1.5), OP(PLUS, UNKNOWN)), UNKNOWN)
/* x * foo() with x: Int  ->  x foo() *   (x not converted) */
OK(fwd_int_times_unknown, V("x", VAL_INT), (ID("x"), MUL, ID("foo"), LP, RP),
   (VAR("x", VAL_INT), CALL("foo", UNKNOWN), OP(MUL, UNKNOWN)), UNKNOWN)
/* String + UNKNOWN may be a concatenation */
OK(fwd_string_plus_unknown, NOSYMS, (S("a"), ADD, ID("foo"), LP, RP),
   (ST("a"), CALL("foo", UNKNOWN), OP(PLUS, UNKNOWN)), UNKNOWN)
/* UNKNOWN spreads: foo() * 2 + 1.5  ->  foo() 2 * 1.5 + */
OK(fwd_spreads, NOSYMS, (ID("foo"), LP, RP, MUL, N(2), ADD, D(1.5)),
   (CALL("foo", UNKNOWN), I(2), OP(MUL, UNKNOWN), DB(1.5), OP(PLUS, UNKNOWN)),
   UNKNOWN)
/* the known part is still converted: 1 + 2.5 + foo()
 *   ->  1^D 2.5 + foo() + */
OK(fwd_known_part_converted, NOSYMS,
   (N(1), ADD, D(2.5), ADD, ID("foo"), LP, RP),
   (cv(I(1)), DB(2.5), OP(PLUS, VAL_DOUBLE), CALL("foo", UNKNOWN),
    OP(PLUS, UNKNOWN)),
   UNKNOWN)
/* -foo()  ->  foo() -u */
OK(fwd_uminus, NOSYMS, (NEG, ID("foo"), LP, RP),
   (CALL("foo", UNKNOWN), UMINUS_(UNKNOWN)), UNKNOWN)
/* foo() < 1  ->  Boolean, no conversion */
OK(fwd_lt, NOSYMS, (ID("foo"), LP, RP, LT, N(1)),
   (CALL("foo", UNKNOWN), I(1), OP(LT, VAL_BOOLEAN)), VAL_BOOLEAN)
/* (foo() + 1) < 2.5  ->  foo() 1 + 2.5 <   (left UNKNOWN: no ^D) */
OK(fwd_sum_lt_double, NOSYMS,
   (LP, ID("foo"), LP, RP, ADD, N(1), RP, LT, D(2.5)),
   (CALL("foo", UNKNOWN), I(1), OP(PLUS, UNKNOWN), DB(2.5),
    OP(LT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* foo() == ()  ->  Boolean */
OK(fwd_eq_unit, NOSYMS, (ID("foo"), LP, RP, EQ, LP, RP),
   (CALL("foo", UNKNOWN), E_UNIT, OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* member result of an UNKNOWN in a comparison: x.nope != 1 */
OK(fwd_ext_ne, V("x", VAL_INT), (ID("x"), DOT, ID("nope"), NE, N(1)),
   (VAR("x", VAL_INT), EXT("nope", UNKNOWN), I(1), OP(NEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)

/* --- UNKNOWN in Boolean operators (BOOLTHEN) ----------------------- */

OK(fwd_eq_true, NOSYMS, (ID("foo"), LP, RP, EQ, TRUE_),
   (CALL("foo", UNKNOWN), E_TRUE, OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* !foo()  ->  Boolean */
OK(fwd_not, NOSYMS, (NOT, ID("foo"), LP, RP),
   (CALL("foo", UNKNOWN), OP(NOT, VAL_BOOLEAN)), VAL_BOOLEAN)
/* foo() && b */
OK(fwd_and, V("b", VAL_BOOLEAN), (ID("foo"), LP, RP, AND, ID("b")),
   (CALL("foo", UNKNOWN), VAR("b", VAL_BOOLEAN), OP(AND, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* foo() || bar   (bare forward name on the right) */
OK(fwd_or_two_unknown, NOSYMS, (ID("foo"), LP, RP, OR, ID("bar")),
   (CALL("foo", UNKNOWN), CALL("bar", UNKNOWN), OP(OR, VAL_BOOLEAN)),
   VAL_BOOLEAN)

/* --- UNKNOWN as a member receiver --------------------------------- */

/* ASSUMED: toString works on any value -> VALMEM String */
OK(fwd_receiver_tostring, NOSYMS, (ID("foo"), LP, RP, DOT, ID("toString")),
   (CALL("foo", UNKNOWN), MEMBER("toString", VAL_STRING)), VAL_STRING)
/* any other member of an UNKNOWN receiver cannot be resolved yet */
OK(fwd_receiver_ext, NOSYMS, (ID("foo"), LP, RP, DOT, ID("twice")),
   (CALL("foo", UNKNOWN), EXT("twice", UNKNOWN)), UNKNOWN)

/* --- still errors -------------------------------------------------- */

/* 5: the argument count of a KNOWN function is checked */
ERR(fwd_err_known_func_count, F("f", VAL_INT, 1, VAL_INT),
    (ID("f"), LP, ID("foo"), LP, RP, COMMA, N(1), RP))
/* 5: the other arguments of a known function are still type-checked */
ERR(fwd_err_known_func_other_arg, F("f", VAL_INT, 2, VAL_INT, VAL_INT),
    (ID("f"), LP, ID("foo"), LP, RP, COMMA, S("a"), RP))
/* 6: no type can make arithmetic with a Unit operand valid */
ERR(fwd_err_plus_unit, NOSYMS, (ID("foo"), LP, RP, SUB, LP, RP))
/* 6: Unit is not ordered */
ERR(fwd_err_unit_le, NOSYMS, (LP, RP, LE, ID("foo"), LP, RP))
/* 6: the known operand of && must be Boolean */
ERR(fwd_err_and_int, NOSYMS, (ID("foo"), LP, RP, AND, N(1)))
ERR(fwd_err_string_or, NOSYMS, (S("a"), OR, ID("foo"), LP, RP))
/* BOOLTHEN 6: arithmetic / ordering with a Boolean operand */
ERR(fwd_err_plus_bool, NOSYMS, (ID("foo"), LP, RP, ADD, TRUE_))
ERR(fwd_err_bool_mul, NOSYMS, (TRUE_, MUL, ID("foo"), LP, RP))
ERR(fwd_err_lt_bool, NOSYMS, (ID("foo"), LP, RP, LT, TRUE_))

/* --- review additions ---------------------------------------------- */

/* Strings are ordered (spec 3: lexicographic), so foo() may be a String:
 * s < foo()  ->  Boolean */
OK(fwd_string_lt_unknown, V("s", VAL_STRING), (ID("s"), LT, ID("foo"), LP, RP),
   (VAR("s", VAL_STRING), CALL("foo", UNKNOWN), OP(LT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
OK(fwd_unknown_ge_string, V("s", VAL_STRING), (ID("foo"), LP, RP, GE, ID("s")),
   (CALL("foo", UNKNOWN), VAR("s", VAL_STRING), OP(GEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* foo() == s  ->  Boolean */
OK(fwd_unknown_eq_string, V("s", VAL_STRING), (ID("foo"), LP, RP, EQ, ID("s")),
   (CALL("foo", UNKNOWN), VAR("s", VAL_STRING), OP(EQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* a built-in member name on an UNKNOWN receiver: foo().length */
OK(fwd_receiver_length, NOSYMS, (ID("foo"), LP, RP, DOT, ID("length")),
   (CALL("foo", UNKNOWN), EXT("length", UNKNOWN)), UNKNOWN)
/* foo().toString.length  ->  the toString result is known again */
OK(fwd_receiver_tostring_length, NOSYMS,
   (ID("foo"), LP, RP, DOT, ID("toString"), DOT, ID("length")),
   (CALL("foo", UNKNOWN), MEMBER("toString", VAL_STRING),
    MEMBER("length", VAL_INT)),
   VAL_INT)
/* !foo() && foo()  ->  Boolean */
OK(fwd_not_and_unknown, NOSYMS,
   (NOT, ID("foo"), LP, RP, AND, ID("bar"), LP, RP),
   (CALL("foo", UNKNOWN), OP(NOT, VAL_BOOLEAN), CALL("bar", UNKNOWN),
    OP(AND, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* 6: !foo() is a Boolean whatever foo returns -> no arithmetic with it */
ERR(fwd_err_not_unknown_plus, NOSYMS, (NOT, ID("foo"), LP, RP, ADD, N(1)))
ERR(fwd_err_not_unknown_lt, NOSYMS, (NOT, ID("foo"), LP, RP, LT, N(1)))
/* 6: a comparison result is Boolean even with UNKNOWN operands */
ERR(fwd_err_lt_result_plus, NOSYMS,
    (LP, ID("foo"), LP, RP, LT, N(1), RP, ADD, N(1)))
/* 6: no type of foo() makes String - / * valid */
ERR(fwd_err_string_mul, V("s", VAL_STRING), (ID("s"), MUL, ID("foo"), LP, RP))
ERR(fwd_err_unknown_sub_string, V("s", VAL_STRING),
    (ID("foo"), LP, RP, SUB, ID("s")))

/* --- spec review ---------------------------------------------------- */

/* spec 1.1: to / until / by are NOT keywords (the keyword list is def do
 * Double else if import Int return String then Unit val var while + the
 * extension ones). Outside a for header they are ordinary identifiers.
 * NOTE: expression.c ends every expression at them (TODO at
 * remap_next_token), so these need the caller to say whether the
 * expression is a range bound - see the end_range_* tests for the other
 * side of the same rule. */
OK(spec_id_named_by, (V("x", VAL_INT), V("by", VAL_INT)),
   (ID("x"), ADD, ID("by")),
   (VAR("x", VAL_INT), VAR("by", VAL_INT), OP(PLUS, VAL_INT)), VAL_INT)
OK(spec_id_named_to, V("to", VAL_INT), (ID("to")), (VAR("to", VAL_INT)),
   VAL_INT)
OK(spec_id_named_until_arg, (F("f", VAL_INT, 1, VAL_INT), V("until", VAL_INT)),
   (ID("f"), LP, ID("until"), RP),
   (VAR("until", VAL_INT), CALL("f", VAL_INT)), VAL_INT)

/* spec 3: "<, <=, >, >=" and "==, !=" are each without associativity ->
 * two operators of the same group in a row are a syntax error */
ERR(spec_syntax_ne_eq_chain, NOSYMS, (N(1), NE, N(2), EQ, N(3)))
ERR(spec_syntax_eq_ne_chain, NOSYMS, (N(1), EQ, N(2), NE, N(3)))
ERR(spec_syntax_ge_le_chain, NOSYMS, (N(1), GE, N(2), LE, N(3)))

/* spec 5.4: toString works on "libovolná hodnota" - Boolean and Unit too */
OK(spec_member_tostring_bool, NOSYMS, (TRUE_, DOT, ID("toString")),
   (E_TRUE, MEMBER("toString", VAL_STRING)), VAL_STRING)
OK(spec_member_tostring_unit, NOSYMS, (LP, RP, DOT, ID("toString")),
   (E_UNIT, MEMBER("toString", VAL_STRING)), VAL_STRING)
/* spec 5.4 chaining on a literal: 2.5.floor.toInt */
OK(spec_member_chain_literal, NOSYMS,
   (D(2.5), DOT, ID("floor"), DOT, ID("toInt")),
   (DB(2.5), MEMBER("floor", VAL_DOUBLE), MEMBER("toInt", VAL_INT)), VAL_INT)

/* spec 6: a type error INSIDE an argument expression is a type error (6),
 * not an argument error (5) - the argument has no type at all */
ERR(spec_err_arg_expr_type, F("f", VAL_STRING, 1, VAL_STRING),
    (ID("f"), LP, N(1), ADD, S("a"), RP))
/* ... also when the called function is not known yet */
ERR(spec_err_fwd_arg_expr_type, NOSYMS,
    (ID("foo"), LP, N(1), ADD, S("a"), RP))
/* ... and in an extension method argument */
ERR(spec_err_ext_arg_expr_type, EXT_INT,
    (ID("x"), DOT, ID("plus"), LP, TRUE_, ADD, N(1), RP))

/* spec 3: unary minus keeps the type, so its result is the left operand
 * that gets converted: -x + 2.5  ->  x -u^D 2.5 + */
OK(spec_conv_uminus_var, V("x", VAL_INT), (NEG, ID("x"), ADD, D(2.5)),
   (VAR("x", VAL_INT), cv(UMINUS_(VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* ... and as the right operand: 2.5 * -x  ->  2.5 x -u^D * */
OK(spec_conv_uminus_right, V("x", VAL_INT), (D(2.5), MUL, NEG, ID("x")),
   (DB(2.5), VAR("x", VAL_INT), cv(UMINUS_(VAL_INT)), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* spec 5.10: a parameterless function is a term even without FUNEXP and
 * gets converted like a variable: answer / 2.0  ->  answer^D 2.0 / */
OK(spec_conv_parameterless_func, F0("answer", VAL_INT),
   (ID("answer"), DIV, D(2.0)),
   (cv(CALL("answer", VAL_INT)), DB(2.0), OP(DIV, VAL_DOUBLE)), VAL_DOUBLE)

/* ================================================================== */
/* errors: 5 arguments                                                 */
/* ================================================================== */

ERR(args_too_few, F("f", VAL_INT, 2, VAL_INT, VAL_INT),
    (ID("f"), LP, N(1), RP))
ERR(args_too_many, F("f", VAL_INT, 0), (ID("f"), LP, N(1), RP))
ERR(args_wrong_type, F("f", VAL_INT, 1, VAL_INT), (ID("f"), LP, S("a"), RP))
/* Double -> Int is never implicit */
ERR(args_double_for_int, F("f", VAL_INT, 1, VAL_INT),
    (ID("f"), LP, D(2.5), RP))
ERR(args_var_wrong_type, (F("f", VAL_INT, 1, VAL_STRING), V("x", VAL_INT)),
    (ID("f"), LP, ID("x"), RP))
ERR(args_second_wrong, F("f", VAL_INT, 2, VAL_INT, VAL_STRING),
    (ID("f"), LP, N(1), COMMA, N(2), RP))
ERR(args_unit_for_int, F("f", VAL_INT, 1, VAL_INT),
    (ID("f"), LP, LP, RP, RP))
ERR(args_int_for_unit, F("g", VAL_UNIT, 1, VAL_UNIT), (ID("g"), LP, N(1), RP))
/* built-ins */
ERR(args_builtin_wrong_type, BUILTINS, (ID("strLength"), LP, N(1), RP))
ERR(args_builtin_toint_string, BUILTINS, (ID("toInt"), LP, S("1"), RP))
ERR(args_builtin_chr_double, BUILTINS, (ID("chr"), LP, D(65.0), RP))
ERR(args_builtin_substr_too_few, BUILTINS,
    (ID("subStr"), LP, S("abc"), COMMA, N(1), RP))
ERR(args_builtin_readint_with_arg, BUILTINS, (ID("readInt"), LP, N(1), RP))
ERR(args_builtin_print_none, BUILTINS, (ID("print"), LP, RP))
ERR(args_builtin_print_two, BUILTINS,
    (ID("print"), LP, N(1), COMMA, N(2), RP))
ERR(args_builtin_tostr_two, BUILTINS,
    (ID("toStr"), LP, N(1), COMMA, N(2), RP))
/* ASSUMED: a function used without its parameter list */
ERR(args_missing_list, BUILTINS, (ID("readInt")))
/* FUNEXP: the type of an argument expression */
ERR(args_expr_wrong_type, F("f", VAL_STRING, 1, VAL_STRING),
    (ID("f"), LP, N(1), ADD, N(2), RP))
ERR(args_double_expr_for_int, F("f", VAL_INT, 1, VAL_INT),
    (ID("f"), LP, N(1), ADD, D(2.5), RP))
ERR(args_double_call_for_int, (BUILTINS, F("f", VAL_INT, 1, VAL_INT)),
    (ID("f"), LP, ID("readDouble"), LP, RP, RP))
ERR(args_nested_count, (F("f", VAL_INT, 1, VAL_INT), F("g", VAL_INT, 1, VAL_INT)),
    (ID("f"), LP, ID("g"), LP, N(1), COMMA, N(2), RP, RP))
/* BOOLTHEN */
ERR(args_bool_for_int, F("f", VAL_INT, 1, VAL_INT), (ID("f"), LP, TRUE_, RP))
ERR(args_int_for_bool, F("f", VAL_INT, 1, VAL_BOOLEAN),
    (ID("f"), LP, N(1), RP))
/* EXTKW */
ERR(args_ext_too_few, EXT_INT, (ID("x"), DOT, ID("plus"), LP, RP))
ERR(args_ext_too_many, EXT_INT,
    (ID("x"), DOT, ID("plus"), LP, N(1), COMMA, N(2), RP))
ERR(args_ext_wrong_type, EXT_INT,
    (ID("x"), DOT, ID("plus"), LP, S("a"), RP))
ERR(args_ext_double_for_int, EXT_INT,
    (ID("x"), DOT, ID("plus"), LP, D(2.5), RP))
/* "nelze x.foo ani x.twice()" (spec): ASSUMED error 5 */
ERR(args_ext_parameterless_with_parens, EXT_INT,
    (ID("x"), DOT, ID("twice"), LP, RP))
ERR(args_ext_empty_list_without_parens, EXT_INT,
    (ID("x"), DOT, ID("foo")))
/* PARAMLISTS: wrong number of lists, wrong arguments in any list */
ERR(args_pl_parameterless_with_parens, PL_SYMS, (ID("answer"), LP, RP))
ERR(args_pl_missing_last_list, PL_SYMS,
    (ID("add"), LP, N(1), RP, LP, N(2), RP))
ERR(args_pl_extra_list, PL_SYMS,
    (ID("add"), LP, N(1), RP, LP, N(2), RP, LP, N(3), RP, LP, N(4), RP))
ERR(args_pl_wrong_count_in_list, PL_SYMS,
    (ID("add"), LP, N(1), COMMA, N(2), RP, LP, N(3), RP, LP, N(4), RP))
ERR(args_pl_wrong_type_second_list, PL_SYMS,
    (ID("add"), LP, N(1), RP, LP, S("a"), RP, LP, N(3), RP))
ERR(args_pl_empty_list_skipped, PL_SYMS, (ID("offset"), LP, N(1), RP))
ERR(args_pl_empty_list_filled, PL_SYMS,
    (ID("offset"), LP, N(1), RP, LP, N(2), RP))
ERR(args_pl_ordinary_two_lists, F("f", VAL_INT, 1, VAL_INT),
    (ID("f"), LP, N(1), RP, LP, N(2), RP))
ERR(args_pl_ext_missing_list,
    (XL(VAL_INT, "between", VAL_BOOLEAN, 2, 1, 1, VAL_INT, VAL_INT),
     V("x", VAL_INT)),
    (ID("x"), DOT, ID("between"), LP, N(1), RP))

/* ================================================================== */
/* errors: 6 type mismatch                                             */
/* ================================================================== */

ERR(type_int_plus_string, NOSYMS, (N(1), ADD, S("a")))
ERR(type_string_plus_int, NOSYMS, (S("a"), ADD, N(1)))
ERR(type_string_plus_double, NOSYMS, (S("a"), ADD, D(1.5)))
ERR(type_string_minus, NOSYMS, (S("a"), SUB, S("b")))
ERR(type_string_mul, NOSYMS, (S("a"), MUL, N(2)))
ERR(type_string_div, NOSYMS, (S("a"), DIV, S("b")))
ERR(type_uminus_string, NOSYMS, (NEG, S("a")))
ERR(type_uminus_unit, NOSYMS, (NEG, LP, RP))
ERR(type_lt_int_string, NOSYMS, (N(1), LT, S("a")))
ERR(type_eq_int_string, NOSYMS, (N(1), EQ, S("a")))
ERR(type_eq_unit_int, NOSYMS, (LP, RP, EQ, N(1)))
ERR(type_lt_units, NOSYMS, (LP, RP, LT, LP, RP))
ERR(type_unit_plus, NOSYMS, (LP, RP, ADD, N(1)))
ERR(type_units_plus, NOSYMS, (LP, RP, ADD, LP, RP))
/* type comes from the symtable, not from the token */
ERR(type_var_string_plus_int, V("s", VAL_STRING), (ID("s"), ADD, N(1)))
ERR(type_var_unit_lt, V("u", VAL_UNIT), (ID("u"), LT, N(1)))
/* deep inside: (1 + 2) * ("a" + "b") */
ERR(type_nested, NOSYMS,
    (LP, N(1), ADD, N(2), RP, MUL, LP, S("a"), ADD, S("b"), RP))
/* the right operand is a subexpression: "a" + (1 + 2) */
ERR(type_string_plus_subexpression, NOSYMS,
    (S("a"), ADD, LP, N(1), ADD, N(2), RP))
/* found only when the right operand is complete: "a" + 1 * 2 */
ERR(type_string_plus_product, NOSYMS, (S("a"), ADD, N(1), MUL, N(2)))
/* FUNEXP */
ERR(type_unit_call_plus, F("g", VAL_UNIT, 0), (ID("g"), LP, RP, ADD, N(1)))
ERR(type_string_call_minus, F("f", VAL_STRING, 0),
    (ID("f"), LP, RP, SUB, N(1)))
ERR(type_print_result_plus, BUILTINS,
    (ID("print"), LP, N(1), RP, ADD, N(1)))
/* BOOLTHEN */
ERR(type_not_int, NOSYMS, (NOT, N(1)))
ERR(type_not_string, NOSYMS, (NOT, S("a")))
ERR(type_and_int, NOSYMS, (TRUE_, AND, N(1)))
ERR(type_or_string, NOSYMS, (S("a"), OR, FALSE_))
ERR(type_and_compare_and_int, NOSYMS, (N(1), LT, N(2), AND, N(3)))
ERR(type_bool_plus, NOSYMS, (TRUE_, ADD, N(1)))
ERR(type_bool_lt, NOSYMS, (TRUE_, LT, FALSE_))
ERR(type_uminus_bool, NOSYMS, (NEG, TRUE_))
ERR(type_eq_bool_int, NOSYMS, (TRUE_, EQ, N(1)))
ERR(type_eq_bool_unit, NOSYMS, (TRUE_, EQ, LP, RP))
/* ! binds tighter than <: !b < 1 is (!b) < 1 */
ERR(type_not_precedence, V("b", VAL_BOOLEAN), (NOT, ID("b"), LT, N(1)))
/* VALMEM + EXTKW: a built-in member name on a receiver type that does not
 * have that member is not an error - an extension method of that name may
 * be defined later (spec 5.9) -> EXTKW item, type UNKNOWN; the parser
 * reports 3 at the end if none is defined */
OK(type_member_length_int, V("x", VAL_INT), (ID("x"), DOT, ID("length")),
   (VAR("x", VAL_INT), EXT("length", UNKNOWN)), UNKNOWN)
OK(type_member_toint_string, NOSYMS, (S("a"), DOT, ID("toInt")),
   (ST("a"), EXT("toInt", UNKNOWN)), UNKNOWN)
OK(type_member_floor_int, V("x", VAL_INT), (ID("x"), DOT, ID("floor")),
   (VAR("x", VAL_INT), EXT("floor", UNKNOWN)), UNKNOWN)
OK(type_member_floor_bool, V("b", VAL_BOOLEAN), (ID("b"), DOT, ID("floor")),
   (VAR("b", VAL_BOOLEAN), EXT("floor", UNKNOWN)), UNKNOWN)
OK(type_member_length_unit, NOSYMS, (LP, RP, DOT, ID("length")),
   (E_UNIT, EXT("length", UNKNOWN)), UNKNOWN)
/* d.toInt.floor: Int has no built-in floor -> forward Int.floor */
OK(type_member_chain_wrong, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("toInt"), DOT, ID("floor")),
   (VAR("d", VAL_DOUBLE), MEMBER("toInt", VAL_INT), EXT("floor", UNKNOWN)),
   UNKNOWN)
/* the member result has the wrong type for the operator */
ERR(type_member_result, V("s", VAL_STRING),
    (ID("s"), DOT, ID("toString"), SUB, N(1)))
/* EXTKW: the result of a method has the wrong type for the operator */
ERR(type_ext_result, EXT_INT, (ID("x"), DOT, ID("foo"), LP, RP, ADD, N(1)))
/* PARAMLISTS */
ERR(type_pl_result, (F0("name", VAL_STRING)), (ID("name"), MUL, N(2)))

/* ================================================================== */
/* implementation-driven tests (paths of expression.c that the tests   */
/* above do not reach)                                                 */
/* ================================================================== */

/* --- OK: Boolean operators ---------------------------------------- */

/* !!b  ->  b ! ! */
OK(impl_not_not, V("b", VAL_BOOLEAN), (NOT, NOT, ID("b")),
   (VAR("b", VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* ! binds tighter than ==: !b == false  ->  b ! false == */
OK(impl_not_then_eq, V("b", VAL_BOOLEAN), (NOT, ID("b"), EQ, FALSE_),
   (VAR("b", VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN), E_FALSE,
    OP(EQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* b && !c  ->  b c ! && */
OK(impl_and_not, (V("b", VAL_BOOLEAN), V("c", VAL_BOOLEAN)),
   (ID("b"), AND, NOT, ID("c")),
   (VAR("b", VAL_BOOLEAN), VAR("c", VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN),
    OP(AND, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* && binds tighter than ||: a || b && c  ->  a b c && || */
OK(impl_or_and_precedence,
   (V("a", VAL_BOOLEAN), V("b", VAL_BOOLEAN), V("c", VAL_BOOLEAN)),
   (ID("a"), OR, ID("b"), AND, ID("c")),
   (VAR("a", VAL_BOOLEAN), VAR("b", VAL_BOOLEAN), VAR("c", VAL_BOOLEAN),
    OP(AND, VAL_BOOLEAN), OP(OR, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* f(!b) with f(Boolean): an argument may start with '!' */
OK(impl_not_as_arg, (F("f", VAL_STRING, 1, VAL_BOOLEAN), V("b", VAL_BOOLEAN)),
   (ID("f"), LP, NOT, ID("b"), RP),
   (VAR("b", VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN), CALL("f", VAL_STRING)),
   VAL_STRING)

/* --- OK: conversion position with multi-item operands ------------- */

/* -s.length + 0.5  ->  s .length -u^D 0.5 +   (member before unary minus) */
OK(impl_uminus_member_converted, V("s", VAL_STRING),
   (NEG, ID("s"), DOT, ID("length"), ADD, D(0.5)),
   (VAR("s", VAL_STRING), MEMBER("length", VAL_INT), cv(UMINUS_(VAL_INT)),
    DB(0.5), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.twice + d.floor  ->  x ~twice^D d .floor + */
OK(impl_ext_plus_member, EXT_INT,
   (ID("x"), DOT, ID("twice"), ADD, ID("d"), DOT, ID("floor")),
   (VAR("x", VAL_INT), cv(EXT("twice", VAL_INT)), VAR("d", VAL_DOUBLE),
    MEMBER("floor", VAL_DOUBLE), OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* left operand with arguments, right operand converted inside:
 * x.plus(1) * (d + 1)  ->  x 1 ~plus^D d 1^D + * */
OK(impl_ext_args_times_parens, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, N(1), RP, MUL, LP, ID("d"), ADD, N(1), RP),
   (VAR("x", VAL_INT), I(1), cv(EXT("plus", VAL_INT)), VAR("d", VAL_DOUBLE),
    cv(I(1)), OP(PLUS, VAL_DOUBLE), OP(MUL, VAL_DOUBLE)),
   VAL_DOUBLE)
/* x + -d  ->  x^D d -u + */
OK(impl_int_plus_neg_double, (V("x", VAL_INT), V("d", VAL_DOUBLE)),
   (ID("x"), ADD, NEG, ID("d")),
   (cv(VAR("x", VAL_INT)), VAR("d", VAL_DOUBLE), UMINUS_(VAL_DOUBLE),
    OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* x.twice <= d * 2  ->  x ~twice^D d 2^D * <= */
OK(impl_compare_multi_item_sides, EXT_INT,
   (ID("x"), DOT, ID("twice"), LE, ID("d"), MUL, N(2)),
   (VAR("x", VAL_INT), cv(EXT("twice", VAL_INT)), VAR("d", VAL_DOUBLE),
    cv(I(2)), OP(MUL, VAL_DOUBLE), OP(LEQ, VAL_BOOLEAN)),
   VAL_BOOLEAN)
/* f((1 + 2) * 3) with f(Double): an argument may start with '(' */
OK(impl_arg_starts_with_paren, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, LP, N(1), ADD, N(2), RP, MUL, N(3), RP),
   (I(1), I(2), OP(PLUS, VAL_INT), I(3), cv(OP(MUL, VAL_INT)),
    CALL("f", VAL_DOUBLE)),
   VAL_DOUBLE)

/* --- OK: members and extension methods ---------------------------- */

/* d.floor.toString.length  ->  d .floor .toString .length */
OK(impl_member_chain_three, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("floor"), DOT, ID("toString"), DOT, ID("length")),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE),
    MEMBER("toString", VAL_STRING), MEMBER("length", VAL_INT)),
   VAL_INT)
/* ((x)).toString */
OK(impl_member_of_double_parens, V("x", VAL_INT),
   (LP, LP, ID("x"), RP, RP, DOT, ID("toString")),
   (VAR("x", VAL_INT), MEMBER("toString", VAL_STRING)), VAL_STRING)
/* x.twice.twice */
OK(impl_ext_chain_parameterless, EXT_INT,
   (ID("x"), DOT, ID("twice"), DOT, ID("twice")),
   (VAR("x", VAL_INT), EXT("twice", VAL_INT), EXT("twice", VAL_INT)),
   VAL_INT)
/* the receiver type of a subexpression selects the method:
 * (1 + 2.5).half  ->  1^D 2.5 + ~half   (Double.half) */
OK(impl_ext_on_double_subexpr,
   (X0(VAL_INT, "half", VAL_INT), X0(VAL_DOUBLE, "half", VAL_DOUBLE)),
   (LP, N(1), ADD, D(2.5), RP, DOT, ID("half")),
   (cv(I(1)), DB(2.5), OP(PLUS, VAL_DOUBLE), EXT("half", VAL_DOUBLE)),
   VAL_DOUBLE)
/* Boolean receiver: (x < 1).flip  ->  x 1 < ~flip */
OK(impl_ext_on_boolean, (X0(VAL_BOOLEAN, "flip", VAL_BOOLEAN), V("x", VAL_INT)),
   (LP, ID("x"), LT, N(1), RP, DOT, ID("flip")),
   (VAR("x", VAL_INT), I(1), OP(LT, VAL_BOOLEAN), EXT("flip", VAL_BOOLEAN)),
   VAL_BOOLEAN)

/* --- errors 6: operand types -------------------------------------- */

/* ! takes only Boolean */
ERR(impl_type_not_double, NOSYMS, (NOT, D(2.5)))
ERR(impl_type_not_unit, NOSYMS, (NOT, LP, RP))
ERR(impl_type_not_double_var, V("d", VAL_DOUBLE), (NOT, ID("d")))
ERR(impl_type_not_ext_int, EXT_INT, (NOT, ID("x"), DOT, ID("twice")))
/* arithmetic on Boolean */
ERR(impl_type_bool_plus_bool, NOSYMS, (TRUE_, ADD, FALSE_))
ERR(impl_type_bool_minus_bool, NOSYMS, (TRUE_, SUB, FALSE_))
ERR(impl_type_bool_mul_bool, V("b", VAL_BOOLEAN), (ID("b"), MUL, ID("b")))
ERR(impl_type_bool_div_bool, NOSYMS, (TRUE_, DIV, FALSE_))
/* String * String is not defined (only String + String) */
ERR(impl_type_string_mul_string, NOSYMS, (S("a"), MUL, S("b")))
/* ordering of Booleans / mixed String */
ERR(impl_type_bool_le, V("b", VAL_BOOLEAN), (ID("b"), LE, ID("b")))
ERR(impl_type_string_lt_double, NOSYMS, (S("a"), LT, D(1.5)))
/* && / || on a non-Boolean extension result */
ERR(impl_type_and_ext_int, EXT_INT, (ID("x"), DOT, ID("twice"), AND, TRUE_))
/* comparing a String extension result with Int */
ERR(impl_type_ext_string_lt_int, EXT_INT,
    (ID("x"), DOT, ID("foo"), LP, RP, LT, N(1)))

/* --- built-in member name on a receiver without it ----------------- */
/*   length: String only, floor: Double only, toInt: Double only;      */
/*   on any other receiver it is a forward extension method (EXTKW,    */
/*   UNKNOWN) - see type_member_* above                                 */

OK(impl_member_length_double, V("d", VAL_DOUBLE), (ID("d"), DOT, ID("length")),
   (VAR("d", VAL_DOUBLE), EXT("length", UNKNOWN)), UNKNOWN)
OK(impl_member_length_bool, V("b", VAL_BOOLEAN), (ID("b"), DOT, ID("length")),
   (VAR("b", VAL_BOOLEAN), EXT("length", UNKNOWN)), UNKNOWN)
OK(impl_member_floor_string, V("s", VAL_STRING), (ID("s"), DOT, ID("floor")),
   (VAR("s", VAL_STRING), EXT("floor", UNKNOWN)), UNKNOWN)
OK(impl_member_floor_unit, NOSYMS, (LP, RP, DOT, ID("floor")),
   (E_UNIT, EXT("floor", UNKNOWN)), UNKNOWN)
OK(impl_member_toint_bool, V("b", VAL_BOOLEAN), (ID("b"), DOT, ID("toInt")),
   (VAR("b", VAL_BOOLEAN), EXT("toInt", UNKNOWN)), UNKNOWN)
OK(impl_member_toint_unit, NOSYMS, (LP, RP, DOT, ID("toInt")),
   (E_UNIT, EXT("toInt", UNKNOWN)), UNKNOWN)
OK(impl_member_toint_int, V("x", VAL_INT), (ID("x"), DOT, ID("toInt")),
   (VAR("x", VAL_INT), EXT("toInt", UNKNOWN)), UNKNOWN)
/* the forward method's result spreads: x.floor + 1.5  ->  x ~floor 1.5 + */
OK(impl_member_forward_in_arith, V("x", VAL_INT),
   (ID("x"), DOT, ID("floor"), ADD, D(1.5)),
   (VAR("x", VAL_INT), EXT("floor", UNKNOWN), DB(1.5), OP(PLUS, UNKNOWN)),
   UNKNOWN)

/* --- built-in member name with an argument list -------------------- */
/* built-in members take no argument list, so s.length() / x.toString(1)
 * can only be extension methods, possibly defined later */
OK(impl_member_with_parens, V("s", VAL_STRING),
   (ID("s"), DOT, ID("length"), LP, RP),
   (VAR("s", VAL_STRING), EXT("length", UNKNOWN)), UNKNOWN)
OK(impl_member_tostring_with_arg, V("x", VAL_INT),
   (ID("x"), DOT, ID("toString"), LP, N(1), RP),
   (VAR("x", VAL_INT), I(1), EXT("toString", UNKNOWN)), UNKNOWN)

/* --- errors 2: comparisons do not chain --------------------------- */
/* ASSUMED (as implemented): relational and equality operators are not
 * associative, a second one of the same group is a syntax error */
ERR(impl_syntax_lt_chain, NOSYMS, (N(1), LT, N(2), LT, N(3)))
ERR(impl_syntax_le_gt_chain, NOSYMS, (N(1), LE, N(2), GT, N(0)))
ERR(impl_syntax_eq_chain, (V("a", VAL_BOOLEAN), V("b", VAL_BOOLEAN)),
    (ID("a"), EQ, ID("b"), EQ, TRUE_))

/* --- growth of the output in every path that appends -------------- */
/* (output_grows below covers binary operators only; INIT is 100)     */

/* asserts that exactly the items at `idx` carry impl_int_conversion */
static void check_flags_only(const size_t *idx, size_t n) {
  for (size_t i = 0; i < out.token_cnt; i++) {
    bool want = false;
    for (size_t k = 0; k < n; k++) {
      if (idx[k] == i) {
        want = true;
      }
    }
    ck_assert_msg(out.tokens[i].impl_int_conversion == want,
                  "item %zu: impl_int_conversion is %d, expected %d", i,
                  out.tokens[i].impl_int_conversion, want);
  }
}

/* s.toString.toString ... (150 members)  ->  151 items */
START_TEST(grow_members) {
  enum { MEMBERS = 150 };
  mock_sym_var("s", VAL_STRING);
  mock_push(ID("s"));
  for (int i = 0; i < MEMBERS; i++) {
    mock_push(DOT);
    mock_push(ID("toString"));
  }
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, MEMBERS + 1);
  ck_assert_int_eq(out.tokens[MEMBERS].identifier_type, VALMEM);
  check_type(VAL_STRING);
}
END_TEST

/* - - ... - 1 (150 unary minuses)  ->  151 items */
START_TEST(grow_uminus) {
  enum { NEGS = 150 };
  for (int i = 0; i < NEGS; i++) {
    mock_push(NEG);
  }
  mock_push(N(1));
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, NEGS + 1);
  ck_assert(out.tokens[NEGS].uminus);
  check_type(VAL_INT);
}
END_TEST

/* ! ! ... ! true (150 nots)  ->  151 items */
START_TEST(grow_nots) {
  enum { NOTS = 150 };
  for (int i = 0; i < NOTS; i++) {
    mock_push(NOT);
  }
  mock_push(TRUE_);
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, NOTS + 1);
  ck_assert_int_eq(out.tokens[NOTS].token.type, TYPE_NOT);
  check_type(VAL_BOOLEAN);
}
END_TEST

/* true && true && ... (150 operands)  ->  299 items */
START_TEST(grow_ands) {
  enum { OPERANDS = 150 };
  mock_push(TRUE_);
  for (int i = 1; i < OPERANDS; i++) {
    mock_push(AND);
    mock_push(TRUE_);
  }
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * OPERANDS - 1);
  ck_assert_int_eq(out.tokens[out.token_cnt - 1].token.type, TYPE_AND);
  check_type(VAL_BOOLEAN);
}
END_TEST

/* the argument end index survives the growth of the output:
 * f(1 + 1 + ... + 1, 2) with f(Double, Double), 60 ones
 *   ->  items 0..118 first argument (118 is its last '+'), 119 is 2,
 *       120 is f()  -> flags on 118 and 119 only */
START_TEST(grow_call_arg_conversion) {
  enum { ONES = 60 };
  mock_sym_func("f", VAL_DOUBLE, 2, VAL_DOUBLE, VAL_DOUBLE);
  mock_push(ID("f"));
  mock_push(LP);
  mock_push(N(1));
  for (int i = 1; i < ONES; i++) {
    mock_push(ADD);
    mock_push(N(1));
  }
  mock_push(COMMA);
  mock_push(N(2));
  mock_push(RP);
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * ONES + 1);
  ck_assert_int_eq(out.tokens[2 * ONES].identifier_type, FUNC);
  const size_t flagged[] = {2 * ONES - 2, 2 * ONES - 1};
  check_flags_only(flagged, 2);
  check_type(VAL_DOUBLE);
}
END_TEST

/* the same for an extension method: x.scale(1 + ... + 1), 60 ones
 *   ->  x, 119 argument items (last '+' at 119), ~scale at 120 */
START_TEST(grow_ext_arg_conversion) {
  enum { ONES = 60 };
  mock_sym_ext(VAL_INT, "scale", VAL_DOUBLE, 1, VAL_DOUBLE);
  mock_sym_var("x", VAL_INT);
  mock_push(ID("x"));
  mock_push(DOT);
  mock_push(ID("scale"));
  mock_push(LP);
  mock_push(N(1));
  for (int i = 1; i < ONES; i++) {
    mock_push(ADD);
    mock_push(N(1));
  }
  mock_push(RP);
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * ONES + 1);
  ck_assert_int_eq(out.tokens[2 * ONES].identifier_type, EXTKW);
  const size_t flagged[] = {2 * ONES - 1};
  check_flags_only(flagged, 1);
  check_type(VAL_DOUBLE);
}
END_TEST

/* left-operand conversion after growth: (1 + ... + 1) + 0.5, 60 ones
 *   ->  last '+' of the sum (item 118) is converted */
START_TEST(grow_left_operand_conversion) {
  enum { ONES = 60 };
  mock_push(LP);
  mock_push(N(1));
  for (int i = 1; i < ONES; i++) {
    mock_push(ADD);
    mock_push(N(1));
  }
  mock_push(RP);
  mock_push(ADD);
  mock_push(D(0.5));
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * ONES + 1);
  const size_t flagged[] = {2 * ONES - 2};
  check_flags_only(flagged, 1);
  check_type(VAL_DOUBLE);
}
END_TEST

/* An argument is parsed into its own buffer and then copied into the
 * caller's one, which grows only to the needed size. When the copy fills
 * the caller's buffer exactly (token_cnt == token_cap), the next item must
 * not be written past the end:
 *   x.scale(1 + ... + 1), 50 ones  ->  x + 99 argument items = 100 items,
 *   then ~scale at index 100 (run with ASan to see an overflow) */
START_TEST(grow_exact_cap_ext) {
  enum { ONES = 50 };
  mock_sym_ext(VAL_INT, "scale", VAL_DOUBLE, 1, VAL_DOUBLE);
  mock_sym_var("x", VAL_INT);
  mock_push(ID("x"));
  mock_push(DOT);
  mock_push(ID("scale"));
  mock_push(LP);
  mock_push(N(1));
  for (int i = 1; i < ONES; i++) {
    mock_push(ADD);
    mock_push(N(1));
  }
  mock_push(RP);
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * ONES + 1);
  ck_assert_int_eq(out.tokens[2 * ONES].identifier_type, EXTKW);
  const size_t flagged[] = {2 * ONES - 1};
  check_flags_only(flagged, 1);
  check_type(VAL_DOUBLE);
}
END_TEST

/* the same for a call and the operator after it:
 *   1 + f(1 + ... + 1), 50 ones, f(Int): Int
 *   ->  1, 99 argument items, f() at 100, + at 101; no flags, no uminus */
START_TEST(grow_exact_cap_call) {
  enum { ONES = 50 };
  mock_sym_func("f", VAL_INT, 1, VAL_INT);
  mock_push(N(1));
  mock_push(ADD);
  mock_push(ID("f"));
  mock_push(LP);
  mock_push(N(1));
  for (int i = 1; i < ONES; i++) {
    mock_push(ADD);
    mock_push(N(1));
  }
  mock_push(RP);
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * ONES + 2);
  ck_assert_int_eq(out.tokens[2 * ONES].identifier_type, FUNC);
  ck_assert_int_eq(out.tokens[2 * ONES + 1].identifier_type, LITERAL);
  ck_assert(!out.tokens[2 * ONES].uminus);
  ck_assert(!out.tokens[2 * ONES + 1].uminus);
  check_flags_only(NULL, 0);
  check_type(VAL_INT);
}
END_TEST

/* ================================================================== */
/* calling conventions of parse_expression                             */
/* ================================================================== */

/* entry with a lookahead token (caller already read `x` and `+`) */
START_TEST(lookahead_entry) {
  mock_sym_var("x", VAL_INT);
  token_t second = ADD;
  cur = ID("x");
  PUSH(N(1), LF, SENTINEL);
  int rc = call_parse(&cur, &second, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  exp_item_t exp[] = {VAR("x", VAL_INT), I(1), OP(PLUS, VAL_INT)};
  check_items(exp, 3, true);
  check_type(VAL_INT);
}
END_TEST

/* lookahead `(`: the identifier is a function (caller read `f` and `(`) */
START_TEST(lookahead_call) {
  mock_sym_func("f", VAL_DOUBLE, 1, VAL_DOUBLE);
  token_t second = LP;
  cur = ID("f");
  PUSH(N(1), RP, LF, SENTINEL);
  int rc = call_parse(&cur, &second, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  exp_item_t exp[] = {cv(I(1)), CALL("f", VAL_DOUBLE)};
  check_items(exp, 2, true);
  check_type(VAL_DOUBLE);
}
END_TEST

/* lookahead `.`: a member of the identifier (VALMEM) */
START_TEST(lookahead_member) {
  mock_sym_var("s", VAL_STRING);
  token_t second = DOT;
  cur = ID("s");
  PUSH(ID("length"), LF, SENTINEL);
  int rc = call_parse(&cur, &second, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  exp_item_t exp[] = {VAR("s", VAL_STRING), MEMBER("length", VAL_INT)};
  check_items(exp, 2, true);
  check_type(VAL_INT);
}
END_TEST

/* the symtable is consulted for identifiers (not guessed) */
START_TEST(lookup_happens) {
  mock_sym_var("x", VAL_DOUBLE);
  PUSH(ID("x"), LF, SENTINEL);
  parse_ok_until(LF);
  ck_assert_msg(mock_sym_lookups() >= 1, "symtable was never searched");
  check_type(VAL_DOUBLE);
}
END_TEST

/* literals do not need the symtable */
START_TEST(literals_need_no_lookup) {
  PUSH(N(1), ADD, D(2.5), MUL, LP, N(2), SUB, N(3), RP, LF, SENTINEL);
  parse_ok_until(LF);
  ck_assert_msg(mock_sym_lookups() == 0,
                "symtable searched %zu times for an expression without "
                "identifiers",
                mock_sym_lookups());
}
END_TEST

/* two parses in a row do not share output */
START_TEST(output_not_shared) {
  PUSH(N(1), ADD, N(2), LF, N(3), LF, SENTINEL);
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  ck_assert_int_eq(call_parse(&cur, NULL, &out), EXIT_SUCCESS);
  ck_assert_int_eq(out.token_cnt, 3);

  postfix_t second;
  memset(&second, 0, sizeof second);
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS); /* skip LF */
  ck_assert_int_eq(call_parse(&cur, NULL, &second), EXIT_SUCCESS);
  ck_assert_int_eq(second.token_cnt, 1);
  ck_assert_int_eq(second.tokens[0].token.att.integer, 3);
  ck_assert_int_eq(second.expr_type, VAL_INT);
  /* the first output is untouched */
  ck_assert_int_eq(out.token_cnt, 3);
  ck_assert_int_eq(out.tokens[2].token.type, TYPE_PLUS);
  free(second.tokens);
}
END_TEST

/* a long expression does not overflow the output (growth of tokens[]):
 * 1 + 1 + ... + 1 with 300 operands -> 599 items */
START_TEST(output_grows) {
  enum { OPERANDS = 300 };
  mock_push(N(1));
  for (int i = 1; i < OPERANDS; i++) {
    mock_push(ADD);
    mock_push(N(1));
  }
  mock_push(LF);
  mock_push(SENTINEL);
  parse_ok_until(LF);
  ck_assert_uint_eq(out.token_cnt, 2 * OPERANDS - 1);
  ck_assert_int_eq(out.tokens[out.token_cnt - 1].token.type, TYPE_PLUS);
  check_type(VAL_INT);
}
END_TEST

/* ================================================================== */
/* suite                                                               */
/* ================================================================== */

static Suite *semantic_suite(void) {
  Suite *s = suite_create("expression semantics");
  TCase *tc;

  tc = new_tcase(s, "terms", "base");
  T(term_int);
  T(term_double);
  T(term_string);
  T(term_unit);
  T(term_var_int);
  T(term_var_double);
  T(term_var_string);
  T(term_var_unit);
  T(term_var_outer_scope);
  T(term_var_shadowed);
  T(term_paren_var);

  tc = new_tcase(s, "arith", "base");
  T(arith_int_add);
  T(arith_int_sub);
  T(arith_double_mul);
  T(arith_int_div);
  T(arith_int_div_zero);
  T(arith_double_div);
  T(arith_concat);
  T(arith_concat_vars);
  T(arith_int_vars);
  T(arith_inner_types);

  tc = new_tcase(s, "conversion", "base");
  T(conv_left_literal);
  T(conv_right_literal);
  T(conv_sub);
  T(conv_mul);
  T(conv_div);
  T(conv_vars);
  T(conv_parenthesized_literal);
  T(conv_subexpression);
  T(conv_right_subexpression);
  T(conv_left_term_right_subexpression);
  T(conv_both_subexpressions);
  T(conv_after_int_sum);
  T(conv_chain);
  T(conv_int_div_then_double_div);
  T(conv_double_div_chain);
  T(conv_precedence);
  T(conv_two_products);
  T(conv_uminus_operand);
  T(conv_lt);
  T(conv_ge);
  T(conv_lt_of_sum);
  T(conv_eq);
  T(conv_ne);
  T(conv_none_int_eq);

  tc = new_tcase(s, "unary_minus", "base");
  T(uminus_int);
  T(uminus_double);
  T(uminus_twice);
  T(uminus_after_binary);
  T(uminus_of_subexpression);
  T(uminus_converted_right);

  tc = new_tcase(s, "relational", "base");
  T(rel_int_lt);
  T(rel_le);
  T(rel_gt_doubles);
  T(rel_strings_lt);
  T(rel_strings_ge);
  T(rel_strings_eq);
  T(rel_unit_eq);
  T(rel_unit_ne);
  T(rel_of_arith);
  T(rel_concat_eq);

  tc = new_tcase(s, "call", "base");
  T(call_no_args);
  T(call_read_line);
  T(call_read_double);
  T(call_term_args);
  T(call_builtin_substr);
  T(call_builtin_ord);
  T(call_builtin_chr);
  T(call_builtin_strlength_var);
  T(call_builtin_toint);
  T(call_returns_unit);
  T(call_unit_param);
  T(call_arg_int_to_double);
  T(call_arg_var_int_to_double);
  T(call_second_arg_converted);
  T(call_builtin_toint_of_int);
  T(call_print_string);
  T(call_print_unit);
  T(call_tostr_int);
  T(call_tostr_double_var);
  T(call_in_parens);
  T(call_arg_from_outer_scope);

  tc = new_tcase(s, "funexp", "FUNEXP");
  T(funexp_call_operand);
  T(funexp_expr_arg);
  T(funexp_nested);
  T(funexp_builtin_plus);
  T(funexp_call_converted);
  T(funexp_two_calls_converted);
  T(funexp_toint_div);
  T(funexp_arg_expr_converted);
  T(funexp_arg_double_expr);
  T(funexp_call_arg_converted);
  T(funexp_var_and_call);
  T(funexp_neg_call);
  T(funexp_call_compare);
  T(funexp_unit_call_eq);
  T(funexp_tostr_expr);
  T(funexp_spec_example);

  tc = new_tcase(s, "boolthen", "BOOLTHEN");
  T(bool_true);
  T(bool_false);
  T(bool_not);
  T(bool_var);
  T(bool_and_of_compare);
  T(bool_ne);
  T(bool_eq_of_compares);
  T(bool_not_compare_conv);
  T(bool_mixed);
  T(bool_tostr);

  tc = new_tcase(s, "boolthen_funexp", "BOOLTHEN FUNEXP");
  T(bool_read_boolean);
  T(bool_call_arg);

  tc = new_tcase(s, "valmem", "VALMEM");
  T(member_length);
  T(member_tostring_int);
  T(member_tostring_double);
  T(member_tostring_unit);
  T(member_toint);
  T(member_floor);
  T(member_chain);
  T(member_chain_tostring);
  T(member_of_parens);
  T(member_converted);
  T(member_double_times_int);
  T(member_toint_div);
  T(member_precedence);
  T(member_neg);

  tc = new_tcase(s, "valmem_funexp", "VALMEM FUNEXP");
  T(member_of_call);
  T(member_as_arg);

  tc = new_tcase(s, "valmem_boolthen", "VALMEM BOOLTHEN");
  T(member_tostring_bool);

  tc = new_tcase(s, "extkw", "EXTKW");
  T(ext_parameterless);
  T(ext_empty_list);
  T(ext_with_arg);
  T(ext_arg_converted);
  T(ext_result_converted);
  T(ext_on_parens);
  T(ext_chain);
  T(ext_as_arg);
  T(ext_overload_int);
  T(ext_overload_double);
  T(ext_on_string);
  T(ext_named_like_member);

  tc = new_tcase(s, "extkw_funexp", "EXTKW FUNEXP");
  T(ext_expr_arg);
  T(ext_on_call);

  tc = new_tcase(s, "extkw_valmem", "EXTKW VALMEM");
  T(ext_on_member);
  T(member_on_ext);

  tc = new_tcase(s, "paramlists", "PARAMLISTS");
  T(pl_parameterless);
  T(pl_parameterless_converted);
  T(pl_three_lists);
  T(pl_empty_first_list);
  T(pl_two_empty_lists);
  T(pl_conversion_per_list);
  T(pl_two_args_then_one);
  T(pl_parameterless_as_arg);

  tc = new_tcase(s, "paramlists_funexp", "PARAMLISTS FUNEXP");
  T(pl_in_arith);

  tc = new_tcase(s, "paramlists_extkw", "PARAMLISTS EXTKW");
  T(pl_ext_lists);

  tc = new_tcase(s, "conv_args", "base");
  T(conv_arg_both_converted);
  T(conv_arg_first_only);
  T(conv_arg_around_string);
  T(conv_arg_double_untouched);
  T(conv_arg_vars_mixed);
  T(conv_arg_parenthesized);
  T(conv_arg_and_result);
  T(conv_arg_call_not_flagged);

  tc = new_tcase(s, "conv_args_funexp", "FUNEXP");
  T(conv_arg_expr_first);
  T(conv_arg_term_after_expr);
  T(conv_arg_expr_second);
  T(conv_arg_expr_both);
  T(conv_arg_after_int_div);
  T(conv_arg_uminus);
  T(conv_arg_nested_both);
  T(conv_arg_call_then_term);
  T(conv_arg_call_in_expr);
  T(conv_arg_call_right_operand);

  tc = new_tcase(s, "conv_args_valmem", "VALMEM FUNEXP");
  T(conv_arg_member);
  T(conv_arg_member_then_term);

  tc = new_tcase(s, "conv_args_extkw", "EXTKW");
  T(conv_ext_arg_var);
  T(conv_ext_arg_double);
  T(conv_ext_arg_ext);
  T(conv_ext_arg_in_chain);
  T(conv_ext_arg_then_arith);
  T(conv_ext_arg_right_operand);
  T(conv_ext_second_arg);
  T(conv_ext_both_args);
  T(conv_ext_double_receiver);

  tc = new_tcase(s, "conv_args_extkw_funexp", "EXTKW FUNEXP");
  T(conv_ext_expr_arg);
  T(conv_ext_double_expr_arg);
  T(conv_ext_call_arg);
  T(conv_ext_expr_args_second);
  T(conv_ext_inside_call_arg);

  tc = new_tcase(s, "conv_args_paramlists", "PARAMLISTS");
  T(conv_pl_second_list);
  T(conv_pl_two_args_then_one);
  T(conv_pl_after_empty_list);
  T(conv_pl_parameterless_arg);

  tc = new_tcase(s, "conv_args_paramlists_funexp", "PARAMLISTS FUNEXP");
  T(conv_pl_expr_arg);
  T(conv_pl_expr_second_list);

  tc = new_tcase(s, "conv_args_paramlists_extkw", "PARAMLISTS EXTKW");
  T(conv_pl_ext_lists);
  T(conv_pl_ext_second_list);

  tc = new_tcase(s, "end", "base");
  T(end_then_boolean);
  T(end_do_boolean);

  tc = new_tcase(s, "end_control", "CONTROL");
  T(end_else_branch);
  T(end_range_from);
  T(end_range_until);
  T(end_range_to_by);
  T(end_range_step);
  T(end_range_double_bound);
  T(end_guard);
  T(end_range_word_not_looked_up);

  tc = new_tcase(s, "forward", "base");
  T(undef_var);
  T(undef_var_in_expr);
  T(undef_var_in_parens);
  T(undef_func);
  T(undef_func_in_arg);
  T(fwd_call_args_unconverted);

  tc = new_tcase(s, "forward_funexp", "FUNEXP");
  T(undef_func_in_expr);
  T(fwd_call_expr_arg);
  T(fwd_call_nested);
  T(fwd_known_func_mixed_args);
  T(fwd_plus_double);
  T(fwd_int_times_unknown);
  T(fwd_string_plus_unknown);
  T(fwd_spreads);
  T(fwd_known_part_converted);
  T(fwd_uminus);
  T(fwd_lt);
  T(fwd_sum_lt_double);
  T(fwd_eq_unit);

  tc = new_tcase(s, "forward_paramlists", "PARAMLISTS");
  T(fwd_call_two_lists);

  tc = new_tcase(s, "forward_member", "VALMEM EXTKW");
  T(undef_member);
  T(type_member_length_int);
  T(type_member_toint_string);
  T(type_member_floor_int);
  T(type_member_length_unit);
  T(type_member_chain_wrong);
  T(impl_member_length_double);
  T(impl_member_floor_string);
  T(impl_member_floor_unit);
  T(impl_member_toint_unit);
  T(impl_member_toint_int);
  T(impl_member_forward_in_arith);
  T(impl_member_with_parens);
  T(impl_member_tostring_with_arg);

  tc = new_tcase(s, "forward_member_boolthen", "VALMEM EXTKW BOOLTHEN");
  T(type_member_floor_bool);
  T(impl_member_length_bool);
  T(impl_member_toint_bool);

  tc = new_tcase(s, "forward_extkw", "EXTKW");
  T(undef_ext_method);
  T(undef_ext_with_args);
  T(undef_ext_wrong_receiver);
  T(undef_ext_called_as_function);
  T(fwd_ext_args_unconverted);
  T(fwd_ext_ne);

  tc = new_tcase(s, "forward_extkw_funexp", "EXTKW FUNEXP");
  T(fwd_known_ext_unknown_arg);
  T(fwd_receiver_ext);

  tc = new_tcase(s, "forward_valmem_funexp", "VALMEM FUNEXP");
  T(fwd_receiver_tostring);

  tc = new_tcase(s, "forward_boolthen", "BOOLTHEN FUNEXP");
  T(fwd_eq_true);
  T(fwd_not);
  T(fwd_and);
  T(fwd_or_two_unknown);

  tc = new_tcase(s, "err_forward", "FUNEXP");
  T_EXIT(fwd_err_known_func_count, SEM_ERR_ARGS);
  T_EXIT(fwd_err_known_func_other_arg, SEM_ERR_ARGS);
  T_EXIT(fwd_err_plus_unit, SEM_ERR_COMP);
  T_EXIT(fwd_err_unit_le, SEM_ERR_COMP);

  tc = new_tcase(s, "err_forward_boolthen", "BOOLTHEN FUNEXP");
  T_EXIT(fwd_err_and_int, SEM_ERR_COMP);
  T_EXIT(fwd_err_string_or, SEM_ERR_COMP);
  T_EXIT(fwd_err_plus_bool, SEM_ERR_COMP);
  T_EXIT(fwd_err_bool_mul, SEM_ERR_COMP);
  T_EXIT(fwd_err_lt_bool, SEM_ERR_COMP);
  T_EXIT(fwd_err_not_unknown_plus, SEM_ERR_COMP);
  T_EXIT(fwd_err_not_unknown_lt, SEM_ERR_COMP);
  T_EXIT(fwd_err_lt_result_plus, SEM_ERR_COMP);
  T(fwd_not_and_unknown);

  tc = new_tcase(s, "forward_review", "FUNEXP");
  T(fwd_string_lt_unknown);
  T(fwd_unknown_ge_string);
  T(fwd_unknown_eq_string);
  T_EXIT(fwd_err_string_mul, SEM_ERR_COMP);
  T_EXIT(fwd_err_unknown_sub_string, SEM_ERR_COMP);

  tc = new_tcase(s, "spec_contextual_ids", "base");
  T(spec_id_named_by);
  T(spec_id_named_to);
  T(spec_id_named_until_arg);

  tc = new_tcase(s, "spec_syntax", "base");
  T_EXIT(spec_syntax_ne_eq_chain, SYNTAX_ERR);
  T_EXIT(spec_syntax_eq_ne_chain, SYNTAX_ERR);
  T_EXIT(spec_syntax_ge_le_chain, SYNTAX_ERR);

  tc = new_tcase(s, "spec_conv", "base");
  T(spec_conv_uminus_var);
  T(spec_conv_uminus_right);

  tc = new_tcase(s, "spec_conv_paramlists", "PARAMLISTS");
  T(spec_conv_parameterless_func);

  tc = new_tcase(s, "spec_valmem", "VALMEM");
  T(spec_member_tostring_unit);
  T(spec_member_chain_literal);

  tc = new_tcase(s, "spec_valmem_boolthen", "VALMEM BOOLTHEN");
  T(spec_member_tostring_bool);

  tc = new_tcase(s, "spec_err_args", "FUNEXP");
  T_EXIT(spec_err_arg_expr_type, SEM_ERR_COMP);
  T_EXIT(spec_err_fwd_arg_expr_type, SEM_ERR_COMP);

  tc = new_tcase(s, "spec_err_args_extkw", "EXTKW BOOLTHEN");
  T_EXIT(spec_err_ext_arg_expr_type, SEM_ERR_COMP);

  tc = new_tcase(s, "forward_review_valmem", "VALMEM EXTKW FUNEXP");
  T(fwd_receiver_length);
  T(fwd_receiver_tostring_length);

  tc = new_tcase(s, "err_undefined", "base");
  T_EXIT(undef_call_of_var, SEM_ERR_UNDEF);

  tc = new_tcase(s, "err_args", "base");
  T_EXIT(args_too_few, SEM_ERR_ARGS);
  T_EXIT(args_too_many, SEM_ERR_ARGS);
  T_EXIT(args_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_double_for_int, SEM_ERR_ARGS);
  T_EXIT(args_var_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_second_wrong, SEM_ERR_ARGS);
  T_EXIT(args_unit_for_int, SEM_ERR_ARGS);
  T_EXIT(args_int_for_unit, SEM_ERR_ARGS);
  T_EXIT(args_builtin_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_builtin_toint_string, SEM_ERR_ARGS);
  T_EXIT(args_builtin_chr_double, SEM_ERR_ARGS);
  T_EXIT(args_builtin_substr_too_few, SEM_ERR_ARGS);
  T_EXIT(args_builtin_readint_with_arg, SEM_ERR_ARGS);
  T_EXIT(args_builtin_print_none, SEM_ERR_ARGS);
  T_EXIT(args_builtin_print_two, SEM_ERR_ARGS);
  T_EXIT(args_builtin_tostr_two, SEM_ERR_ARGS);
  T_EXIT(args_missing_list, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_args_funexp", "FUNEXP");
  T_EXIT(args_expr_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_double_expr_for_int, SEM_ERR_ARGS);
  T_EXIT(args_double_call_for_int, SEM_ERR_ARGS);
  T_EXIT(args_nested_count, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_args_boolthen", "BOOLTHEN");
  T_EXIT(args_bool_for_int, SEM_ERR_ARGS);
  T_EXIT(args_int_for_bool, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_args_extkw", "EXTKW");
  T_EXIT(args_ext_too_few, SEM_ERR_ARGS);
  T_EXIT(args_ext_too_many, SEM_ERR_ARGS);
  T_EXIT(args_ext_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_ext_double_for_int, SEM_ERR_ARGS);
  T_EXIT(args_ext_parameterless_with_parens, SEM_ERR_ARGS);
  T_EXIT(args_ext_empty_list_without_parens, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_args_paramlists", "PARAMLISTS");
  T_EXIT(args_pl_parameterless_with_parens, SEM_ERR_ARGS);
  T_EXIT(args_pl_missing_last_list, SEM_ERR_ARGS);
  T_EXIT(args_pl_extra_list, SEM_ERR_ARGS);
  T_EXIT(args_pl_wrong_count_in_list, SEM_ERR_ARGS);
  T_EXIT(args_pl_wrong_type_second_list, SEM_ERR_ARGS);
  T_EXIT(args_pl_empty_list_skipped, SEM_ERR_ARGS);
  T_EXIT(args_pl_empty_list_filled, SEM_ERR_ARGS);
  T_EXIT(args_pl_ordinary_two_lists, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_args_paramlists_extkw", "PARAMLISTS EXTKW");
  T_EXIT(args_pl_ext_missing_list, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_type", "base");
  T_EXIT(type_int_plus_string, SEM_ERR_COMP);
  T_EXIT(type_string_plus_int, SEM_ERR_COMP);
  T_EXIT(type_string_plus_double, SEM_ERR_COMP);
  T_EXIT(type_string_minus, SEM_ERR_COMP);
  T_EXIT(type_string_mul, SEM_ERR_COMP);
  T_EXIT(type_string_div, SEM_ERR_COMP);
  T_EXIT(type_uminus_string, SEM_ERR_COMP);
  T_EXIT(type_uminus_unit, SEM_ERR_COMP);
  T_EXIT(type_lt_int_string, SEM_ERR_COMP);
  T_EXIT(type_eq_int_string, SEM_ERR_COMP);
  T_EXIT(type_eq_unit_int, SEM_ERR_COMP);
  T_EXIT(type_lt_units, SEM_ERR_COMP);
  T_EXIT(type_unit_plus, SEM_ERR_COMP);
  T_EXIT(type_units_plus, SEM_ERR_COMP);
  T_EXIT(type_var_string_plus_int, SEM_ERR_COMP);
  T_EXIT(type_var_unit_lt, SEM_ERR_COMP);
  T_EXIT(type_nested, SEM_ERR_COMP);
  T_EXIT(type_string_plus_subexpression, SEM_ERR_COMP);
  T_EXIT(type_string_plus_product, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_funexp", "FUNEXP");
  T_EXIT(type_unit_call_plus, SEM_ERR_COMP);
  T_EXIT(type_string_call_minus, SEM_ERR_COMP);
  T_EXIT(type_print_result_plus, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_boolthen", "BOOLTHEN");
  T_EXIT(type_not_int, SEM_ERR_COMP);
  T_EXIT(type_not_string, SEM_ERR_COMP);
  T_EXIT(type_and_int, SEM_ERR_COMP);
  T_EXIT(type_or_string, SEM_ERR_COMP);
  T_EXIT(type_and_compare_and_int, SEM_ERR_COMP);
  T_EXIT(type_bool_plus, SEM_ERR_COMP);
  T_EXIT(type_bool_lt, SEM_ERR_COMP);
  T_EXIT(type_uminus_bool, SEM_ERR_COMP);
  T_EXIT(type_eq_bool_int, SEM_ERR_COMP);
  T_EXIT(type_eq_bool_unit, SEM_ERR_COMP);
  T_EXIT(type_not_precedence, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_valmem", "VALMEM");
  T_EXIT(type_member_result, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_extkw", "EXTKW");
  T_EXIT(type_ext_result, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_paramlists", "PARAMLISTS");
  T_EXIT(type_pl_result, SEM_ERR_COMP);

  tc = new_tcase(s, "impl_conversion", "base");
  T(impl_int_plus_neg_double);

  tc = new_tcase(s, "impl_conversion_funexp", "FUNEXP");
  T(impl_arg_starts_with_paren);

  tc = new_tcase(s, "impl_conversion_valmem", "VALMEM");
  T(impl_uminus_member_converted);

  tc = new_tcase(s, "impl_conversion_extkw", "EXTKW VALMEM");
  T(impl_ext_plus_member);

  tc = new_tcase(s, "impl_conversion_extkw_funexp", "EXTKW");
  T(impl_ext_args_times_parens);
  T(impl_compare_multi_item_sides);

  tc = new_tcase(s, "impl_boolthen", "BOOLTHEN");
  T(impl_not_not);
  T(impl_not_then_eq);
  T(impl_and_not);
  T(impl_or_and_precedence);

  tc = new_tcase(s, "impl_boolthen_funexp", "BOOLTHEN FUNEXP");
  T(impl_not_as_arg);

  tc = new_tcase(s, "impl_valmem", "VALMEM");
  T(impl_member_chain_three);
  T(impl_member_of_double_parens);

  tc = new_tcase(s, "impl_extkw", "EXTKW");
  T(impl_ext_chain_parameterless);
  T(impl_ext_on_double_subexpr);

  tc = new_tcase(s, "impl_extkw_boolthen", "EXTKW BOOLTHEN");
  T(impl_ext_on_boolean);

  tc = new_tcase(s, "impl_err_type", "base");
  T_EXIT(impl_type_string_mul_string, SEM_ERR_COMP);
  T_EXIT(impl_type_string_lt_double, SEM_ERR_COMP);

  tc = new_tcase(s, "impl_err_type_boolthen", "BOOLTHEN");
  T_EXIT(impl_type_not_double, SEM_ERR_COMP);
  T_EXIT(impl_type_not_unit, SEM_ERR_COMP);
  T_EXIT(impl_type_not_double_var, SEM_ERR_COMP);
  T_EXIT(impl_type_bool_plus_bool, SEM_ERR_COMP);
  T_EXIT(impl_type_bool_minus_bool, SEM_ERR_COMP);
  T_EXIT(impl_type_bool_mul_bool, SEM_ERR_COMP);
  T_EXIT(impl_type_bool_div_bool, SEM_ERR_COMP);
  T_EXIT(impl_type_bool_le, SEM_ERR_COMP);

  tc = new_tcase(s, "impl_err_type_extkw", "EXTKW BOOLTHEN");
  T_EXIT(impl_type_not_ext_int, SEM_ERR_COMP);
  T_EXIT(impl_type_and_ext_int, SEM_ERR_COMP);

  tc = new_tcase(s, "impl_err_type_extkw_base", "EXTKW");
  T_EXIT(impl_type_ext_string_lt_int, SEM_ERR_COMP);

  tc = new_tcase(s, "impl_err_syntax", "base");
  T_EXIT(impl_syntax_lt_chain, SYNTAX_ERR);
  T_EXIT(impl_syntax_le_gt_chain, SYNTAX_ERR);

  tc = new_tcase(s, "impl_err_syntax_boolthen", "BOOLTHEN");
  T_EXIT(impl_syntax_eq_chain, SYNTAX_ERR);

  tc = new_tcase(s, "impl_grow", "base");
  T(grow_uminus);
  T(grow_call_arg_conversion);
  T(grow_left_operand_conversion);
  T(grow_exact_cap_call);

  tc = new_tcase(s, "impl_grow_valmem", "VALMEM");
  T(grow_members);

  tc = new_tcase(s, "impl_grow_boolthen", "BOOLTHEN");
  T(grow_nots);
  T(grow_ands);

  tc = new_tcase(s, "impl_grow_extkw", "EXTKW");
  T(grow_ext_arg_conversion);
  T(grow_exact_cap_ext);

  tc = new_tcase(s, "contract", "base");
  T(lookahead_entry);
  T(lookahead_call);
  T(lookup_happens);
  T(literals_need_no_lookup);
  T(output_not_shared);
  T(output_grows);

  tc = new_tcase(s, "contract_valmem", "VALMEM");
  T(lookahead_member);

  return s;
}

int main(void) { return run_suite(semantic_suite()); }

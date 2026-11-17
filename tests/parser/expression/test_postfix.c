/**
 * @file tests/parser/expression/test_postfix.c
 * @brief TDD tests of the postfix ORDER produced by parse_expression().
 *
 *     int parse_expression(token_t *next_token, token_t *lookahead_token,
 *                          postfix_t *output);
 *
 * Checked for every item:
 *   - position in output->tokens (postfix / reverse Polish order),
 *   - token type and value (literals, identifier names, operators),
 *   - identifier_type: LITERAL for literals and variables, FUNC for a call,
 *     VALMEM for a built-in member, EXTKW for an extension method,
 *   - uminus for TYPE_MINUS.
 * Item types, implicit conversions and errors are in test_semantic.c.
 *
 * Postfix rules (shared with test_semantic.c):
 *   - parentheses never appear in the postfix; () alone is one TYPE_UNIT item
 *   - a call is one FUNC item AFTER all its arguments, left to right, across
 *     all argument lists (PARAMLISTS): add(a)(b)(c) -> a b c add()
 *   - a parameterless function (PARAMLISTS) is a FUNC item: answer -> answer()
 *   - a member is one VALMEM item after its receiver: s.length -> s .length
 *   - an extension method is one EXTKW item after its receiver and then its
 *     arguments: x.plus(1) -> x 1 ~plus; the item carries the method name
 *     ("plus"), not the symtable key
 *
 * Every identifier is declared in the mocked symtable, so the expressions are
 * also semantically valid.
 *
 * Tags: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW PARAMLISTS, e.g.
 *     make test-postfix EXCLUDE="EXTKW PARAMLISTS"
 *     make test-postfix CASE=pf_extkw
 */

#include "expr_test_common.h"

/* PF(name, symbols, (input...), (expected postfix...)); input ends with LF */
#define PF(name, syms, input, expected)                                        \
  PF_UNTIL(name, syms, LF, input, expected)

/* PF_UNTIL(name, symbols, follow token, (input...), (expected...)) */
#define PF_UNTIL(name, syms, follow, input, expected)                          \
  START_TEST(name) {                                                           \
    syms;                                                                      \
    PUSH(UNPAREN input, follow, SENTINEL);                                     \
    parse_ok_until(follow);                                                    \
    exp_item_t exp_[] = {UNPAREN expected};                                    \
    check_items(exp_, sizeof exp_ / sizeof exp_[0], false);                    \
  }                                                                            \
  END_TEST

/* types do not matter in this suite; a placeholder keeps the lines short */
#define NA VAL_INT

/* ================================================================== */
/* terms                                                               */
/* ================================================================== */

PF(pf_int, NOSYMS, (N(42)), (I(42)))
PF(pf_double, NOSYMS, (D(1.5)), (DB(1.5)))
PF(pf_string, NOSYMS, (S("abc")), (ST("abc")))
PF(pf_true, NOSYMS, (TRUE_), (E_TRUE))
PF(pf_false, NOSYMS, (FALSE_), (E_FALSE))
PF(pf_unit, NOSYMS, (LP, RP), (E_UNIT))
PF(pf_var, V("x", VAL_INT), (ID("x")), (VAR("x", NA)))
PF(pf_paren_int, NOSYMS, (LP, N(7), RP), (I(7)))
PF(pf_triple_paren_var, V("x", VAL_INT), (LP, LP, LP, ID("x"), RP, RP, RP),
   (VAR("x", NA)))

/* ================================================================== */
/* binary arithmetic, associativity, precedence                       */
/* ================================================================== */

PF(pf_add, NOSYMS, (N(1), ADD, N(2)), (I(1), I(2), OP(PLUS, NA)))
PF(pf_sub, NOSYMS, (N(1), SUB, N(2)), (I(1), I(2), OP(MINUS, NA)))
PF(pf_mul, NOSYMS, (N(1), MUL, N(2)), (I(1), I(2), OP(MUL, NA)))
PF(pf_div, NOSYMS, (N(1), DIV, N(2)), (I(1), I(2), OP(DIV, NA)))
PF(pf_concat, NOSYMS, (S("a"), ADD, S("b")), (ST("a"), ST("b"), OP(PLUS, NA)))
PF(pf_vars, (V("x", VAL_INT), V("y", VAL_INT)), (ID("x"), MUL, ID("y")),
   (VAR("x", NA), VAR("y", NA), OP(MUL, NA)))

/* 1 - 2 - 3  ->  1 2 - 3 - */
PF(pf_sub_left_assoc, NOSYMS, (N(1), SUB, N(2), SUB, N(3)),
   (I(1), I(2), OP(MINUS, NA), I(3), OP(MINUS, NA)))
/* 8 / 4 / 2  ->  8 4 / 2 / */
PF(pf_div_left_assoc, NOSYMS, (N(8), DIV, N(4), DIV, N(2)),
   (I(8), I(4), OP(DIV, NA), I(2), OP(DIV, NA)))
/* 1 + 2 - 3  ->  1 2 + 3 - */
PF(pf_add_sub_left_assoc, NOSYMS, (N(1), ADD, N(2), SUB, N(3)),
   (I(1), I(2), OP(PLUS, NA), I(3), OP(MINUS, NA)))
/* 6 * 3 / 2  ->  6 3 * 2 / */
PF(pf_mul_div_left_assoc, NOSYMS, (N(6), MUL, N(3), DIV, N(2)),
   (I(6), I(3), OP(MUL, NA), I(2), OP(DIV, NA)))

/* 1 + 2 * 3  ->  1 2 3 * + */
PF(pf_add_mul, NOSYMS, (N(1), ADD, N(2), MUL, N(3)),
   (I(1), I(2), I(3), OP(MUL, NA), OP(PLUS, NA)))
/* 1 * 2 + 3  ->  1 2 * 3 + */
PF(pf_mul_add, NOSYMS, (N(1), MUL, N(2), ADD, N(3)),
   (I(1), I(2), OP(MUL, NA), I(3), OP(PLUS, NA)))
/* 1 - 6 / 2  ->  1 6 2 / - */
PF(pf_sub_div, NOSYMS, (N(1), SUB, N(6), DIV, N(2)),
   (I(1), I(6), I(2), OP(DIV, NA), OP(MINUS, NA)))
/* 1 + 2 * 3 - 4 / 2  ->  1 2 3 * + 4 2 / - */
PF(pf_mixed_arith, NOSYMS,
   (N(1), ADD, N(2), MUL, N(3), SUB, N(4), DIV, N(2)),
   (I(1), I(2), I(3), OP(MUL, NA), OP(PLUS, NA), I(4), I(2), OP(DIV, NA),
    OP(MINUS, NA)))

/* ================================================================== */
/* parentheses                                                         */
/* ================================================================== */

/* (1 + 2) * 3  ->  1 2 + 3 * */
PF(pf_parens_left, NOSYMS, (LP, N(1), ADD, N(2), RP, MUL, N(3)),
   (I(1), I(2), OP(PLUS, NA), I(3), OP(MUL, NA)))
/* 1 * (2 + 3)  ->  1 2 3 + * */
PF(pf_parens_right, NOSYMS, (N(1), MUL, LP, N(2), ADD, N(3), RP),
   (I(1), I(2), I(3), OP(PLUS, NA), OP(MUL, NA)))
/* 1 - (2 - 3)  ->  1 2 3 - - */
PF(pf_parens_right_assoc, NOSYMS, (N(1), SUB, LP, N(2), SUB, N(3), RP),
   (I(1), I(2), I(3), OP(MINUS, NA), OP(MINUS, NA)))
/* (1 + 2) * (3 - 4)  ->  1 2 + 3 4 - * */
PF(pf_parens_both, NOSYMS,
   (LP, N(1), ADD, N(2), RP, MUL, LP, N(3), SUB, N(4), RP),
   (I(1), I(2), OP(PLUS, NA), I(3), I(4), OP(MINUS, NA), OP(MUL, NA)))
/* ((1 + 2)) -> 1 2 + */
PF(pf_double_parens, NOSYMS, (LP, LP, N(1), ADD, N(2), RP, RP),
   (I(1), I(2), OP(PLUS, NA)))
/* 1 * ((2 + 3) * 4)  ->  1 2 3 + 4 * * */
PF(pf_nested_parens, NOSYMS,
   (N(1), MUL, LP, LP, N(2), ADD, N(3), RP, MUL, N(4), RP),
   (I(1), I(2), I(3), OP(PLUS, NA), I(4), OP(MUL, NA), OP(MUL, NA)))

/* ================================================================== */
/* relational                                                          */
/* ================================================================== */

PF(pf_lt, NOSYMS, (N(1), LT, N(2)), (I(1), I(2), OP(LT, NA)))
PF(pf_le, NOSYMS, (N(1), LE, N(2)), (I(1), I(2), OP(LEQ, NA)))
PF(pf_gt, NOSYMS, (N(1), GT, N(2)), (I(1), I(2), OP(GT, NA)))
PF(pf_ge, NOSYMS, (N(1), GE, N(2)), (I(1), I(2), OP(GEQ, NA)))
PF(pf_eq, NOSYMS, (N(1), EQ, N(2)), (I(1), I(2), OP(EQ, NA)))
PF(pf_ne, NOSYMS, (N(1), NE, N(2)), (I(1), I(2), OP(NEQ, NA)))
/* 1 + 2 < 3 * 4  ->  1 2 + 3 4 * < */
PF(pf_arith_then_lt, NOSYMS, (N(1), ADD, N(2), LT, N(3), MUL, N(4)),
   (I(1), I(2), OP(PLUS, NA), I(3), I(4), OP(MUL, NA), OP(LT, NA)))
/* "a" + "b" == "ab"  ->  "a" "b" + "ab" == */
PF(pf_concat_then_eq, NOSYMS, (S("a"), ADD, S("b"), EQ, S("ab")),
   (ST("a"), ST("b"), OP(PLUS, NA), ST("ab"), OP(EQ, NA)))

/* ================================================================== */
/* unary minus (right associative, highest priority)                  */
/* ================================================================== */

/* -5  ->  5 -u */
PF(pf_neg, NOSYMS, (NEG, N(5)), (I(5), UMINUS_(NA)))
/* - -5  ->  5 -u -u */
PF(pf_neg_neg, NOSYMS, (NEG, NEG, N(5)), (I(5), UMINUS_(NA), UMINUS_(NA)))
/* 1 - -2  ->  1 2 -u - */
PF(pf_sub_neg, NOSYMS, (N(1), SUB, NEG, N(2)),
   (I(1), I(2), UMINUS_(NA), OP(MINUS, NA)))
/* -1 * 2  ->  1 -u 2 * */
PF(pf_neg_mul, NOSYMS, (NEG, N(1), MUL, N(2)),
   (I(1), UMINUS_(NA), I(2), OP(MUL, NA)))
/* 2 * -1  ->  2 1 -u * */
PF(pf_mul_neg, NOSYMS, (N(2), MUL, NEG, N(1)),
   (I(2), I(1), UMINUS_(NA), OP(MUL, NA)))
/* -(1 + 2)  ->  1 2 + -u */
PF(pf_neg_parens, NOSYMS, (NEG, LP, N(1), ADD, N(2), RP),
   (I(1), I(2), OP(PLUS, NA), UMINUS_(NA)))
/* (-1)  ->  1 -u */
PF(pf_paren_neg, NOSYMS, (LP, NEG, N(1), RP), (I(1), UMINUS_(NA)))
/* -x - y  ->  x -u y - */
PF(pf_neg_var_sub, (V("x", VAL_INT), V("y", VAL_INT)),
   (NEG, ID("x"), SUB, ID("y")),
   (VAR("x", NA), UMINUS_(NA), VAR("y", NA), OP(MINUS, NA)))

/* ================================================================== */
/* base: function call as the whole expression                         */
/* ================================================================== */

/* readInt()  ->  readInt() */
PF(pf_call_no_args, BUILTINS, (ID("readInt"), LP, RP), (CALL("readInt", NA)))
/* f(1, x)  ->  1 x f() */
PF(pf_call_term_args, (F("f", VAL_INT, 2, VAL_INT, VAL_INT), V("x", VAL_INT)),
   (ID("f"), LP, N(1), COMMA, ID("x"), RP),
   (I(1), VAR("x", NA), CALL("f", NA)))
/* subStr("abc", 0, 2)  ->  "abc" 0 2 subStr() */
PF(pf_call_three_args, BUILTINS,
   (ID("subStr"), LP, S("abc"), COMMA, N(0), COMMA, N(2), RP),
   (ST("abc"), I(0), I(2), CALL("subStr", NA)))
/* print(())  ->  () print() */
PF(pf_call_unit_arg, BUILTINS, (ID("print"), LP, LP, RP, RP),
   (E_UNIT, CALL("print", NA)))
/* (readInt())  ->  readInt() */
PF(pf_call_in_parens, BUILTINS, (LP, ID("readInt"), LP, RP, RP),
   (CALL("readInt", NA)))
/* trailing comma before ')' on a new line: f(1, 2,\n)  ->  1 2 f() */
PF(pf_call_trailing_comma, F("f", VAL_INT, 2, VAL_INT, VAL_INT),
   (ID("f"), LP, N(1), COMMA, N(2), COMMA, on_new_line(RP)),
   (I(1), I(2), CALL("f", NA)))

/* ================================================================== */
/* FUNEXP: calls inside expressions, expression arguments             */
/* ================================================================== */

/* 2 * f(3)  ->  2 3 f() * */
PF(pf_fx_call_right_operand, F("f", VAL_INT, 1, VAL_INT),
   (N(2), MUL, ID("f"), LP, N(3), RP),
   (I(2), I(3), CALL("f", NA), OP(MUL, NA)))
/* f(3) * 2  ->  3 f() 2 * */
PF(pf_fx_call_left_operand, F("f", VAL_INT, 1, VAL_INT),
   (ID("f"), LP, N(3), RP, MUL, N(2)),
   (I(3), CALL("f", NA), I(2), OP(MUL, NA)))
/* f(1) + g(2)  ->  1 f() 2 g() + */
PF(pf_fx_two_calls, (F("f", VAL_INT, 1, VAL_INT), F("g", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, N(1), RP, ADD, ID("g"), LP, N(2), RP),
   (I(1), CALL("f", NA), I(2), CALL("g", NA), OP(PLUS, NA)))
/* f(1 + 2, 3)  ->  1 2 + 3 f() */
PF(pf_fx_expr_arg, F("f", VAL_INT, 2, VAL_INT, VAL_INT),
   (ID("f"), LP, N(1), ADD, N(2), COMMA, N(3), RP),
   (I(1), I(2), OP(PLUS, NA), I(3), CALL("f", NA)))
/* f(1, 2 * 3)  ->  1 2 3 * f() */
PF(pf_fx_expr_second_arg, F("f", VAL_INT, 2, VAL_INT, VAL_INT),
   (ID("f"), LP, N(1), COMMA, N(2), MUL, N(3), RP),
   (I(1), I(2), I(3), OP(MUL, NA), CALL("f", NA)))
/* f(g(1))  ->  1 g() f() */
PF(pf_fx_nested, (F("f", VAL_INT, 1, VAL_INT), F("g", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("g"), LP, N(1), RP, RP),
   (I(1), CALL("g", NA), CALL("f", NA)))
/* f(g(h(1)))  ->  1 h() g() f() */
PF(pf_fx_nested_deep,
   (F("f", VAL_INT, 1, VAL_INT), F("g", VAL_INT, 1, VAL_INT),
    F("h", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("g"), LP, ID("h"), LP, N(1), RP, RP, RP),
   (I(1), CALL("h", NA), CALL("g", NA), CALL("f", NA)))
/* f(g(1), h(2))  ->  1 g() 2 h() f() */
PF(pf_fx_two_call_args,
   (F("f", VAL_INT, 2, VAL_INT, VAL_INT), F("g", VAL_INT, 1, VAL_INT),
    F("h", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("g"), LP, N(1), RP, COMMA, ID("h"), LP, N(2), RP, RP),
   (I(1), CALL("g", NA), I(2), CALL("h", NA), CALL("f", NA)))
/* -f(1)  ->  1 f() -u */
PF(pf_fx_neg_call, F("f", VAL_INT, 1, VAL_INT), (NEG, ID("f"), LP, N(1), RP),
   (I(1), CALL("f", NA), UMINUS_(NA)))
/* 2 * factorial(readInt() + 1)  (example from the specification) */
PF(pf_fx_spec_example, (BUILTINS, F("factorial", VAL_INT, 1, VAL_INT)),
   (N(2), MUL, ID("factorial"), LP, ID("readInt"), LP, RP, ADD, N(1), RP),
   (I(2), CALL("readInt", NA), I(1), OP(PLUS, NA), CALL("factorial", NA),
    OP(MUL, NA)))
/* the outer output is not polluted by the nested parses:
 * x + f(y) * 2  ->  x y f() 2 * + */
PF(pf_fx_call_in_middle,
   (V("x", VAL_INT), V("y", VAL_INT), F("f", VAL_INT, 1, VAL_INT)),
   (ID("x"), ADD, ID("f"), LP, ID("y"), RP, MUL, N(2)),
   (VAR("x", NA), VAR("y", NA), CALL("f", NA), I(2), OP(MUL, NA), OP(PLUS, NA)))

/* ================================================================== */
/* BOOLTHEN                                                            */
/* ================================================================== */

/* 1 < 2 && 3 < 4  ->  1 2 < 3 4 < && */
PF(pf_bool_and_of_compares, NOSYMS, (N(1), LT, N(2), AND, N(3), LT, N(4)),
   (I(1), I(2), OP(LT, NA), I(3), I(4), OP(LT, NA), OP(AND, NA)))
/* true || false && true  ->  true false true && || */
PF(pf_bool_or_and, NOSYMS, (TRUE_, OR, FALSE_, AND, TRUE_),
   (E_TRUE, E_FALSE, E_TRUE, OP(AND, NA), OP(OR, NA)))
/* true && false || true  ->  true false && true || */
PF(pf_bool_and_or, NOSYMS, (TRUE_, AND, FALSE_, OR, TRUE_),
   (E_TRUE, E_FALSE, OP(AND, NA), E_TRUE, OP(OR, NA)))
/* a || b || c  ->  a b || c ||   (left associative) */
PF(pf_bool_or_left_assoc,
   (V("a", VAL_BOOLEAN), V("b", VAL_BOOLEAN), V("c", VAL_BOOLEAN)),
   (ID("a"), OR, ID("b"), OR, ID("c")),
   (VAR("a", NA), VAR("b", NA), OP(OR, NA), VAR("c", NA), OP(OR, NA)))
/* (true || false) && true  ->  true false || true && */
PF(pf_bool_parens_or_and, NOSYMS, (LP, TRUE_, OR, FALSE_, RP, AND, TRUE_),
   (E_TRUE, E_FALSE, OP(OR, NA), E_TRUE, OP(AND, NA)))
/* !true  ->  true ! */
PF(pf_bool_not, NOSYMS, (NOT, TRUE_), (E_TRUE, OP(NOT, NA)))
/* !!true  ->  true ! ! */
PF(pf_bool_not_not, NOSYMS, (NOT, NOT, TRUE_),
   (E_TRUE, OP(NOT, NA), OP(NOT, NA)))
/* !true && false  ->  true ! false && */
PF(pf_bool_not_and, NOSYMS, (NOT, TRUE_, AND, FALSE_),
   (E_TRUE, OP(NOT, NA), E_FALSE, OP(AND, NA)))
/* !(true && false)  ->  true false && ! */
PF(pf_bool_not_parens, NOSYMS, (NOT, LP, TRUE_, AND, FALSE_, RP),
   (E_TRUE, E_FALSE, OP(AND, NA), OP(NOT, NA)))
/* ! binds tighter than ==:  !a == b  ->  a ! b == */
PF(pf_bool_not_before_eq, (V("a", VAL_BOOLEAN), V("b", VAL_BOOLEAN)),
   (NOT, ID("a"), EQ, ID("b")),
   (VAR("a", NA), OP(NOT, NA), VAR("b", NA), OP(EQ, NA)))
/* 1 < 2 == true  ->  1 2 < true ==   (== has lower priority than <) */
PF(pf_bool_lt_then_eq, NOSYMS, (N(1), LT, N(2), EQ, TRUE_),
   (I(1), I(2), OP(LT, NA), E_TRUE, OP(EQ, NA)))
/* true == 1 < 2  ->  true 1 2 < == */
PF(pf_bool_eq_then_lt, NOSYMS, (TRUE_, EQ, N(1), LT, N(2)),
   (E_TRUE, I(1), I(2), OP(LT, NA), OP(EQ, NA)))
/* x == 1 || y != 2 && b  ->  x 1 == y 2 != b && || */
PF(pf_bool_mixed,
   (V("x", VAL_INT), V("y", VAL_INT), V("b", VAL_BOOLEAN)),
   (ID("x"), EQ, N(1), OR, ID("y"), NE, N(2), AND, ID("b")),
   (VAR("x", NA), I(1), OP(EQ, NA), VAR("y", NA), I(2), OP(NEQ, NA), VAR("b", NA),
    OP(AND, NA), OP(OR, NA)))
/* readBoolean() && b  ->  readBoolean() b && */
PF(pf_bool_read_boolean, (BUILTINS, V("b", VAL_BOOLEAN)),
   (ID("readBoolean"), LP, RP, AND, ID("b")),
   (CALL("readBoolean", NA), VAR("b", NA), OP(AND, NA)))

/* ================================================================== */
/* VALMEM: built-in members                                            */
/* ================================================================== */

/* "abc".length  ->  "abc" .length */
PF(pf_member_length, NOSYMS, (S("abc"), DOT, ID("length")),
   (ST("abc"), MEMBER("length", NA)))
/* x.toString  ->  x .toString */
PF(pf_member_tostring, V("x", VAL_INT), (ID("x"), DOT, ID("toString")),
   (VAR("x", NA), MEMBER("toString", NA)))
/* d.floor.toInt  ->  d .floor .toInt */
PF(pf_member_chain, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("floor"), DOT, ID("toInt")),
   (VAR("d", NA), MEMBER("floor", NA), MEMBER("toInt", NA)))
/* (1 + 2).toString  ->  1 2 + .toString */
PF(pf_member_of_parens, NOSYMS,
   (LP, N(1), ADD, N(2), RP, DOT, ID("toString")),
   (I(1), I(2), OP(PLUS, NA), MEMBER("toString", NA)))
/* 1 + s.length  ->  1 s .length +   (member binds tighter than +) */
PF(pf_member_precedence, V("s", VAL_STRING),
   (N(1), ADD, ID("s"), DOT, ID("length")),
   (I(1), VAR("s", NA), MEMBER("length", NA), OP(PLUS, NA)))
/* s.length * 2  ->  s .length 2 * */
PF(pf_member_left_operand, V("s", VAL_STRING),
   (ID("s"), DOT, ID("length"), MUL, N(2)),
   (VAR("s", NA), MEMBER("length", NA), I(2), OP(MUL, NA)))
/* -d.floor  ->  d .floor -u   (member binds tighter than unary minus) */
PF(pf_member_neg, V("d", VAL_DOUBLE), (NEG, ID("d"), DOT, ID("floor")),
   (VAR("d", NA), MEMBER("floor", NA), UMINUS_(NA)))
/* readLine().length  ->  readLine() .length */
PF(pf_member_of_call, BUILTINS, (ID("readLine"), LP, RP, DOT, ID("length")),
   (CALL("readLine", NA), MEMBER("length", NA)))
/* toInt(d.floor)  ->  d .floor toInt() */
PF(pf_member_as_arg, (BUILTINS, V("d", VAL_DOUBLE)),
   (ID("toInt"), LP, ID("d"), DOT, ID("floor"), RP),
   (VAR("d", NA), MEMBER("floor", NA), CALL("toInt", NA)))

/* ================================================================== */
/* EXTKW: extension methods                                            */
/* ================================================================== */

#define EXT_INT                                                                \
  (X0(VAL_INT, "twice", VAL_INT), X(VAL_INT, "foo", VAL_STRING, 0),             \
   X(VAL_INT, "plus", VAL_INT, 1, VAL_INT), V("x", VAL_INT), V("y", VAL_INT))

/* x.twice  ->  x ~twice */
PF(pf_ext_parameterless, EXT_INT, (ID("x"), DOT, ID("twice")),
   (VAR("x", NA), EXT("twice", NA)))
/* x.foo()  ->  x ~foo */
PF(pf_ext_empty_list, EXT_INT, (ID("x"), DOT, ID("foo"), LP, RP),
   (VAR("x", NA), EXT("foo", NA)))
/* x.plus(12)  ->  x 12 ~plus */
PF(pf_ext_with_arg, EXT_INT, (ID("x"), DOT, ID("plus"), LP, N(12), RP),
   (VAR("x", NA), I(12), EXT("plus", NA)))
/* s.pad(1, "-")  ->  s 1 "-" ~pad */
PF(pf_ext_two_args,
   (X(VAL_STRING, "pad", VAL_STRING, 2, VAL_INT, VAL_STRING),
    V("s", VAL_STRING)),
   (ID("s"), DOT, ID("pad"), LP, N(1), COMMA, S("-"), RP),
   (VAR("s", NA), I(1), ST("-"), EXT("pad", NA)))
/* x.plus(1).twice  ->  x 1 ~plus ~twice */
PF(pf_ext_chain, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, N(1), RP, DOT, ID("twice")),
   (VAR("x", NA), I(1), EXT("plus", NA), EXT("twice", NA)))
/* x.plus(1) + x.twice  ->  x 1 ~plus x ~twice + */
PF(pf_ext_in_arith, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, N(1), RP, ADD, ID("x"), DOT, ID("twice")),
   (VAR("x", NA), I(1), EXT("plus", NA), VAR("x", NA), EXT("twice", NA),
    OP(PLUS, NA)))
/* 1 + x.twice * 2  ->  1 x ~twice 2 * + */
PF(pf_ext_precedence, EXT_INT,
   (N(1), ADD, ID("x"), DOT, ID("twice"), MUL, N(2)),
   (I(1), VAR("x", NA), EXT("twice", NA), I(2), OP(MUL, NA), OP(PLUS, NA)))
/* (x + 1).plus(3)  ->  x 1 + 3 ~plus */
PF(pf_ext_on_parens, EXT_INT,
   (LP, ID("x"), ADD, N(1), RP, DOT, ID("plus"), LP, N(3), RP),
   (VAR("x", NA), I(1), OP(PLUS, NA), I(3), EXT("plus", NA)))
/* -x.twice  ->  x ~twice -u */
PF(pf_ext_neg, EXT_INT, (NEG, ID("x"), DOT, ID("twice")),
   (VAR("x", NA), EXT("twice", NA), UMINUS_(NA)))
/* x.plus(y.twice)  ->  x y ~twice ~plus */
PF(pf_ext_ext_as_arg, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, ID("y"), DOT, ID("twice"), RP),
   (VAR("x", NA), VAR("y", NA), EXT("twice", NA), EXT("plus", NA)))
/* x.plus(y * 2)  ->  x y 2 * ~plus   (expression argument: FUNEXP) */
PF(pf_ext_expr_arg, EXT_INT,
   (ID("x"), DOT, ID("plus"), LP, ID("y"), MUL, N(2), RP),
   (VAR("x", NA), VAR("y", NA), I(2), OP(MUL, NA), EXT("plus", NA)))
/* readInt().twice  ->  readInt() ~twice   (FUNEXP) */
PF(pf_ext_on_call, (BUILTINS, X0(VAL_INT, "twice", VAL_INT)),
   (ID("readInt"), LP, RP, DOT, ID("twice")),
   (CALL("readInt", NA), EXT("twice", NA)))
/* s.length.twice  ->  s .length ~twice   (VALMEM) */
PF(pf_ext_on_member, (X0(VAL_INT, "twice", VAL_INT), V("s", VAL_STRING)),
   (ID("s"), DOT, ID("length"), DOT, ID("twice")),
   (VAR("s", NA), MEMBER("length", NA), EXT("twice", NA)))
/* x.twice.toString  ->  x ~twice .toString   (VALMEM) */
PF(pf_member_on_ext, EXT_INT, (ID("x"), DOT, ID("twice"), DOT, ID("toString")),
   (VAR("x", NA), EXT("twice", NA), MEMBER("toString", NA)))

/* ================================================================== */
/* PARAMLISTS                                                          */
/* ================================================================== */

#define PL_SYMS                                                                \
  (F0("answer", VAL_INT), FL("add", VAL_INT, 3, 1, 1, 1, VAL_INT, VAL_INT,      \
                              VAL_INT),                                        \
   FL("offset", VAL_INT, 2, 0, 1, VAL_INT), V("x", VAL_INT), V("y", VAL_INT))

/* answer  ->  answer() */
PF(pf_pl_parameterless, PL_SYMS, (ID("answer")), (CALL("answer", NA)))
/* answer + 1  ->  answer() 1 + */
PF(pf_pl_parameterless_operand, PL_SYMS, (ID("answer"), ADD, N(1)),
   (CALL("answer", NA), I(1), OP(PLUS, NA)))
/* 1 + answer  ->  1 answer() + */
PF(pf_pl_parameterless_right, PL_SYMS, (N(1), ADD, ID("answer")),
   (I(1), CALL("answer", NA), OP(PLUS, NA)))
/* add(x)(y)(1)  ->  x y 1 add() */
PF(pf_pl_three_lists, PL_SYMS,
   (ID("add"), LP, ID("x"), RP, LP, ID("y"), RP, LP, N(1), RP),
   (VAR("x", NA), VAR("y", NA), I(1), CALL("add", NA)))
/* offset()(x)  ->  x offset() */
PF(pf_pl_empty_first_list, PL_SYMS, (ID("offset"), LP, RP, LP, ID("x"), RP),
   (VAR("x", NA), CALL("offset", NA)))
/* f()()  ->  f() */
PF(pf_pl_two_empty_lists, FL("f", VAL_UNIT, 2, 0, 0),
   (ID("f"), LP, RP, LP, RP), (CALL("f", NA)))
/* f(1, 2)(3, 4)  ->  1 2 3 4 f() */
PF(pf_pl_two_args_per_list,
   FL("f", VAL_INT, 2, 2, 2, VAL_INT, VAL_INT, VAL_INT, VAL_INT),
   (ID("f"), LP, N(1), COMMA, N(2), RP, LP, N(3), COMMA, N(4), RP),
   (I(1), I(2), I(3), I(4), CALL("f", NA)))
/* add(1)(2)(3) * 4  ->  1 2 3 add() 4 * */
PF(pf_pl_in_arith, PL_SYMS,
   (ID("add"), LP, N(1), RP, LP, N(2), RP, LP, N(3), RP, MUL, N(4)),
   (I(1), I(2), I(3), CALL("add", NA), I(4), OP(MUL, NA)))
/* f(answer)  ->  answer() f()   (allowed even without FUNEXP) */
PF(pf_pl_parameterless_as_arg, (PL_SYMS, F("f", VAL_INT, 1, VAL_INT)),
   (ID("f"), LP, ID("answer"), RP), (CALL("answer", NA), CALL("f", NA)))
/* (answer)  ->  answer() */
PF(pf_pl_parameterless_in_parens, PL_SYMS, (LP, ID("answer"), RP),
   (CALL("answer", NA)))
/* add(1)(offset()(2))(3)  ->  1 2 offset() 3 add()   (FUNEXP) */
PF(pf_pl_nested, PL_SYMS,
   (ID("add"), LP, N(1), RP, LP, ID("offset"), LP, RP, LP, N(2), RP, RP, LP,
    N(3), RP),
   (I(1), I(2), CALL("offset", NA), I(3), CALL("add", NA)))
/* x.between(1)(10)  ->  x 1 10 ~between   (EXTKW) */
PF(pf_pl_ext_lists,
   (XL(VAL_INT, "between", VAL_BOOLEAN, 2, 1, 1, VAL_INT, VAL_INT),
    V("x", VAL_INT)),
   (ID("x"), DOT, ID("between"), LP, N(1), RP, LP, N(10), RP),
   (VAR("x", NA), I(1), I(10), EXT("between", NA)))

/* ================================================================== */
/* where an expression ends (follow tokens)                            */
/* ================================================================== */

/* base: end of line / file / block, `;`, `then` (if), `do` (while) */
PF_UNTIL(pf_end_eof, V("x", VAL_INT), EOF_, (ID("x"), ADD, N(1)),
         (VAR("x", NA), I(1), OP(PLUS, NA)))
PF_UNTIL(pf_end_dedent, V("x", VAL_INT), DEDENT_, (ID("x"), ADD, N(1)),
         (VAR("x", NA), I(1), OP(PLUS, NA)))
PF_UNTIL(pf_end_semicolon, V("x", VAL_INT), SEMI, (ID("x"), ADD, N(1)),
         (VAR("x", NA), I(1), OP(PLUS, NA)))
PF_UNTIL(pf_end_then, V("x", VAL_INT), THEN_, (ID("x"), LT, N(10)),
         (VAR("x", NA), I(10), OP(LT, NA)))
PF_UNTIL(pf_end_do, V("x", VAL_INT), DO_, (ID("x"), GT, N(0)),
         (VAR("x", NA), I(0), OP(GT, NA)))
PF_UNTIL(pf_end_call_then, BUILTINS, THEN_,
         (ID("readInt"), LP, RP, EQ, N(0)),
         (CALL("readInt", NA), I(0), OP(EQ, NA)))

/* CONTROL: if-expression branches end at `else`; for ranges end at
 * to / until / by (identifiers that must not be looked up) and `do` */
PF_UNTIL(pf_end_else, V("x", VAL_INT), ELSE_, (N(0), SUB, ID("x")),
         (I(0), VAR("x", NA), OP(MINUS, NA)))
PF_UNTIL(pf_end_to, NOSYMS, TO_, (N(1)), (I(1)))
PF_UNTIL(pf_end_until, V("n", VAL_INT), UNTIL_, (ID("n"), SUB, N(1)),
         (VAR("n", NA), I(1), OP(MINUS, NA)))
PF_UNTIL(pf_end_by, V("a", VAL_INT), BY_, (ID("a"), ADD, N(1)),
         (VAR("a", NA), I(1), OP(PLUS, NA)))
PF_UNTIL(pf_end_negative_step_do, NOSYMS, DO_, (NEG, N(2)),
         (I(2), UMINUS_(NA)))
PF_UNTIL(pf_end_range_call_until, BUILTINS, UNTIL_,
         (ID("readInt"), LP, RP), (CALL("readInt", NA)))
/* guard `if i != 3` on its own line */
PF(pf_end_guard, V("i", VAL_INT), (ID("i"), NE, N(3)),
   (VAR("i", NA), I(3), OP(NEQ, NA)))

/* ================================================================== */
/* suite                                                               */
/* ================================================================== */

/* ================================================================== */
/* argument lists of calls (braces_cnt, brace_sizes)                   */
/* ================================================================== */

/* FUNC / EXTKW item `name` has `cnt` argument lists of the given sizes */
static void check_braces(const char *name, size_t cnt, ...) {
  const symtable_token_t *it = NULL;
  for (size_t i = 0; i < out.token_cnt; i++) {
    const symtable_token_t *t = &out.tokens[i];
    if ((t->identifier_type == FUNC || t->identifier_type == EXTKW) &&
        t->token.att.string != NULL && strcmp(t->token.att.string, name) == 0) {
      it = t;
    }
  }
  ck_assert_msg(it != NULL, "no call item '%s' in the postfix", name);
  ck_assert_msg(it->braces_cnt == cnt, "'%s': braces_cnt %zu, expected %zu",
                name, it->braces_cnt, cnt);
  if (cnt == 0) {
    ck_assert_ptr_null(it->brace_sizes);
    return;
  }
  ck_assert_ptr_nonnull(it->brace_sizes);
  va_list ap;
  va_start(ap, cnt);
  for (size_t i = 0; i < cnt; i++) {
    size_t want = (size_t)va_arg(ap, int);
    ck_assert_msg(it->brace_sizes[i] == want,
                  "'%s': list %zu has %zu arguments, expected %zu", name, i,
                  it->brace_sizes[i], want);
  }
  va_end(ap);
}

/* variables and literals never carry argument lists */
START_TEST(pf_braces_none_on_terms) {
  mock_sym_var("x", VAL_INT);
  PUSH(ID("x"), ADD, N(1), LF, SENTINEL);
  parse_ok_until(LF);
  for (size_t i = 0; i < out.token_cnt; i++) {
    ck_assert_uint_eq(out.tokens[i].braces_cnt, 0);
    ck_assert_ptr_null(out.tokens[i].brace_sizes);
  }
  postfix_destroy(&out);
}
END_TEST

/* f(1, 2 + 3) -> one list of 2 arguments (not 4 items) */
START_TEST(pf_braces_call) {
  mock_sym_func("f", VAL_INT, 2, VAL_INT, VAL_INT);
  PUSH(ID("f"), LP, N(1), COMMA, N(2), ADD, N(3), RP, LF, SENTINEL);
  parse_ok_until(LF);
  check_braces("f", 1, 2);
  postfix_destroy(&out);
}
END_TEST

/* f() -> one empty list */
START_TEST(pf_braces_empty_call) {
  mock_sym_func("f", VAL_INT, 0);
  PUSH(ID("f"), LP, RP, LF, SENTINEL);
  parse_ok_until(LF);
  check_braces("f", 1, 0);
  postfix_destroy(&out);
}
END_TEST

/* f(g(1, 2), 3) -> g: {2}, f: {2} */
START_TEST(pf_braces_nested) {
  mock_sym_func("g", VAL_INT, 2, VAL_INT, VAL_INT);
  mock_sym_func("f", VAL_INT, 2, VAL_INT, VAL_INT);
  PUSH(ID("f"), LP, ID("g"), LP, N(1), COMMA, N(2), RP, COMMA, N(3), RP, LF,
       SENTINEL);
  parse_ok_until(LF);
  check_braces("g", 1, 2);
  check_braces("f", 1, 2);
  postfix_destroy(&out);
}
END_TEST

/* later(1, 2) of a function defined later in the file (not in the symtable) */
START_TEST(pf_braces_unknown_function) {
  PUSH(ID("later"), LP, N(1), COMMA, N(2), RP, LF, SENTINEL);
  parse_ok_until(LF);
  ck_assert_int_eq(out.tokens[out.token_cnt - 1].type, UNKNOWN);
  check_braces("later", 1, 2);
  postfix_destroy(&out);
}
END_TEST

/* answer -> no parentheses, 0 lists */
START_TEST(pf_braces_noparens) {
  mock_sym_func_noparens("answer", VAL_INT);
  PUSH(ID("answer"), ADD, N(1), LF, SENTINEL);
  parse_ok_until(LF);
  check_braces("answer", 0);
  postfix_destroy(&out);
}
END_TEST

/* add(1)(2)() -> {1, 1, 0} */
START_TEST(pf_braces_paramlists) {
  mock_sym_func_lists("add", VAL_INT, 3, 1, 1, 0, VAL_INT, VAL_INT);
  PUSH(ID("add"), LP, N(1), RP, LP, N(2), RP, LP, RP, LF, SENTINEL);
  parse_ok_until(LF);
  check_braces("add", 3, 1, 1, 0);
  postfix_destroy(&out);
}
END_TEST

/* x.plus(1), x.twice */
START_TEST(pf_braces_extkw) {
  mock_sym_var("x", VAL_INT);
  mock_sym_ext(VAL_INT, "plus", VAL_INT, 1, VAL_INT);
  mock_sym_ext_noparens(VAL_INT, "twice", VAL_INT);
  PUSH(ID("x"), DOT, ID("plus"), LP, N(1), RP, ADD, ID("x"), DOT, ID("twice"),
       LF, SENTINEL);
  parse_ok_until(LF);
  check_braces("plus", 1, 1);
  check_braces("twice", 0);
  postfix_destroy(&out);
}
END_TEST

/* x.later(1)(2, 3): extension method not known yet */
START_TEST(pf_braces_unknown_member) {
  mock_sym_var("x", VAL_INT);
  PUSH(ID("x"), DOT, ID("later"), LP, N(1), RP, LP, N(2), COMMA, N(3), RP, LF,
       SENTINEL);
  parse_ok_until(LF);
  check_braces("later", 2, 1, 2);
  postfix_destroy(&out);
}
END_TEST


static Suite *postfix_suite(void) {
  Suite *s = suite_create("postfix order");
  TCase *tc;

  tc = new_tcase(s, "pf_terms", "base");
  T(pf_int);
  T(pf_double);
  T(pf_string);
  T(pf_unit);
  T(pf_var);
  T(pf_paren_int);
  T(pf_triple_paren_var);

  tc = new_tcase(s, "pf_terms_bool", "BOOLTHEN");
  T(pf_true);
  T(pf_false);

  tc = new_tcase(s, "pf_arith", "base");
  T(pf_add);
  T(pf_sub);
  T(pf_mul);
  T(pf_div);
  T(pf_concat);
  T(pf_vars);
  T(pf_sub_left_assoc);
  T(pf_div_left_assoc);
  T(pf_add_sub_left_assoc);
  T(pf_mul_div_left_assoc);
  T(pf_add_mul);
  T(pf_mul_add);
  T(pf_sub_div);
  T(pf_mixed_arith);

  tc = new_tcase(s, "pf_parens", "base");
  T(pf_parens_left);
  T(pf_parens_right);
  T(pf_parens_right_assoc);
  T(pf_parens_both);
  T(pf_double_parens);
  T(pf_nested_parens);

  tc = new_tcase(s, "pf_relational", "base");
  T(pf_lt);
  T(pf_le);
  T(pf_gt);
  T(pf_ge);
  T(pf_eq);
  T(pf_ne);
  T(pf_arith_then_lt);
  T(pf_concat_then_eq);

  tc = new_tcase(s, "pf_unary_minus", "base");
  T(pf_neg);
  T(pf_neg_neg);
  T(pf_sub_neg);
  T(pf_neg_mul);
  T(pf_mul_neg);
  T(pf_neg_parens);
  T(pf_paren_neg);
  T(pf_neg_var_sub);

  tc = new_tcase(s, "pf_call", "base");
  T(pf_call_no_args);
  T(pf_call_term_args);
  T(pf_call_three_args);
  T(pf_call_unit_arg);
  T(pf_call_in_parens);
  T(pf_call_trailing_comma);

  tc = new_tcase(s, "pf_funexp", "FUNEXP");
  T(pf_fx_call_right_operand);
  T(pf_fx_call_left_operand);
  T(pf_fx_two_calls);
  T(pf_fx_expr_arg);
  T(pf_fx_expr_second_arg);
  T(pf_fx_nested);
  T(pf_fx_nested_deep);
  T(pf_fx_two_call_args);
  T(pf_fx_neg_call);
  T(pf_fx_spec_example);
  T(pf_fx_call_in_middle);

  tc = new_tcase(s, "pf_boolthen", "BOOLTHEN");
  T(pf_bool_and_of_compares);
  T(pf_bool_or_and);
  T(pf_bool_and_or);
  T(pf_bool_or_left_assoc);
  T(pf_bool_parens_or_and);
  T(pf_bool_not);
  T(pf_bool_not_not);
  T(pf_bool_not_and);
  T(pf_bool_not_parens);
  T(pf_bool_not_before_eq);
  T(pf_bool_lt_then_eq);
  T(pf_bool_eq_then_lt);
  T(pf_bool_mixed);

  tc = new_tcase(s, "pf_boolthen_funexp", "BOOLTHEN FUNEXP");
  T(pf_bool_read_boolean);

  tc = new_tcase(s, "pf_valmem", "VALMEM");
  T(pf_member_length);
  T(pf_member_tostring);
  T(pf_member_chain);
  T(pf_member_of_parens);
  T(pf_member_precedence);
  T(pf_member_left_operand);
  T(pf_member_neg);

  tc = new_tcase(s, "pf_valmem_funexp", "VALMEM FUNEXP");
  T(pf_member_of_call);
  T(pf_member_as_arg);

  tc = new_tcase(s, "pf_extkw", "EXTKW");
  T(pf_ext_parameterless);
  T(pf_ext_empty_list);
  T(pf_ext_with_arg);
  T(pf_ext_two_args);
  T(pf_ext_chain);
  T(pf_ext_in_arith);
  T(pf_ext_precedence);
  T(pf_ext_on_parens);
  T(pf_ext_neg);
  T(pf_ext_ext_as_arg);

  tc = new_tcase(s, "pf_extkw_funexp", "EXTKW FUNEXP");
  T(pf_ext_expr_arg);
  T(pf_ext_on_call);

  tc = new_tcase(s, "pf_extkw_valmem", "EXTKW VALMEM");
  T(pf_ext_on_member);
  T(pf_member_on_ext);

  tc = new_tcase(s, "pf_paramlists", "PARAMLISTS");
  T(pf_pl_parameterless);
  T(pf_pl_parameterless_operand);
  T(pf_pl_parameterless_right);
  T(pf_pl_three_lists);
  T(pf_pl_empty_first_list);
  T(pf_pl_two_empty_lists);
  T(pf_pl_two_args_per_list);
  T(pf_pl_in_arith);
  T(pf_pl_parameterless_as_arg);
  T(pf_pl_parameterless_in_parens);

  tc = new_tcase(s, "pf_paramlists_funexp", "PARAMLISTS FUNEXP");
  T(pf_pl_nested);

  tc = new_tcase(s, "pf_paramlists_extkw", "PARAMLISTS EXTKW");
  T(pf_pl_ext_lists);

  tc = new_tcase(s, "pf_end", "base");
  T(pf_end_eof);
  T(pf_end_dedent);
  T(pf_end_semicolon);
  T(pf_end_then);
  T(pf_end_do);

  tc = new_tcase(s, "pf_end_funexp", "FUNEXP");
  T(pf_end_call_then);

  tc = new_tcase(s, "pf_end_control_funexp", "CONTROL FUNEXP");
  T(pf_end_range_call_until);

  tc = new_tcase(s, "pf_end_control", "CONTROL");
  T(pf_end_else);
  T(pf_end_to);
  T(pf_end_until);
  T(pf_end_by);
  T(pf_end_negative_step_do);
  T(pf_end_guard);

  tc = new_tcase(s, "pf_braces_funexp", "FUNEXP");
  T(pf_braces_none_on_terms);
  T(pf_braces_call);
  T(pf_braces_empty_call);
  T(pf_braces_nested);
  T(pf_braces_unknown_function);

  tc = new_tcase(s, "pf_braces_paramlists", "PARAMLISTS");
  T(pf_braces_noparens);
  T(pf_braces_paramlists);

  tc = new_tcase(s, "pf_braces_extkw", "EXTKW");
  T(pf_braces_extkw);
  T(pf_braces_unknown_member);

  return s;
}

int main(void) { return run_suite(postfix_suite()); }

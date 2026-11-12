/**
 * @file tests/parser/expression/test_semantic.c
 * @brief TDD tests of the semantic output of parse_expression():
 *        postfix items, their types, implicit conversions and semantic
 *        errors. The scanner and the symtable are mocked.
 *
 *     int parse_expression(token_t *next_token, token_t *lookahead_token,
 *                          postfix_t *output);
 *
 * Contract (see src/parser/expression.h):
 *   output->tokens[0 .. token_cnt-1]  postfix order, no parentheses
 *   output->expr_type                 type of the whole expression
 *   every item:
 *     token                literal / identifier / operator; () -> TYPE_UNIT
 *     identifier_type      LITERAL (literal, variable), FUNC (call; its
 *                          arguments are the items before it, left to right),
 *                          VALMEM (member such as .length)
 *     type                 result type of the item
 *     impl_int_conversion  INT2FLOAT the value after this item; set on the
 *                          LAST item of an Int operand whose partner (or
 *                          parameter) is Double
 *     uminus               TYPE_MINUS used as unary minus
 *
 * Why codegen needs all of this (Specifikace IFJ26, section 7.4.3):
 *   - ADD/SUB/MUL/LT/GT/EQ need both operands of the same type -> conversions
 *   - IDIV (Int) and DIV (Double) are different instructions   -> item type
 *   - String + String is CONCAT, not ADD                         -> item type
 *   - there is no negation instruction: -x is 0 - x or 0.0 - x   -> uminus+type
 *   - next_token alone does not say whether an identifier is a variable,
 *     a function call or a member, nor whether '-' is unary     -> flags
 *
 * The symtable is mocked (mock_symtable.c): each test declares its
 * variables and functions. expression.c may only READ the symtable; adding
 * symbols is done by the caller with output->expr_type.
 *
 * Error codes (Specifikace, section 1 / error.h):
 *   3 SEM_ERR_UNDEF  undefined variable or function
 *   5 SEM_ERR_ARGS   wrong number / type of arguments (also built-ins)
 *   6 SEM_ERR_COMP   type mismatch of operands
 *
 * Assumptions that the spec does not state word for word (marked ASSUMED
 * below; change them if the team decides otherwise):
 *   - an Int argument for a Double parameter is widened (Int->Double is the
 *     only implicit conversion and applies wherever Double is expected)
 *   - a VALMEM member on a wrong receiver type ("abc".toInt) is error 6
 *   - variables use identifier_type LITERAL (the enum has no VAR value)
 *
 * Built-in functions are expected to be in the symtable like user functions
 * (the tests register the ones they use). print/toStr are not tested: they
 * take `Any`, which val_type_t cannot express yet.
 *
 * Not covered: EXTKW (the symtable has no representation for extension
 * methods yet), ALGEBDT, LISTS, INTERPOLATEDS, LAMBDAS (not implemented).
 *
 * Tags: base FUNEXP BOOLTHEN VALMEM, e.g.
 *     make test-semantic EXCLUDE="VALMEM"
 *     make test-semantic CASE=conversion
 */

#include "error.h"
#include "expression.h"
#include "mock_scanner.h"
#include "mock_symtable.h"
#include "scanner.h"

#include <check.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================== */
/* input tokens                                                        */
/* ================================================================== */

static token_t mk(TokenType t) {
  token_t x;
  memset(&x, 0, sizeof x);
  x.type = t;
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
static token_t mk_str(TokenType t, const char *s) {
  token_t x = mk(t);
  x.att.string = (char *)s;
  return x;
}

#define N(v) mk_int(v)
#define D(v) mk_dbl(v)
#define S(s) mk_str(TYPE_STRING, (s))
#define ID(s) mk_str(TYPE_IDENTIFIER, (s))
#define TRUE_ mk(KEYWORD_TRUE)
#define FALSE_ mk(KEYWORD_FALSE)
#define ADD mk(TYPE_PLUS)
#define SUB mk(TYPE_MINUS)
#define NEG mk(TYPE_MINUS) /* same token as SUB; used where '-' is unary */
#define MUL mk(TYPE_MUL)
#define DIV mk(TYPE_DIV)
#define LT mk(TYPE_LT)
#define LE mk(TYPE_LEQ)
#define GT mk(TYPE_GT)
#define GE mk(TYPE_GEQ)
#define EQ mk(TYPE_EQ)
#define NE mk(TYPE_NEQ)
#define NOT mk(TYPE_NOT)
#define AND mk(TYPE_AND)
#define OR mk(TYPE_OR)
#define LP mk(TYPE_LPAREN)
#define RP mk(TYPE_RPAREN)
#define COMMA mk(TYPE_SEPERATOR)
#define DOT mk(TYPE_DOT)
#define LF mk(TYPE_LF)
#define SENTINEL ID("__sentinel__")

/* ================================================================== */
/* expected postfix items                                              */
/* ================================================================== */

/* identifier_type values; rename here if the enum changes */
#define K_TERM LITERAL
#define K_CALL FUNC
#define K_MEMBER VALMEM

typedef enum { X_INT, X_DBL, X_STR, X_TOK, X_ID, X_OP } exp_kind_t;

typedef struct {
  exp_kind_t kind;
  TokenType tok;
  int i;
  double d;
  const char *s;    /* string literal / identifier name */
  int id_type;      /* checked for X_ID */
  val_type_t vtype; /* checked for every item */
  bool conv;        /* impl_int_conversion */
  bool uminus;      /* checked for TYPE_MINUS */
} exp_item_t;

static exp_item_t ex(exp_kind_t k, TokenType t, val_type_t vt) {
  exp_item_t e;
  memset(&e, 0, sizeof e);
  e.kind = k;
  e.tok = t;
  e.vtype = vt;
  return e;
}
static exp_item_t e_int(int v) {
  exp_item_t e = ex(X_INT, TYPE_INT, VAL_INT);
  e.i = v;
  return e;
}
static exp_item_t e_dbl(double v) {
  exp_item_t e = ex(X_DBL, TYPE_DOUBLE, VAL_DOUBLE);
  e.d = v;
  return e;
}
static exp_item_t e_str(const char *s) {
  exp_item_t e = ex(X_STR, TYPE_STRING, VAL_STRING);
  e.s = s;
  return e;
}
static exp_item_t e_id(const char *name, int id_type, val_type_t vt) {
  exp_item_t e = ex(X_ID, TYPE_IDENTIFIER, vt);
  e.s = name;
  e.id_type = id_type;
  return e;
}
static exp_item_t e_neg(val_type_t vt) {
  exp_item_t e = ex(X_OP, TYPE_MINUS, vt);
  e.uminus = true;
  return e;
}
/* mark: the value of this item is converted Int -> Double */
static exp_item_t cv(exp_item_t e) {
  e.conv = true;
  return e;
}

#define I(v) e_int(v)
#define DB(v) e_dbl(v)
#define ST(s) e_str(s)
#define E_TRUE ex(X_TOK, KEYWORD_TRUE, VAL_BOOLEAN)
#define E_FALSE ex(X_TOK, KEYWORD_FALSE, VAL_BOOLEAN)
#define E_UNIT ex(X_TOK, TYPE_UNIT, VAL_UNIT)
#define VAR(name, vt) e_id((name), K_TERM, (vt))
#define CALL(name, vt) e_id((name), K_CALL, (vt))
#define MEMBER(name, vt) e_id((name), K_MEMBER, (vt))
#define OP(t, vt) ex(X_OP, TYPE_##t, (vt))
#define UMINUS_(vt) e_neg(vt)

/* ================================================================== */
/* failure messages                                                    */
/* ================================================================== */

#define BUF 2048

static void append(char *buf, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
static void append(char *buf, const char *fmt, ...) {
  size_t len = strlen(buf);
  if (len >= BUF - 1)
    return;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf + len, BUF - len, fmt, ap);
  va_end(ap);
}

static const char *tok_str(TokenType t) {
  switch (t) {
  case TYPE_PLUS: return "+";
  case TYPE_MINUS: return "-";
  case TYPE_MUL: return "*";
  case TYPE_DIV: return "/";
  case TYPE_LT: return "<";
  case TYPE_LEQ: return "<=";
  case TYPE_GT: return ">";
  case TYPE_GEQ: return ">=";
  case TYPE_EQ: return "==";
  case TYPE_NEQ: return "!=";
  case TYPE_NOT: return "!";
  case TYPE_AND: return "&&";
  case TYPE_OR: return "||";
  case TYPE_LPAREN: return "(";
  case TYPE_RPAREN: return ")";
  case TYPE_UNIT: return "()";
  case KEYWORD_TRUE: return "true";
  case KEYWORD_FALSE: return "false";
  default: return NULL;
  }
}

static const char *type_str(val_type_t t) {
  switch (t) {
  case VAL_INT: return "Int";
  case VAL_DOUBLE: return "Double";
  case VAL_STRING: return "String";
  case VAL_BOOLEAN: return "Boolean";
  case VAL_UNIT: return "Unit";
  }
  return "?";
}

static const char *id_type_str(int k) {
  if (k == K_TERM)
    return "";
  if (k == K_CALL)
    return "()";
  if (k == K_MEMBER)
    return ".";
  return "<?>";
}

static void fmt_actual(const symtable_token_t *t, char *buf) {
  const token_t *k = &t->token;
  switch (k->type) {
  case TYPE_INT: append(buf, "%d", k->att.integer); break;
  case TYPE_DOUBLE: append(buf, "%g", k->att.decimal); break;
  case TYPE_STRING:
    append(buf, "\"%s\"", k->att.string ? k->att.string : "(null)");
    break;
  case TYPE_IDENTIFIER:
    append(buf, "%s%s", k->att.string ? k->att.string : "(null)",
           id_type_str(t->identifier_type));
    break;
  default: {
    const char *o = tok_str(k->type);
    if (o)
      append(buf, "%s%s", o, t->uminus ? "u" : "");
    else
      append(buf, "<tok %d>", (int)k->type);
  }
  }
  append(buf, ":%s%s", type_str(t->type), t->impl_int_conversion ? "^D" : "");
}

static void fmt_expected(const exp_item_t *e, char *buf) {
  switch (e->kind) {
  case X_INT: append(buf, "%d", e->i); break;
  case X_DBL: append(buf, "%g", e->d); break;
  case X_STR: append(buf, "\"%s\"", e->s); break;
  case X_ID: append(buf, "%s%s", e->s, id_type_str(e->id_type)); break;
  default:
    append(buf, "%s%s", tok_str(e->tok), e->uminus ? "u" : "");
    break;
  }
  append(buf, ":%s%s", type_str(e->vtype), e->conv ? "^D" : "");
}

/* ================================================================== */
/* running parse_expression                                            */
/* ================================================================== */

static token_t cur;
static postfix_t out;

static void setup(void) {
  mock_reset();
  mock_sym_reset();
  memset(&cur, 0, sizeof cur);
  memset(&out, 0, sizeof out);
}

/* the only place that calls parse_expression: adapt here if the API changes
 * (e.g. a symtable parameter is added) */
static int call_parse(token_t *first, token_t *lookahead, postfix_t *o) {
  return parse_expression(first, lookahead, o);
}

/* expression + LF + sentinel are scripted; parse and check where it stopped */
static void parse_ok(void) {
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  int rc = call_parse(&cur, NULL, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(cur.type == TYPE_LF,
                "expression ended on token type %d, expected LF (%d)",
                (int)cur.type, (int)TYPE_LF);
  ck_assert_msg(mock_unread() == 1, "read past the end of the expression");
}

/* registered as an exit test: returning normally is a failure */
static void parse_expect_exit(void) {
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  call_parse(&cur, NULL, &out);
  ck_abort_msg("parse_expression returned instead of exiting with a "
               "semantic error");
}

static bool item_matches(const symtable_token_t *a, const exp_item_t *e) {
  const token_t *t = &a->token;
  if (t->type != e->tok || a->type != e->vtype ||
      a->impl_int_conversion != e->conv)
    return false;
  if (t->type == TYPE_MINUS && a->uminus != e->uminus)
    return false;
  switch (e->kind) {
  case X_INT:
    return a->identifier_type == K_TERM && t->att.integer == e->i;
  case X_DBL:
    return a->identifier_type == K_TERM && t->att.decimal == e->d;
  case X_STR:
    return a->identifier_type == K_TERM && t->att.string != NULL &&
           strcmp(t->att.string, e->s) == 0;
  case X_ID:
    return (int)a->identifier_type == e->id_type && t->att.string != NULL &&
           strcmp(t->att.string, e->s) == 0;
  case X_TOK:
    return a->identifier_type == K_TERM;
  case X_OP:
    return true;
  }
  return false;
}

static void check_output(const exp_item_t *exp, size_t n, val_type_t type) {
  char got[BUF] = "", want[BUF] = "";
  ck_assert_msg(out.tokens != NULL, "output->tokens is NULL");
  for (size_t i = 0; i < out.token_cnt; i++) {
    if (i)
      append(got, " ");
    fmt_actual(&out.tokens[i], got);
  }
  for (size_t i = 0; i < n; i++) {
    if (i)
      append(want, " ");
    fmt_expected(&exp[i], want);
  }
  /* legend: x() call, x. member, -u unary minus, :Type item type,
   * ^D converted to Double after the item */
  ck_assert_msg(out.token_cnt == n,
                "postfix has %zu items, expected %zu\n  got:  %s\n  want: %s",
                out.token_cnt, n, got, want);
  for (size_t i = 0; i < n; i++) {
    ck_assert_msg(item_matches(&out.tokens[i], &exp[i]),
                  "postfix differs at item %zu\n  got:  %s\n  want: %s", i,
                  got, want);
  }
  ck_assert_msg(out.expr_type == type,
                "expr_type is %s, expected %s\n  postfix: %s",
                type_str(out.expr_type), type_str(type), got);
}

/* ================================================================== */
/* test macros                                                         */
/* ================================================================== */

#define UNPAREN(...) __VA_ARGS__

#define PUSH(...)                                                              \
  do {                                                                         \
    token_t seq_[] = {__VA_ARGS__};                                            \
    for (size_t i_ = 0; i_ < sizeof seq_ / sizeof seq_[0]; i_++)               \
      mock_push(seq_[i_]);                                                     \
  } while (0)

/* symbol declarations for the `syms` argument */
#define V(name, vt) mock_sym_var((name), (vt))
#define V_OUTER(name, vt) mock_sym_var_outer((name), (vt))
#define F(name, ret, ...) mock_sym_func((name), (ret), __VA_ARGS__)
#define NOSYMS ((void)0)

/* OK(name, symbols, (input...), (expected postfix...), expr_type) */
#define OK(name, syms, input, expected, type)                                  \
  START_TEST(name) {                                                           \
    syms;                                                                      \
    PUSH(UNPAREN input, LF, SENTINEL);                                         \
    parse_ok();                                                                \
    exp_item_t exp_[] = {UNPAREN expected};                                    \
    check_output(exp_, sizeof exp_ / sizeof exp_[0], (type));                  \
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
OK(arith_double_mul, NOSYMS, (D(1.5), MUL, D(2.5)),
   (DB(1.5), DB(2.5), OP(MUL, VAL_DOUBLE)), VAL_DOUBLE)
/* Int / Int is integer division (IDIV), result Int */
OK(arith_int_div, NOSYMS, (N(7), DIV, N(2)), (I(7), I(2), OP(DIV, VAL_INT)),
   VAL_INT)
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
/* (1 + 2) * 2.5  ->  1 2 +^D 2.5 *   (whole Int subexpression converted) */
OK(conv_subexpression, NOSYMS, (LP, N(1), ADD, N(2), RP, MUL, D(2.5)),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), DB(2.5), OP(MUL, VAL_DOUBLE)),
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
/* -1 + 2.5  ->  1 -u^D 2.5 +   (last item of the Int operand is the -u) */
OK(conv_uminus_operand, NOSYMS, (NEG, N(1), ADD, D(2.5)),
   (I(1), cv(UMINUS_(VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
/* relational operators on Int and Double compare as Double */
OK(conv_lt, NOSYMS, (N(1), LT, D(2.5)),
   (cv(I(1)), DB(2.5), OP(LT, VAL_BOOLEAN)), VAL_BOOLEAN)
OK(conv_ge, NOSYMS, (D(2.5), GE, N(1)),
   (DB(2.5), cv(I(1)), OP(GEQ, VAL_BOOLEAN)), VAL_BOOLEAN)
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
/* base: unary minus                                                   */
/* ================================================================== */

OK(uminus_int, V("x", VAL_INT), (NEG, ID("x")),
   (VAR("x", VAL_INT), UMINUS_(VAL_INT)), VAL_INT)
OK(uminus_double, NOSYMS, (NEG, D(2.5)), (DB(2.5), UMINUS_(VAL_DOUBLE)),
   VAL_DOUBLE)
/* 1 - -2: the first '-' is binary, the second unary */
OK(uminus_after_binary, NOSYMS, (N(1), SUB, NEG, N(2)),
   (I(1), I(2), UMINUS_(VAL_INT), OP(MINUS, VAL_INT)), VAL_INT)
/* -(1.5 + 2)  ->  1.5 2^D + -u */
OK(uminus_of_subexpression, NOSYMS, (NEG, LP, D(1.5), ADD, N(2), RP),
   (DB(1.5), cv(I(2)), OP(PLUS, VAL_DOUBLE), UMINUS_(VAL_DOUBLE)), VAL_DOUBLE)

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
OK(rel_strings_eq, NOSYMS, (S("a"), EQ, S("b")),
   (ST("a"), ST("b"), OP(EQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* arithmetic operand types stay visible on the inner operators */
OK(rel_of_arith, (V("x", VAL_INT)), (ID("x"), ADD, N(1), LT, N(10)),
   (VAR("x", VAL_INT), I(1), OP(PLUS, VAL_INT), I(10), OP(LT, VAL_BOOLEAN)),
   VAL_BOOLEAN)

/* ================================================================== */
/* base: function call as the whole expression (term arguments)       */
/* ================================================================== */

/* readInt()  ->  readInt() */
OK(call_no_args, F("readInt", VAL_INT, 0), (ID("readInt"), LP, RP),
   (CALL("readInt", VAL_INT)), VAL_INT)
/* arguments come before the call, left to right */
OK(call_term_args,
   (F("f", VAL_STRING, 2, VAL_INT, VAL_INT), V("x", VAL_INT)),
   (ID("f"), LP, N(1), COMMA, ID("x"), RP),
   (I(1), VAR("x", VAL_INT), CALL("f", VAL_STRING)), VAL_STRING)
OK(call_builtin_substr,
   F("subStr", VAL_STRING, 3, VAL_STRING, VAL_INT, VAL_INT),
   (ID("subStr"), LP, S("abc"), COMMA, N(0), COMMA, N(2), RP),
   (ST("abc"), I(0), I(2), CALL("subStr", VAL_STRING)), VAL_STRING)
OK(call_returns_unit, F("g", VAL_UNIT, 0), (ID("g"), LP, RP),
   (CALL("g", VAL_UNIT)), VAL_UNIT)
/* ASSUMED: Int argument for a Double parameter is widened */
OK(call_arg_int_to_double, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), RP), (cv(I(1)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* parenthesised call */
OK(call_in_parens, F("readInt", VAL_INT, 0), (LP, ID("readInt"), LP, RP, RP),
   (CALL("readInt", VAL_INT)), VAL_INT)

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
OK(funexp_builtin_plus, F("strLength", VAL_INT, 1, VAL_STRING),
   (ID("strLength"), LP, S("ab"), RP, ADD, N(1)),
   (ST("ab"), CALL("strLength", VAL_INT), I(1), OP(PLUS, VAL_INT)), VAL_INT)
/* f(1) + 2.5  ->  1 f()^D 2.5 +   (Int result of the call converted) */
OK(funexp_call_converted, F("f", VAL_INT, 1, VAL_INT),
   (ID("f"), LP, N(1), RP, ADD, D(2.5)),
   (I(1), cv(CALL("f", VAL_INT)), DB(2.5), OP(PLUS, VAL_DOUBLE)), VAL_DOUBLE)
/* toInt(2.5) / 2 is an integer division */
OK(funexp_toint_div, F("toInt", VAL_INT, 1, VAL_DOUBLE),
   (ID("toInt"), LP, D(2.5), RP, DIV, N(2)),
   (DB(2.5), CALL("toInt", VAL_INT), I(2), OP(DIV, VAL_INT)), VAL_INT)
/* the Int argument expression is converted as a whole: f(1 + 2) */
OK(funexp_arg_expr_converted, F("f", VAL_DOUBLE, 1, VAL_DOUBLE),
   (ID("f"), LP, N(1), ADD, N(2), RP),
   (I(1), I(2), cv(OP(PLUS, VAL_INT)), CALL("f", VAL_DOUBLE)), VAL_DOUBLE)
/* a variable and a call in one expression: x + f(x) */
OK(funexp_var_and_call, (V("x", VAL_INT), F("f", VAL_INT, 1, VAL_INT)),
   (ID("x"), ADD, ID("f"), LP, ID("x"), RP),
   (VAR("x", VAL_INT), VAR("x", VAL_INT), CALL("f", VAL_INT),
    OP(PLUS, VAL_INT)),
   VAL_INT)

/* ================================================================== */
/* BOOLTHEN                                                            */
/* ================================================================== */

OK(bool_true, NOSYMS, (TRUE_), (E_TRUE), VAL_BOOLEAN)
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
OK(bool_eq, NOSYMS, (TRUE_, NE, FALSE_),
   (E_TRUE, E_FALSE, OP(NEQ, VAL_BOOLEAN)), VAL_BOOLEAN)
/* !(1 < 2.5) */
OK(bool_not_compare_conv, NOSYMS, (NOT, LP, N(1), LT, D(2.5), RP),
   (cv(I(1)), DB(2.5), OP(LT, VAL_BOOLEAN), OP(NOT, VAL_BOOLEAN)),
   VAL_BOOLEAN)

/* ================================================================== */
/* VALMEM: members (receiver is the item before the member)           */
/* ================================================================== */

/* "abc".length  ->  "abc" length. */
OK(member_length, NOSYMS, (S("abc"), DOT, ID("length")),
   (ST("abc"), MEMBER("length", VAL_INT)), VAL_INT)
OK(member_tostring_int, V("x", VAL_INT), (ID("x"), DOT, ID("toString")),
   (VAR("x", VAL_INT), MEMBER("toString", VAL_STRING)), VAL_STRING)
/* d.floor.toInt  ->  d floor. toInt. */
OK(member_chain, V("d", VAL_DOUBLE),
   (ID("d"), DOT, ID("floor"), DOT, ID("toInt")),
   (VAR("d", VAL_DOUBLE), MEMBER("floor", VAL_DOUBLE),
    MEMBER("toInt", VAL_INT)),
   VAL_INT)
/* (1 + 2).toString */
OK(member_of_parens, NOSYMS, (LP, N(1), ADD, N(2), RP, DOT, ID("toString")),
   (I(1), I(2), OP(PLUS, VAL_INT), MEMBER("toString", VAL_STRING)),
   VAL_STRING)
/* s.length + 1.5  ->  s length.^D 1.5 + */
OK(member_converted, V("s", VAL_STRING),
   (ID("s"), DOT, ID("length"), ADD, D(1.5)),
   (VAR("s", VAL_STRING), cv(MEMBER("length", VAL_INT)), DB(1.5),
    OP(PLUS, VAL_DOUBLE)),
   VAL_DOUBLE)
/* member binds tighter than the operator: 1 + s.length */
OK(member_precedence, V("s", VAL_STRING),
   (N(1), ADD, ID("s"), DOT, ID("length")),
   (I(1), VAR("s", VAL_STRING), MEMBER("length", VAL_INT), OP(PLUS, VAL_INT)),
   VAL_INT)

/* ================================================================== */
/* errors: 3 undefined                                                 */
/* ================================================================== */

ERR(undef_var, NOSYMS, (ID("x")))
ERR(undef_var_in_expr, V("y", VAL_INT), (ID("y"), ADD, ID("x")))
ERR(undef_func, NOSYMS, (ID("foo"), LP, RP))
ERR(undef_func_in_arg, F("f", VAL_INT, 1, VAL_INT),
    (ID("f"), LP, ID("nope"), RP))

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
ERR(args_builtin_wrong_type, F("strLength", VAL_INT, 1, VAL_STRING),
    (ID("strLength"), LP, N(1), RP))
ERR(args_second_wrong, F("f", VAL_INT, 2, VAL_INT, VAL_STRING),
    (ID("f"), LP, N(1), COMMA, N(2), RP))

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
ERR(type_lt_int_string, NOSYMS, (N(1), LT, S("a")))
ERR(type_eq_int_string, NOSYMS, (N(1), EQ, S("a")))
ERR(type_unit_plus, NOSYMS, (LP, RP, ADD, N(1)))
/* type comes from the symtable, not from the token */
ERR(type_var_string_plus_int, V("s", VAL_STRING), (ID("s"), ADD, N(1)))
ERR(type_var_unit_lt, V("u", VAL_UNIT), (ID("u"), LT, N(1)))
/* deep inside: (1 + 2) * ("a" + "b") */
ERR(type_nested, NOSYMS,
    (LP, N(1), ADD, N(2), RP, MUL, LP, S("a"), ADD, S("b"), RP))
/* FUNEXP */
ERR(type_unit_call_plus, F("g", VAL_UNIT, 0), (ID("g"), LP, RP, ADD, N(1)))
ERR(type_string_call_minus, F("f", VAL_STRING, 0),
    (ID("f"), LP, RP, SUB, N(1)))
/* BOOLTHEN */
ERR(type_not_int, NOSYMS, (NOT, N(1)))
ERR(type_and_int, NOSYMS, (TRUE_, AND, N(1)))
ERR(type_or_string, NOSYMS, (S("a"), OR, FALSE_))
ERR(type_bool_plus, NOSYMS, (TRUE_, ADD, N(1)))
ERR(type_bool_lt, NOSYMS, (TRUE_, LT, FALSE_))
ERR(type_uminus_bool, NOSYMS, (NEG, TRUE_))
ERR(type_eq_bool_int, NOSYMS, (TRUE_, EQ, N(1)))
/* VALMEM (ASSUMED code 6): member on a wrong receiver type */
ERR(type_member_length_int, V("x", VAL_INT), (ID("x"), DOT, ID("length")))
ERR(type_member_toint_string, NOSYMS, (S("a"), DOT, ID("toInt")))
ERR(type_member_floor_int, NOSYMS, (N(1), DOT, ID("floor")))

/* ================================================================== */
/* entry with a lookahead token (caller already read `x` and `+`)      */
/* ================================================================== */

START_TEST(lookahead_entry) {
  mock_sym_var("x", VAL_INT);
  token_t second = ADD;
  cur = ID("x");
  PUSH(N(1), LF, SENTINEL);
  int rc = call_parse(&cur, &second, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_int_eq(cur.type, TYPE_LF);
  exp_item_t exp[] = {VAR("x", VAL_INT), I(1), OP(PLUS, VAL_INT)};
  check_output(exp, 3, VAL_INT);
}
END_TEST

/* the symtable is consulted for identifiers (not guessed) */
START_TEST(lookup_happens) {
  mock_sym_var("x", VAL_DOUBLE);
  PUSH(ID("x"), LF, SENTINEL);
  parse_ok();
  ck_assert_msg(mock_sym_lookups() >= 1, "symtable was never searched");
  ck_assert_int_eq(out.expr_type, VAL_DOUBLE);
}
END_TEST

/* literals do not need the symtable */
START_TEST(literals_need_no_lookup) {
  PUSH(N(1), ADD, D(2.5), LF, SENTINEL);
  parse_ok();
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
  /* the first output is untouched */
  ck_assert_int_eq(out.token_cnt, 3);
  ck_assert_int_eq(out.tokens[2].token.type, TYPE_PLUS);
}
END_TEST

/* ================================================================== */
/* suite                                                               */
/* ================================================================== */

static TCase *new_tcase(Suite *s, const char *name, const char *tags) {
  TCase *tc = tcase_create(name);
  tcase_set_tags(tc, tags);
  tcase_add_checked_fixture(tc, setup, NULL);
  tcase_set_timeout(tc, 2);
  suite_add_tcase(s, tc);
  return tc;
}

#define T(t) tcase_add_test(tc, t)
#define T_EXIT(t, code) tcase_add_exit_test(tc, t, code)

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
  T(arith_double_mul);
  T(arith_int_div);
  T(arith_double_div);
  T(arith_concat);
  T(arith_concat_vars);
  T(arith_int_vars);

  tc = new_tcase(s, "conversion", "base");
  T(conv_left_literal);
  T(conv_right_literal);
  T(conv_sub);
  T(conv_mul);
  T(conv_div);
  T(conv_vars);
  T(conv_subexpression);
  T(conv_after_int_sum);
  T(conv_chain);
  T(conv_int_div_then_double_div);
  T(conv_double_div_chain);
  T(conv_precedence);
  T(conv_uminus_operand);
  T(conv_lt);
  T(conv_ge);
  T(conv_eq);
  T(conv_ne);
  T(conv_none_int_eq);

  tc = new_tcase(s, "unary_minus", "base");
  T(uminus_int);
  T(uminus_double);
  T(uminus_after_binary);
  T(uminus_of_subexpression);

  tc = new_tcase(s, "relational", "base");
  T(rel_int_lt);
  T(rel_le);
  T(rel_gt_doubles);
  T(rel_strings_lt);
  T(rel_strings_eq);
  T(rel_of_arith);

  tc = new_tcase(s, "call", "base");
  T(call_no_args);
  T(call_term_args);
  T(call_builtin_substr);
  T(call_returns_unit);
  T(call_arg_int_to_double);
  T(call_in_parens);

  tc = new_tcase(s, "funexp", "FUNEXP");
  T(funexp_call_operand);
  T(funexp_expr_arg);
  T(funexp_nested);
  T(funexp_builtin_plus);
  T(funexp_call_converted);
  T(funexp_toint_div);
  T(funexp_arg_expr_converted);
  T(funexp_var_and_call);

  tc = new_tcase(s, "boolthen", "BOOLTHEN");
  T(bool_true);
  T(bool_not);
  T(bool_var);
  T(bool_and_of_compare);
  T(bool_eq);
  T(bool_not_compare_conv);

  tc = new_tcase(s, "valmem", "VALMEM");
  T(member_length);
  T(member_tostring_int);
  T(member_chain);
  T(member_of_parens);
  T(member_converted);
  T(member_precedence);

  tc = new_tcase(s, "err_undefined", "base");
  T_EXIT(undef_var, SEM_ERR_UNDEF);
  T_EXIT(undef_var_in_expr, SEM_ERR_UNDEF);
  T_EXIT(undef_func, SEM_ERR_UNDEF);
  T_EXIT(undef_func_in_arg, SEM_ERR_UNDEF);

  tc = new_tcase(s, "err_args", "base");
  T_EXIT(args_too_few, SEM_ERR_ARGS);
  T_EXIT(args_too_many, SEM_ERR_ARGS);
  T_EXIT(args_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_double_for_int, SEM_ERR_ARGS);
  T_EXIT(args_var_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_builtin_wrong_type, SEM_ERR_ARGS);
  T_EXIT(args_second_wrong, SEM_ERR_ARGS);

  tc = new_tcase(s, "err_type", "base");
  T_EXIT(type_int_plus_string, SEM_ERR_COMP);
  T_EXIT(type_string_plus_int, SEM_ERR_COMP);
  T_EXIT(type_string_plus_double, SEM_ERR_COMP);
  T_EXIT(type_string_minus, SEM_ERR_COMP);
  T_EXIT(type_string_mul, SEM_ERR_COMP);
  T_EXIT(type_string_div, SEM_ERR_COMP);
  T_EXIT(type_uminus_string, SEM_ERR_COMP);
  T_EXIT(type_lt_int_string, SEM_ERR_COMP);
  T_EXIT(type_eq_int_string, SEM_ERR_COMP);
  T_EXIT(type_unit_plus, SEM_ERR_COMP);
  T_EXIT(type_var_string_plus_int, SEM_ERR_COMP);
  T_EXIT(type_var_unit_lt, SEM_ERR_COMP);
  T_EXIT(type_nested, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_funexp", "FUNEXP");
  T_EXIT(type_unit_call_plus, SEM_ERR_COMP);
  T_EXIT(type_string_call_minus, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_boolthen", "BOOLTHEN");
  T_EXIT(type_not_int, SEM_ERR_COMP);
  T_EXIT(type_and_int, SEM_ERR_COMP);
  T_EXIT(type_or_string, SEM_ERR_COMP);
  T_EXIT(type_bool_plus, SEM_ERR_COMP);
  T_EXIT(type_bool_lt, SEM_ERR_COMP);
  T_EXIT(type_uminus_bool, SEM_ERR_COMP);
  T_EXIT(type_eq_bool_int, SEM_ERR_COMP);

  tc = new_tcase(s, "err_type_valmem", "VALMEM");
  T_EXIT(type_member_length_int, SEM_ERR_COMP);
  T_EXIT(type_member_toint_string, SEM_ERR_COMP);
  T_EXIT(type_member_floor_int, SEM_ERR_COMP);

  tc = new_tcase(s, "contract", "base");
  T(lookahead_entry);
  T(lookup_happens);
  T(literals_need_no_lookup);
  T(output_not_shared);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(semantic_suite());
  /* error tests rely on exit(), which only works in fork mode */
  srunner_set_fork_status(sr, CK_FORK);
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

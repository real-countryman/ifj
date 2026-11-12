/**
 * @file tests/parser/expression/test_postfix.c
 * @brief Tests of the postfix output of parse_expression() (expression.h).
 *
 *     int parse_expression(token_t *next_token, token_t *lookahead_token,
 *                          postfix_t *output);
 *
 * After a successful parse, `output` must hold the expression in postfix
 * (reverse Polish) order:
 *   - output->token_cnt   number of items in output->tokens,
 *   - output->tokens[i]   operands and operators in postfix order,
 *   - output->expr_type   the resulting type of the whole expression.
 *
 * Expectations on the items:
 *   - parentheses never appear in the postfix,
 *   - literals keep their token (type + attribute) and have extra_att LITERAL,
 *   - binary operators keep their token type (TYPE_PLUS, TYPE_LT, ...),
 *   - unary minus is a TYPE_MINUS token with extra_att UMINUS,
 *   - `!` is a TYPE_NOT token.
 *   extra_att of operators other than unary minus is not checked.
 *
 * Only literals are used, so the expressions are type-correct without any
 * symbols in the symtable. Distinct literal values make the order visible.
 * Function calls (and their parameters), identifiers, `.id` and implicit
 * Int->Double conversions are not tested yet.
 */

#include "error.h"
#include "expression.h"
#include "mock_scanner.h"
#include "scanner.h"

#include <check.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* input token builders                                                */
/* ------------------------------------------------------------------ */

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
#define B_TRUE mk(KEYWORD_TRUE)
#define B_FALSE mk(KEYWORD_FALSE)
#define ADD mk(TYPE_PLUS)
#define SUB mk(TYPE_MINUS)
#define NEG mk(TYPE_MINUS) /* same token, used where the minus is unary */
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
#define LF mk(TYPE_LF)
#define SENTINEL mk_str(TYPE_IDENTIFIER, "__sentinel__")

/* ------------------------------------------------------------------ */
/* expected postfix items                                              */
/* ------------------------------------------------------------------ */

typedef enum { X_INT, X_DBL, X_STR, X_BOOL, X_OP, X_NEG } exp_kind_t;

typedef struct {
  exp_kind_t kind;
  TokenType type;
  int i;
  double d;
  const char *s;
} exp_item_t;

#define E_INT(v) ((exp_item_t){X_INT, TYPE_INT, (v), 0, NULL})
#define E_DBL(v) ((exp_item_t){X_DBL, TYPE_DOUBLE, 0, (v), NULL})
#define E_STR(v) ((exp_item_t){X_STR, TYPE_STRING, 0, 0, (v)})
#define E_TRUE ((exp_item_t){X_BOOL, KEYWORD_TRUE, 0, 0, NULL})
#define E_FALSE ((exp_item_t){X_BOOL, KEYWORD_FALSE, 0, 0, NULL})
#define E_OP(t) ((exp_item_t){X_OP, TYPE_##t, 0, 0, NULL})
#define E_NEG ((exp_item_t){X_NEG, TYPE_MINUS, 0, 0, NULL})

/* ------------------------------------------------------------------ */
/* pretty printing (for failure messages)                              */
/* ------------------------------------------------------------------ */

static const char *op_str(TokenType t) {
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
  case KEYWORD_TRUE: return "true";
  case KEYWORD_FALSE: return "false";
  default: return NULL;
  }
}

static void append(char *buf, size_t cap, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
static void append(char *buf, size_t cap, const char *fmt, ...) {
  size_t len = strlen(buf);
  if (len >= cap - 1)
    return;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf + len, cap - len, fmt, ap);
  va_end(ap);
}

static void fmt_actual(const symtable_token_t *t, char *buf, size_t cap) {
  switch (t->token.type) {
  case TYPE_INT: append(buf, cap, "%d", t->token.att.integer); break;
  case TYPE_DOUBLE: append(buf, cap, "%g", t->token.att.decimal); break;
  case TYPE_STRING:
    append(buf, cap, "\"%s\"",
           t->token.att.string ? t->token.att.string : "(null)");
    break;
  default: {
    const char *o = op_str(t->token.type);
    if (o)
      append(buf, cap, "%s", o);
    else
      append(buf, cap, "<type %d>", (int)t->token.type);
  }
  }
  if (t->extra_att == UMINUS)
    append(buf, cap, "(u)");
}

static void fmt_expected(const exp_item_t *e, char *buf, size_t cap) {
  switch (e->kind) {
  case X_INT: append(buf, cap, "%d", e->i); break;
  case X_DBL: append(buf, cap, "%g", e->d); break;
  case X_STR: append(buf, cap, "\"%s\"", e->s); break;
  case X_NEG: append(buf, cap, "-(u)"); break;
  default: append(buf, cap, "%s", op_str(e->type)); break;
  }
}

#define BUF 1024

static void fmt_postfix_actual(const postfix_t *p, char *buf) {
  buf[0] = '\0';
  for (size_t i = 0; i < p->token_cnt; i++) {
    if (i)
      append(buf, BUF, " ");
    fmt_actual(&p->tokens[i], buf, BUF);
  }
}

static void fmt_postfix_expected(const exp_item_t *e, size_t n, char *buf) {
  buf[0] = '\0';
  for (size_t i = 0; i < n; i++) {
    if (i)
      append(buf, BUF, " ");
    fmt_expected(&e[i], buf, BUF);
  }
}

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static token_t cur;
static postfix_t out;

static void setup(void) {
  mock_reset();
  memset(&cur, 0, sizeof cur);
  memset(&out, 0, sizeof out);
}

/* parse the scripted expression (followed by LF + sentinel) into `out` */
static void parse_into_out(void) {
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  int rc = parse_expression(&cur, NULL, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(cur.type == TYPE_LF,
                "expression ended on token type %d, expected LF (%d)",
                (int)cur.type, (int)TYPE_LF);
  ck_assert_msg(mock_unread() == 1, "read past the end of the expression");
}

static bool item_matches(const symtable_token_t *a, const exp_item_t *e) {
  if (a->token.type != e->type)
    return false;
  switch (e->kind) {
  case X_INT:
    return a->extra_att == LITERAL && a->token.att.integer == e->i;
  case X_DBL:
    return a->extra_att == LITERAL && a->token.att.decimal == e->d;
  case X_STR:
    return a->extra_att == LITERAL && a->token.att.string != NULL &&
           strcmp(a->token.att.string, e->s) == 0;
  case X_BOOL:
    return a->extra_att == LITERAL;
  case X_NEG:
    return a->extra_att == UMINUS;
  case X_OP:
    /* binary '-' must not be marked as unary */
    return !(e->type == TYPE_MINUS && a->extra_att == UMINUS);
  }
  return false;
}

static void check_postfix(const exp_item_t *exp, size_t n) {
  char got[BUF], want[BUF];
  ck_assert_msg(out.tokens != NULL || n == 0, "output->tokens is NULL");
  fmt_postfix_actual(&out, got);
  fmt_postfix_expected(exp, n, want);

  ck_assert_msg(out.token_cnt == n,
                "postfix has %zu items, expected %zu\n  got:  %s\n  want: %s",
                out.token_cnt, n, got, want);
  for (size_t i = 0; i < n; i++) {
    ck_assert_msg(item_matches(&out.tokens[i], &exp[i]),
                  "postfix differs at item %zu\n  got:  %s\n  want: %s", i,
                  got, want);
  }
}

#define UNPAREN(...) __VA_ARGS__

#define PUSH(...)                                                              \
  do {                                                                         \
    token_t seq_[] = {__VA_ARGS__};                                            \
    for (size_t i_ = 0; i_ < sizeof seq_ / sizeof seq_[0]; i_++)               \
      mock_push(seq_[i_]);                                                     \
  } while (0)

/* PF(name, (input tokens...), (expected postfix...)) */
#define PF(name, input, expected)                                              \
  START_TEST(name) {                                                           \
    PUSH(UNPAREN input, LF, SENTINEL);                                         \
    parse_into_out();                                                          \
    exp_item_t exp_[] = {UNPAREN expected};                                    \
    check_postfix(exp_, sizeof exp_ / sizeof exp_[0]);                         \
  }                                                                            \
  END_TEST

/* TY(name, (input tokens...), VAL_xxx) */
#define TY(name, input, vtype)                                                 \
  START_TEST(name) {                                                           \
    PUSH(UNPAREN input, LF, SENTINEL);                                         \
    parse_into_out();                                                          \
    ck_assert_int_eq(out.expr_type, vtype);                                    \
  }                                                                            \
  END_TEST

/* ================================================================== */
/* single terms                                                        */
/* ================================================================== */

PF(pf_int, (N(42)), (E_INT(42)))
PF(pf_double, (D(1.5)), (E_DBL(1.5)))
PF(pf_string, (S("abc")), (E_STR("abc")))
PF(pf_true, (B_TRUE), (E_TRUE))
PF(pf_false, (B_FALSE), (E_FALSE))
PF(pf_paren_int, (LP, N(7), RP), (E_INT(7)))
PF(pf_triple_paren_int, (LP, LP, LP, N(7), RP, RP, RP), (E_INT(7)))

/* ================================================================== */
/* binary arithmetic                                                   */
/* ================================================================== */

PF(pf_add, (N(1), ADD, N(2)), (E_INT(1), E_INT(2), E_OP(PLUS)))
PF(pf_sub, (N(1), SUB, N(2)), (E_INT(1), E_INT(2), E_OP(MINUS)))
PF(pf_mul, (N(1), MUL, N(2)), (E_INT(1), E_INT(2), E_OP(MUL)))
PF(pf_div, (N(1), DIV, N(2)), (E_INT(1), E_INT(2), E_OP(DIV)))
PF(pf_add_strings, (S("a"), ADD, S("b")),
   (E_STR("a"), E_STR("b"), E_OP(PLUS)))
PF(pf_mul_doubles, (D(1.5), MUL, D(2.5)),
   (E_DBL(1.5), E_DBL(2.5), E_OP(MUL)))

/* ================================================================== */
/* associativity (left)                                                */
/* ================================================================== */

/* 1 - 2 - 3  ->  1 2 - 3 - */
PF(pf_sub_left_assoc, (N(1), SUB, N(2), SUB, N(3)),
   (E_INT(1), E_INT(2), E_OP(MINUS), E_INT(3), E_OP(MINUS)))
/* 8 / 4 / 2  ->  8 4 / 2 / */
PF(pf_div_left_assoc, (N(8), DIV, N(4), DIV, N(2)),
   (E_INT(8), E_INT(4), E_OP(DIV), E_INT(2), E_OP(DIV)))
/* 1 + 2 - 3  ->  1 2 + 3 - */
PF(pf_add_sub_left_assoc, (N(1), ADD, N(2), SUB, N(3)),
   (E_INT(1), E_INT(2), E_OP(PLUS), E_INT(3), E_OP(MINUS)))
/* 6 * 3 / 2  ->  6 3 * 2 / */
PF(pf_mul_div_left_assoc, (N(6), MUL, N(3), DIV, N(2)),
   (E_INT(6), E_INT(3), E_OP(MUL), E_INT(2), E_OP(DIV)))

/* ================================================================== */
/* precedence                                                          */
/* ================================================================== */

/* 1 + 2 * 3  ->  1 2 3 * + */
PF(pf_add_mul, (N(1), ADD, N(2), MUL, N(3)),
   (E_INT(1), E_INT(2), E_INT(3), E_OP(MUL), E_OP(PLUS)))
/* 1 * 2 + 3  ->  1 2 * 3 + */
PF(pf_mul_add, (N(1), MUL, N(2), ADD, N(3)),
   (E_INT(1), E_INT(2), E_OP(MUL), E_INT(3), E_OP(PLUS)))
/* 1 - 6 / 2  ->  1 6 2 / - */
PF(pf_sub_div, (N(1), SUB, N(6), DIV, N(2)),
   (E_INT(1), E_INT(6), E_INT(2), E_OP(DIV), E_OP(MINUS)))
/* 1 + 2 * 3 - 4 / 2  ->  1 2 3 * + 4 2 / - */
PF(pf_mixed_arith, (N(1), ADD, N(2), MUL, N(3), SUB, N(4), DIV, N(2)),
   (E_INT(1), E_INT(2), E_INT(3), E_OP(MUL), E_OP(PLUS), E_INT(4), E_INT(2),
    E_OP(DIV), E_OP(MINUS)))

/* ================================================================== */
/* parentheses                                                         */
/* ================================================================== */

/* (1 + 2) * 3  ->  1 2 + 3 * */
PF(pf_parens_left, (LP, N(1), ADD, N(2), RP, MUL, N(3)),
   (E_INT(1), E_INT(2), E_OP(PLUS), E_INT(3), E_OP(MUL)))
/* 1 * (2 + 3)  ->  1 2 3 + * */
PF(pf_parens_right, (N(1), MUL, LP, N(2), ADD, N(3), RP),
   (E_INT(1), E_INT(2), E_INT(3), E_OP(PLUS), E_OP(MUL)))
/* 1 - (2 - 3)  ->  1 2 3 - - */
PF(pf_parens_right_assoc, (N(1), SUB, LP, N(2), SUB, N(3), RP),
   (E_INT(1), E_INT(2), E_INT(3), E_OP(MINUS), E_OP(MINUS)))
/* (1 + 2) * (3 - 4)  ->  1 2 + 3 4 - * */
PF(pf_parens_both, (LP, N(1), ADD, N(2), RP, MUL, LP, N(3), SUB, N(4), RP),
   (E_INT(1), E_INT(2), E_OP(PLUS), E_INT(3), E_INT(4), E_OP(MINUS),
    E_OP(MUL)))
/* ((1 + 2)) -> 1 2 + */
PF(pf_double_parens, (LP, LP, N(1), ADD, N(2), RP, RP),
   (E_INT(1), E_INT(2), E_OP(PLUS)))

/* ================================================================== */
/* relational                                                          */
/* ================================================================== */

PF(pf_lt, (N(1), LT, N(2)), (E_INT(1), E_INT(2), E_OP(LT)))
PF(pf_le, (N(1), LE, N(2)), (E_INT(1), E_INT(2), E_OP(LEQ)))
PF(pf_gt, (N(1), GT, N(2)), (E_INT(1), E_INT(2), E_OP(GT)))
PF(pf_ge, (N(1), GE, N(2)), (E_INT(1), E_INT(2), E_OP(GEQ)))
PF(pf_eq, (N(1), EQ, N(2)), (E_INT(1), E_INT(2), E_OP(EQ)))
PF(pf_ne, (N(1), NE, N(2)), (E_INT(1), E_INT(2), E_OP(NEQ)))
/* 1 + 2 < 3 * 4  ->  1 2 + 3 4 * < */
PF(pf_arith_then_lt, (N(1), ADD, N(2), LT, N(3), MUL, N(4)),
   (E_INT(1), E_INT(2), E_OP(PLUS), E_INT(3), E_INT(4), E_OP(MUL),
    E_OP(LT)))
/* 1 < 2 == true  ->  1 2 < true == */
PF(pf_lt_then_eq, (N(1), LT, N(2), EQ, B_TRUE),
   (E_INT(1), E_INT(2), E_OP(LT), E_TRUE, E_OP(EQ)))
/* true == 1 < 2  ->  true 1 2 < == */
PF(pf_eq_then_lt, (B_TRUE, EQ, N(1), LT, N(2)),
   (E_TRUE, E_INT(1), E_INT(2), E_OP(LT), E_OP(EQ)))

/* ================================================================== */
/* logical                                                             */
/* ================================================================== */

/* 1 < 2 && 3 < 4  ->  1 2 < 3 4 < && */
PF(pf_and_of_compares, (N(1), LT, N(2), AND, N(3), LT, N(4)),
   (E_INT(1), E_INT(2), E_OP(LT), E_INT(3), E_INT(4), E_OP(LT), E_OP(AND)))
/* true || false && true  ->  true false true && || */
PF(pf_or_and, (B_TRUE, OR, B_FALSE, AND, B_TRUE),
   (E_TRUE, E_FALSE, E_TRUE, E_OP(AND), E_OP(OR)))
/* true && false || true  ->  true false && true || */
PF(pf_and_or, (B_TRUE, AND, B_FALSE, OR, B_TRUE),
   (E_TRUE, E_FALSE, E_OP(AND), E_TRUE, E_OP(OR)))
/* (true || false) && true  ->  true false || true && */
PF(pf_parens_or_and, (LP, B_TRUE, OR, B_FALSE, RP, AND, B_TRUE),
   (E_TRUE, E_FALSE, E_OP(OR), E_TRUE, E_OP(AND)))
/* !true  ->  true ! */
PF(pf_not, (NOT, B_TRUE), (E_TRUE, E_OP(NOT)))
/* !!true  ->  true ! ! */
PF(pf_not_not, (NOT, NOT, B_TRUE), (E_TRUE, E_OP(NOT), E_OP(NOT)))
/* !true && false  ->  true ! false && */
PF(pf_not_and, (NOT, B_TRUE, AND, B_FALSE),
   (E_TRUE, E_OP(NOT), E_FALSE, E_OP(AND)))
/* !(true && false)  ->  true false && ! */
PF(pf_not_parens, (NOT, LP, B_TRUE, AND, B_FALSE, RP),
   (E_TRUE, E_FALSE, E_OP(AND), E_OP(NOT)))

/* ================================================================== */
/* unary minus                                                         */
/* ================================================================== */

/* -5  ->  5 u- */
PF(pf_neg, (NEG, N(5)), (E_INT(5), E_NEG))
/* - -5  ->  5 u- u- */
PF(pf_neg_neg, (NEG, NEG, N(5)), (E_INT(5), E_NEG, E_NEG))
/* 1 - -2  ->  1 2 u- - */
PF(pf_sub_neg, (N(1), SUB, NEG, N(2)),
   (E_INT(1), E_INT(2), E_NEG, E_OP(MINUS)))
/* -1 * 2  ->  1 u- 2 * */
PF(pf_neg_mul, (NEG, N(1), MUL, N(2)),
   (E_INT(1), E_NEG, E_INT(2), E_OP(MUL)))
/* 2 * -1  ->  2 1 u- * */
PF(pf_mul_neg, (N(2), MUL, NEG, N(1)),
   (E_INT(2), E_INT(1), E_NEG, E_OP(MUL)))
/* -(1 + 2)  ->  1 2 + u- */
PF(pf_neg_parens, (NEG, LP, N(1), ADD, N(2), RP),
   (E_INT(1), E_INT(2), E_OP(PLUS), E_NEG))
/* (-1)  ->  1 u- */
PF(pf_paren_neg, (LP, NEG, N(1), RP), (E_INT(1), E_NEG))

/* ================================================================== */
/* resulting type (output->expr_type)                                  */
/* ================================================================== */

TY(ty_int, (N(1)), VAL_INT)
TY(ty_double, (D(1.5)), VAL_DOUBLE)
TY(ty_string, (S("a")), VAL_STRING)
TY(ty_bool, (B_TRUE), VAL_BOOLEAN)
TY(ty_int_arith, (LP, N(1), ADD, N(2), RP, MUL, N(3)), VAL_INT)
TY(ty_double_arith, (D(1.5), MUL, D(2.5)), VAL_DOUBLE)
TY(ty_string_concat, (S("a"), ADD, S("b")), VAL_STRING)
TY(ty_neg_int, (NEG, N(1)), VAL_INT)
TY(ty_compare, (N(1), LT, N(2)), VAL_BOOLEAN)
TY(ty_logical, (N(1), LT, N(2), AND, B_TRUE), VAL_BOOLEAN)
TY(ty_not, (NOT, B_FALSE), VAL_BOOLEAN)

/* ================================================================== */
/* suite                                                               */
/* ================================================================== */

static TCase *new_tcase(Suite *s, const char *name) {
  TCase *tc = tcase_create(name);
  tcase_add_checked_fixture(tc, setup, NULL);
  tcase_set_timeout(tc, 2);
  suite_add_tcase(s, tc);
  return tc;
}

#define T(t) tcase_add_test(tc, t)

static Suite *postfix_suite(void) {
  Suite *s = suite_create("postfix");
  TCase *tc;

  tc = new_tcase(s, "pf_terms");
  T(pf_int);
  T(pf_double);
  T(pf_string);
  T(pf_true);
  T(pf_false);
  T(pf_paren_int);
  T(pf_triple_paren_int);

  tc = new_tcase(s, "pf_arith");
  T(pf_add);
  T(pf_sub);
  T(pf_mul);
  T(pf_div);
  T(pf_add_strings);
  T(pf_mul_doubles);

  tc = new_tcase(s, "pf_assoc");
  T(pf_sub_left_assoc);
  T(pf_div_left_assoc);
  T(pf_add_sub_left_assoc);
  T(pf_mul_div_left_assoc);

  tc = new_tcase(s, "pf_precedence");
  T(pf_add_mul);
  T(pf_mul_add);
  T(pf_sub_div);
  T(pf_mixed_arith);

  tc = new_tcase(s, "pf_parens");
  T(pf_parens_left);
  T(pf_parens_right);
  T(pf_parens_right_assoc);
  T(pf_parens_both);
  T(pf_double_parens);

  tc = new_tcase(s, "pf_relational");
  T(pf_lt);
  T(pf_le);
  T(pf_gt);
  T(pf_ge);
  T(pf_eq);
  T(pf_ne);
  T(pf_arith_then_lt);
  T(pf_lt_then_eq);
  T(pf_eq_then_lt);

  tc = new_tcase(s, "pf_logical");
  T(pf_and_of_compares);
  T(pf_or_and);
  T(pf_and_or);
  T(pf_parens_or_and);
  T(pf_not);
  T(pf_not_not);
  T(pf_not_and);
  T(pf_not_parens);

  tc = new_tcase(s, "pf_unary_minus");
  T(pf_neg);
  T(pf_neg_neg);
  T(pf_sub_neg);
  T(pf_neg_mul);
  T(pf_mul_neg);
  T(pf_neg_parens);
  T(pf_paren_neg);

  tc = new_tcase(s, "pf_type");
  T(ty_int);
  T(ty_double);
  T(ty_string);
  T(ty_bool);
  T(ty_int_arith);
  T(ty_double_arith);
  T(ty_string_concat);
  T(ty_neg_int);
  T(ty_compare);
  T(ty_logical);
  T(ty_not);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(postfix_suite());
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

/**
 * @file tests/parser/expression/expr_test_common.h
 * @brief Shared helpers of test_postfix.c and test_semantic.c: input token
 *        builders, expected postfix items, running parse_expression() and
 *        comparing its output with readable failure messages.
 *
 * Header-only (static functions); include it from exactly one test file per
 * binary.
 *
 * Failure message legend:
 *   x        variable / literal          :Type  type of the item
 *   f()      function call (FUNC)        ^D     Int converted to Double
 *   .len     built-in member (VALMEM)           after this item
 *   ~twice   extension method (EXTKW)    -u     unary minus
 *   ()       Unit literal
 */
#ifndef EXPR_TEST_COMMON_H
#define EXPR_TEST_COMMON_H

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

static inline token_t mk(TokenType t) {
  token_t x;
  memset(&x, 0, sizeof x);
  x.type = t;
  return x;
}
static inline token_t mk_int(int v) {
  token_t x = mk(TYPE_INT);
  x.att.integer = v;
  return x;
}
static inline token_t mk_dbl(double v) {
  token_t x = mk(TYPE_DOUBLE);
  x.att.decimal = v;
  return x;
}
static inline token_t mk_str(TokenType t, const char *s) {
  token_t x = mk(t);
  x.att.string = (char *)s;
  return x;
}
/* token that starts a new line (needed after a trailing comma) */
static inline token_t on_new_line(token_t t) {
  t.nl_before = true;
  return t;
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
#define SEMI mk(TYPE_SEMICOLON)
#define DEDENT_ mk(TYPE_DEDENT)
#define EOF_ mk(TYPE_EOF)
/* CONTROL: tokens an expression stops at */
#define THEN_ mk(KEYWORD_THEN)
#define ELSE_ mk(KEYWORD_ELSE)
#define DO_ mk(KEYWORD_DO)
#define TO_ ID("to")
#define UNTIL_ ID("until")
#define BY_ ID("by")
#define SENTINEL ID("__sentinel__")

/* ================================================================== */
/* expected postfix items                                              */
/* ================================================================== */

/* identifier_type values; rename here if the enum changes */
#define K_TERM LITERAL
#define K_CALL FUNC
#define K_MEMBER VALMEM
#define K_EXT EXTKW

typedef enum { X_INT, X_DBL, X_STR, X_TOK, X_ID, X_OP } exp_kind_t;

typedef struct {
  exp_kind_t kind;
  TokenType tok;
  int i;
  double d;
  const char *s;    /* string literal / identifier name */
  int id_type;      /* checked for literals and identifiers */
  val_type_t vtype; /* checked by the full check only */
  bool conv;        /* impl_int_conversion, full check only */
  bool uminus;      /* checked for TYPE_MINUS */
} exp_item_t;

static inline exp_item_t ex(exp_kind_t k, TokenType t, val_type_t vt) {
  exp_item_t e;
  memset(&e, 0, sizeof e);
  e.kind = k;
  e.tok = t;
  e.vtype = vt;
  e.id_type = K_TERM;
  return e;
}
static inline exp_item_t e_int(int v) {
  exp_item_t e = ex(X_INT, TYPE_INT, VAL_INT);
  e.i = v;
  return e;
}
static inline exp_item_t e_dbl(double v) {
  exp_item_t e = ex(X_DBL, TYPE_DOUBLE, VAL_DOUBLE);
  e.d = v;
  return e;
}
static inline exp_item_t e_str(const char *s) {
  exp_item_t e = ex(X_STR, TYPE_STRING, VAL_STRING);
  e.s = s;
  return e;
}
static inline exp_item_t e_id(const char *name, int id_type, val_type_t vt) {
  exp_item_t e = ex(X_ID, TYPE_IDENTIFIER, vt);
  e.s = name;
  e.id_type = id_type;
  return e;
}
static inline exp_item_t e_neg(val_type_t vt) {
  exp_item_t e = ex(X_OP, TYPE_MINUS, vt);
  e.uminus = true;
  return e;
}
/* mark: the value of this item is converted Int -> Double */
static inline exp_item_t cv(exp_item_t e) {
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
#define EXT(name, vt) e_id((name), K_EXT, (vt))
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

static inline const char *tok_str(TokenType t) {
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

static inline const char *type_str(val_type_t t) {
  switch (t) {
  case VAL_INT: return "Int";
  case VAL_DOUBLE: return "Double";
  case VAL_STRING: return "String";
  case VAL_BOOLEAN: return "Boolean";
  case VAL_UNIT: return "Unit";
  case VAL_ANY: return "Any";
  case UNKNOWN: return "UNKNOWN";
  }
  return "?";
}

static inline void fmt_name(char *buf, const char *name, int id_type) {
  if (id_type == K_TERM)
    append(buf, "%s", name);
  else if (id_type == K_CALL)
    append(buf, "%s()", name);
  else if (id_type == K_MEMBER)
    append(buf, ".%s", name);
  else if (id_type == K_EXT)
    append(buf, "~%s", name);
  else
    append(buf, "%s<kind %d>", name, id_type);
}

static inline void fmt_actual(const symtable_token_t *t, char *buf,
                              bool full) {
  const token_t *k = &t->token;
  switch (k->type) {
  case TYPE_INT: append(buf, "%d", k->att.integer); break;
  case TYPE_DOUBLE: append(buf, "%g", k->att.decimal); break;
  case TYPE_STRING:
    append(buf, "\"%s\"", k->att.string ? k->att.string : "(null)");
    break;
  case TYPE_IDENTIFIER:
    fmt_name(buf, k->att.string ? k->att.string : "(null)",
             (int)t->identifier_type);
    break;
  default: {
    const char *o = tok_str(k->type);
    if (o)
      append(buf, "%s%s", o, t->uminus ? "u" : "");
    else
      append(buf, "<tok %d>", (int)k->type);
  }
  }
  if (full)
    append(buf, ":%s%s", type_str(t->type),
           t->impl_int_conversion ? "^D" : "");
}

static inline void fmt_expected(const exp_item_t *e, char *buf, bool full) {
  switch (e->kind) {
  case X_INT: append(buf, "%d", e->i); break;
  case X_DBL: append(buf, "%g", e->d); break;
  case X_STR: append(buf, "\"%s\"", e->s); break;
  case X_ID: fmt_name(buf, e->s, e->id_type); break;
  default:
    append(buf, "%s%s", tok_str(e->tok), e->uminus ? "u" : "");
    break;
  }
  if (full)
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

/* the caller owns output->tokens (parse_expression allocates it) */
static void teardown(void) {
  free(out.tokens);
  out.tokens = NULL;
}

/* the only place that calls parse_expression: adapt here if the API changes
 * (e.g. a symtable parameter is added) */
static inline int call_parse(token_t *first, token_t *lookahead,
                             postfix_t *o) {
  return parse_expression(first, lookahead, o);
}

#define UNPAREN(...) __VA_ARGS__

#define PUSH(...)                                                              \
  do {                                                                         \
    token_t seq_[] = {__VA_ARGS__};                                            \
    for (size_t i_ = 0; i_ < sizeof seq_ / sizeof seq_[0]; i_++)               \
      mock_push(seq_[i_]);                                                     \
  } while (0)

/* expression + follow + sentinel are scripted; parse and check that it
 * stopped on `follow` without reading past it */
static inline void parse_ok_until(token_t follow) {
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  int rc = call_parse(&cur, NULL, &out);
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(cur.type == follow.type,
                "expression ended on token type %d, expected %d",
                (int)cur.type, (int)follow.type);
  if (follow.type == TYPE_IDENTIFIER) {
    ck_assert_ptr_nonnull(cur.att.string);
    ck_assert_str_eq(cur.att.string, follow.att.string);
  }
  ck_assert_msg(mock_unread() == 1,
                "read past the end of the expression (%zu scripted tokens "
                "left, expected 1)",
                mock_unread());
}

/* registered as an exit test: returning normally is a failure */
static inline void parse_expect_exit(void) {
  ck_assert_int_eq(get_next_token(&cur), EXIT_SUCCESS);
  call_parse(&cur, NULL, &out);
  ck_abort_msg("parse_expression returned instead of exiting");
}

/* ================================================================== */
/* comparing the output                                                */
/* ================================================================== */

/* full == false: only the order and the kind of the items (postfix suite);
 * full == true:  also item types and Int->Double conversions */
static inline bool item_matches(const symtable_token_t *a,
                                const exp_item_t *e, bool full) {
  const token_t *t = &a->token;
  if (t->type != e->tok)
    return false;
  if (full && (a->type != e->vtype || a->impl_int_conversion != e->conv))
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

static inline void check_items(const exp_item_t *exp, size_t n, bool full) {
  char got[BUF] = "", want[BUF] = "";
  ck_assert_msg(out.tokens != NULL || n == 0, "output->tokens is NULL");
  for (size_t i = 0; i < out.token_cnt; i++) {
    if (i)
      append(got, " ");
    fmt_actual(&out.tokens[i], got, full);
  }
  for (size_t i = 0; i < n; i++) {
    if (i)
      append(want, " ");
    fmt_expected(&exp[i], want, full);
  }
  ck_assert_msg(out.token_cnt == n,
                "postfix has %zu items, expected %zu\n  got:  %s\n  want: %s",
                out.token_cnt, n, got, want);
  for (size_t i = 0; i < n; i++) {
    ck_assert_msg(item_matches(&out.tokens[i], &exp[i], full),
                  "postfix differs at item %zu\n  got:  %s\n  want: %s", i,
                  got, want);
  }
}

static inline void check_type(val_type_t type) {
  char got[BUF] = "";
  for (size_t i = 0; i < out.token_cnt; i++) {
    if (i)
      append(got, " ");
    fmt_actual(&out.tokens[i], got, true);
  }
  ck_assert_msg(out.expr_type == type,
                "expr_type is %s, expected %s\n  postfix: %s",
                type_str(out.expr_type), type_str(type), got);
}

/* ================================================================== */
/* symbol declarations for the `syms` argument of the test macros     */
/* ================================================================== */

#define NOSYMS ((void)0)
#define BUILTINS mock_sym_builtins()
#define V(name, vt) mock_sym_var((name), (vt))
#define V_OUTER(name, vt) mock_sym_var_outer((name), (vt))
/* F("f", ret, argc, param types...) */
#define F(name, ret, ...) mock_sym_func((name), (ret), __VA_ARGS__)
/* PARAMLISTS: F0("answer", ret); FL("add", ret, nlists, sizes..., types...) */
#define F0(name, ret) mock_sym_func_noparens((name), (ret))
#define FL(name, ret, ...) mock_sym_func_lists((name), (ret), __VA_ARGS__)
/* EXTKW: X(receiver, "name", ret, argc, types...); X0(receiver, "name", ret);
 *        XL(receiver, "name", ret, nlists, sizes..., types...) */
#define X(recv, name, ret, ...) mock_sym_ext((recv), (name), (ret), __VA_ARGS__)
#define X0(recv, name, ret) mock_sym_ext_noparens((recv), (name), (ret))
#define XL(recv, name, ret, ...)                                               \
  mock_sym_ext_lists((recv), (name), (ret), __VA_ARGS__)

/* ================================================================== */
/* suite helpers                                                       */
/* ================================================================== */

static inline TCase *new_tcase(Suite *s, const char *name, const char *tags) {
  TCase *tc = tcase_create(name);
  tcase_set_tags(tc, tags);
  tcase_add_checked_fixture(tc, setup, teardown);
  tcase_set_timeout(tc, 2);
  suite_add_tcase(s, tc);
  return tc;
}

#define T(t) tcase_add_test(tc, t)
#define T_EXIT(t, code) tcase_add_exit_test(tc, t, code)

static inline int run_suite(Suite *s) {
  SRunner *sr = srunner_create(s);
  /* error tests rely on exit(), which only works in fork mode; CK_FORK=no in
   * the environment still wins (for debugging) */
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

#endif

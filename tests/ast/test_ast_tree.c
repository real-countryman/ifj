/**
 * @file tests/ast/test_ast_tree.c
 * @brief More tests of the AST built by parse(): expressions in detail
 *        (precedence, associativity, unary operators, conversions, calls,
 *        members), every statement in more shapes, functions, extensions,
 *        scopes of variables, big programs and freeing the tree.
 *
 * Same setup as test_parser_ast.c: real scanner, parser, expression parser
 * and symtable, every test writes an IFJ26 program to stdin and calls
 * parse(). Fork mode is required (the scanner keeps static state).
 */

#include "ast/ast.h"
#include "error.h"
#include "parser.h"

#include <check.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

#define PROLOG "import ifj26.*\n"
#define MAIN "@main def main(): Unit =\n"

static ast_t *ast;

/* Parses `src`, which must be accepted, and keeps its AST in `ast`. */
static void parse_ok(const char *src) {
  FILE *f = tmpfile();
  ck_assert_msg(f != NULL, "tmpfile() failed");
  fputs(src, f);
  rewind(f);
  stdin = f;
  ck_assert_int_eq(parse(), EXIT_SUCCESS);
  ast = parser_get_ast();
}

/* For exit tests: parse() exits with the expected code. */
static void parse_only(const char *src) {
  FILE *f = tmpfile();
  fputs(src, f);
  rewind(f);
  stdin = f;
  parse();
}

static ast_func_t *func(const char *name) {
  for (ast_func_t *f = ast->first_func; f != NULL; f = f->next) {
    if (strcmp(f->name, name) == 0) {
      return f;
    }
  }
  ck_abort_msg("no function '%s' in the AST", name);
  return NULL;
}

static size_t func_cnt(void) {
  size_t n = 0;
  for (ast_func_t *f = ast->first_func; f != NULL; f = f->next) {
    n++;
  }
  return n;
}

static ast_stmt_t *stmt(ast_block_t *b, size_t i) {
  ck_assert_ptr_nonnull(b);
  ast_stmt_t *s = b->first;
  while (i-- > 0 && s != NULL) {
    s = s->next;
  }
  ck_assert_msg(s != NULL, "block has fewer statements");
  return s;
}

static size_t stmt_cnt(ast_block_t *b) {
  ck_assert_ptr_nonnull(b);
  size_t n = 0;
  for (ast_stmt_t *s = b->first; s != NULL; s = s->next) {
    n++;
  }
  return n;
}

/* i-th argument of an argument list */
static ast_expr_t *arg(ast_arglist_t *l, size_t i) {
  ck_assert_ptr_nonnull(l);
  ast_expr_t *e = l->args.first;
  while (i-- > 0 && e != NULL) {
    e = e->next;
  }
  ck_assert_msg(e != NULL, "argument list is shorter");
  return e;
}

static size_t arglist_cnt(ast_arglist_t *l) {
  size_t n = 0;
  for (; l != NULL; l = l->next) {
    n++;
  }
  return n;
}

static size_t paramlist_cnt(ast_paramlist_t *l) {
  size_t n = 0;
  for (; l != NULL; l = l->next) {
    n++;
  }
  return n;
}

/* the only statement of a one-line body is an expression statement */
static ast_expr_t *oneline(ast_block_t *b) {
  ck_assert_uint_eq(stmt_cnt(b), 1);
  ck_assert_int_eq(stmt(b, 0)->kind, AST_STMT_EXPR);
  return stmt(b, 0)->as.expr;
}

/* init of the i-th statement of main (a declaration) */
static ast_expr_t *init_of(size_t i) {
  ast_stmt_t *s = stmt(func("main")->body, i);
  ck_assert_int_eq(s->kind, AST_STMT_DECL);
  return s->as.decl.init;
}

/* expression of the i-th statement of main (an expression statement) */
static ast_expr_t *expr_of(size_t i) {
  ast_stmt_t *s = stmt(func("main")->body, i);
  ck_assert_int_eq(s->kind, AST_STMT_EXPR);
  return s->as.expr;
}

/* the argument of print(...) */
static ast_expr_t *printed(ast_expr_t *call) {
  ck_assert_int_eq(call->kind, AST_EXPR_CALL);
  ck_assert_str_eq(call->as.call.name, "print");
  return arg(call->as.call.arglists, 0);
}

static void assert_bin(ast_expr_t *e, ast_binop_t op) {
  ck_assert_int_eq(e->kind, AST_EXPR_BINARY);
  ck_assert_int_eq(e->as.binary.op, op);
}

static void assert_int(ast_expr_t *e, int v) {
  ck_assert_int_eq(e->kind, AST_EXPR_INT);
  ck_assert_int_eq(e->as.int_val, v);
}

static void assert_var(ast_expr_t *e, const char *name) {
  ck_assert_int_eq(e->kind, AST_EXPR_VAR);
  ck_assert_str_eq(e->as.var.name, name);
  ck_assert_int_ge(e->as.var.var_id, 0);
}

/* depth of the left spine of binary operators */
static size_t left_depth(ast_expr_t *e) {
  size_t d = 0;
  while (e->kind == AST_EXPR_BINARY) {
    e = e->as.binary.lhs;
    d++;
  }
  return d;
}

/* ------------------------------------------------------------------ */
/* literals                                                            */
/* ------------------------------------------------------------------ */

START_TEST(lit_int) {
  parse_ok(PROLOG MAIN "  val a = 0\n"
                       "  val b = 42\n"
                       "  val c = 2147483647\n"
                       "  print(a + b + c)\n");
  assert_int(init_of(0), 0);
  assert_int(init_of(1), 42);
  assert_int(init_of(2), 2147483647);
  ck_assert_int_eq(init_of(1)->type, VAL_INT);
  ck_assert(!init_of(1)->int2float);
}
END_TEST

START_TEST(lit_double) {
  parse_ok(PROLOG MAIN "  val a = 2.5\n"
                       "  val b = 0.125\n"
                       "  print(a + b)\n");
  ast_expr_t *a = init_of(0);
  ck_assert_int_eq(a->kind, AST_EXPR_DOUBLE);
  ck_assert_int_eq(a->type, VAL_DOUBLE);
  ck_assert_double_eq(a->as.double_val, 2.5);
  ck_assert_double_eq(init_of(1)->as.double_val, 0.125);
}
END_TEST

START_TEST(lit_string) {
  parse_ok(PROLOG MAIN "  val s = \"hello\"\n"
                       "  val e = \"\"\n"
                       "  print(s + e)\n");
  ast_expr_t *s = init_of(0);
  ck_assert_int_eq(s->kind, AST_EXPR_STRING);
  ck_assert_int_eq(s->type, VAL_STRING);
  ck_assert_str_eq(s->as.str_val, "hello");
  ck_assert_str_eq(init_of(1)->as.str_val, "");
  ck_assert_int_eq(stmt(func("main")->body, 0)->as.decl.type, VAL_STRING);
}
END_TEST

START_TEST(lit_bool) {
  parse_ok(PROLOG MAIN "  val t = true\n"
                       "  val f = false\n"
                       "  print(t && f)\n");
  ast_expr_t *t = init_of(0);
  ck_assert_int_eq(t->kind, AST_EXPR_BOOL);
  ck_assert_int_eq(t->type, VAL_BOOLEAN);
  ck_assert(t->as.bool_val);
  ck_assert(!init_of(1)->as.bool_val);
  ck_assert_int_eq(stmt(func("main")->body, 1)->as.decl.type, VAL_BOOLEAN);
}
END_TEST

START_TEST(lit_parenthesised) {
  parse_ok(PROLOG MAIN "  val a = ((((7))))\n"
                       "  print(a)\n");
  assert_int(init_of(0), 7); // parentheses leave no node
}
END_TEST

/* ------------------------------------------------------------------ */
/* operators: precedence, associativity                                */
/* ------------------------------------------------------------------ */

START_TEST(op_mul_before_add) {
  parse_ok(PROLOG MAIN "  val a = 1 + 2 * 3\n"
                       "  val b = 1 * 2 + 3\n"
                       "  print(a + b)\n");
  ast_expr_t *a = init_of(0);
  assert_bin(a, AST_BIN_ADD);
  assert_int(a->as.binary.lhs, 1);
  assert_bin(a->as.binary.rhs, AST_BIN_MUL);
  assert_int(a->as.binary.rhs->as.binary.lhs, 2);
  assert_int(a->as.binary.rhs->as.binary.rhs, 3);

  ast_expr_t *b = init_of(1);
  assert_bin(b, AST_BIN_ADD);
  assert_bin(b->as.binary.lhs, AST_BIN_MUL);
  assert_int(b->as.binary.rhs, 3);
}
END_TEST

START_TEST(op_div_and_sub) {
  parse_ok(PROLOG MAIN "  val a = 10 - 6 / 2\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0);
  assert_bin(a, AST_BIN_SUB);
  assert_int(a->as.binary.lhs, 10);
  assert_bin(a->as.binary.rhs, AST_BIN_DIV);
}
END_TEST

START_TEST(op_left_assoc_sub) {
  parse_ok(PROLOG MAIN "  val a = 10 - 3 - 2\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0); // (10 - 3) - 2
  assert_bin(a, AST_BIN_SUB);
  assert_int(a->as.binary.rhs, 2);
  assert_bin(a->as.binary.lhs, AST_BIN_SUB);
  assert_int(a->as.binary.lhs->as.binary.lhs, 10);
  assert_int(a->as.binary.lhs->as.binary.rhs, 3);
}
END_TEST

START_TEST(op_left_assoc_div) {
  parse_ok(PROLOG MAIN "  val a = 100 / 10 / 5\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0); // (100 / 10) / 5
  assert_bin(a, AST_BIN_DIV);
  assert_int(a->as.binary.rhs, 5);
  assert_bin(a->as.binary.lhs, AST_BIN_DIV);
}
END_TEST

START_TEST(op_parentheses_override) {
  parse_ok(PROLOG MAIN "  val a = (1 + 2) * 3\n"
                       "  val b = 10 - (3 - 2)\n"
                       "  print(a + b)\n");
  ast_expr_t *a = init_of(0);
  assert_bin(a, AST_BIN_MUL);
  assert_bin(a->as.binary.lhs, AST_BIN_ADD);
  assert_int(a->as.binary.rhs, 3);

  ast_expr_t *b = init_of(1);
  assert_bin(b, AST_BIN_SUB);
  assert_int(b->as.binary.lhs, 10);
  assert_bin(b->as.binary.rhs, AST_BIN_SUB);
}
END_TEST

START_TEST(op_long_chain) {
  parse_ok(PROLOG MAIN "  val s = 1 + 2 + 3 + 4 + 5 + 6 + 7 + 8 + 9 + 10 + 11 + "
                       "12 + 13 + 14 + 15 + 16 + 17 + 18 + 19 + 20\n"
                       "  print(s)\n");
  ast_expr_t *s = init_of(0);
  ck_assert_uint_eq(left_depth(s), 19); // left-deep
  assert_int(s->as.binary.rhs, 20);
  ast_expr_t *e = s;
  while (e->kind == AST_EXPR_BINARY) {
    e = e->as.binary.lhs;
  }
  assert_int(e, 1);
  ck_assert_int_eq(s->type, VAL_INT);
}
END_TEST

START_TEST(op_comparisons) {
  parse_ok(PROLOG MAIN "  val x = 1\n"
                       "  val a = x < 2\n"
                       "  val b = x <= 2\n"
                       "  val c = x > 2\n"
                       "  val d = x >= 2\n"
                       "  val e = x == 2\n"
                       "  val f = x != 2\n"
                       "  print(a)\n");
  ast_binop_t ops[] = {AST_BIN_LT, AST_BIN_LEQ, AST_BIN_GT,
                       AST_BIN_GEQ, AST_BIN_EQ, AST_BIN_NEQ};
  for (size_t i = 0; i < 6; i++) {
    ast_expr_t *e = init_of(i + 1);
    assert_bin(e, ops[i]);
    ck_assert_int_eq(e->type, VAL_BOOLEAN);
    assert_var(e->as.binary.lhs, "x");
    assert_int(e->as.binary.rhs, 2);
    ck_assert_int_eq(stmt(func("main")->body, i + 1)->as.decl.type,
                     VAL_BOOLEAN);
  }
}
END_TEST

START_TEST(op_comparison_of_sums) {
  parse_ok(PROLOG MAIN "  val a = 1 + 2 < 3 * 4\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0);
  assert_bin(a, AST_BIN_LT);
  assert_bin(a->as.binary.lhs, AST_BIN_ADD);
  assert_bin(a->as.binary.rhs, AST_BIN_MUL);
}
END_TEST

START_TEST(op_and_before_or) {
  parse_ok(PROLOG MAIN "  val a = true\n"
                       "  val b = false\n"
                       "  val c = true\n"
                       "  val x = a || b && c\n"
                       "  val y = a && b || c\n"
                       "  print(x)\n");
  ast_expr_t *x = init_of(3); // a || (b && c)
  assert_bin(x, AST_BIN_OR);
  assert_var(x->as.binary.lhs, "a");
  assert_bin(x->as.binary.rhs, AST_BIN_AND);

  ast_expr_t *y = init_of(4); // (a && b) || c
  assert_bin(y, AST_BIN_OR);
  assert_bin(y->as.binary.lhs, AST_BIN_AND);
  assert_var(y->as.binary.rhs, "c");
  ck_assert_int_eq(y->type, VAL_BOOLEAN);
}
END_TEST

START_TEST(op_relation_under_logic) {
  parse_ok(PROLOG MAIN "  val x = 5\n"
                       "  val ok = x > 0 && x < 10\n"
                       "  print(ok)\n");
  ast_expr_t *ok = init_of(1);
  assert_bin(ok, AST_BIN_AND);
  assert_bin(ok->as.binary.lhs, AST_BIN_GT);
  assert_bin(ok->as.binary.rhs, AST_BIN_LT);
}
END_TEST

START_TEST(op_unary_minus) {
  parse_ok(PROLOG MAIN "  val x = 3\n"
                       "  val a = -x\n"
                       "  val b = -(x + 1)\n"
                       "  val c = 2 * -x\n"
                       "  print(a + b + c)\n");
  ast_expr_t *a = init_of(1);
  ck_assert_int_eq(a->kind, AST_EXPR_UNARY);
  ck_assert_int_eq(a->as.unary.op, AST_UN_NEG);
  assert_var(a->as.unary.operand, "x");
  ck_assert_int_eq(a->type, VAL_INT);

  ast_expr_t *b = init_of(2);
  ck_assert_int_eq(b->as.unary.op, AST_UN_NEG);
  assert_bin(b->as.unary.operand, AST_BIN_ADD);

  ast_expr_t *c = init_of(3);
  assert_bin(c, AST_BIN_MUL);
  ck_assert_int_eq(c->as.binary.rhs->kind, AST_EXPR_UNARY);
}
END_TEST

START_TEST(op_minus_binary_vs_unary) {
  parse_ok(PROLOG MAIN "  val x = 3\n"
                       "  val a = x - 1\n"
                       "  val b = x - -1\n"
                       "  print(a + b)\n");
  assert_bin(init_of(1), AST_BIN_SUB);
  ast_expr_t *b = init_of(2);
  assert_bin(b, AST_BIN_SUB);
  ck_assert_int_eq(b->as.binary.rhs->kind, AST_EXPR_UNARY);
  ck_assert_int_eq(b->as.binary.rhs->as.unary.op, AST_UN_NEG);
}
END_TEST

START_TEST(op_double_negation) {
  parse_ok(PROLOG MAIN "  val x = 3\n"
                       "  val a = -(-x)\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(1);
  ck_assert_int_eq(a->kind, AST_EXPR_UNARY);
  ck_assert_int_eq(a->as.unary.operand->kind, AST_EXPR_UNARY);
  assert_var(a->as.unary.operand->as.unary.operand, "x");
}
END_TEST

START_TEST(op_not) {
  parse_ok(PROLOG MAIN "  val b = true\n"
                       "  val x = 1\n"
                       "  val n = !b\n"
                       "  val m = !(x < 2)\n"
                       "  val k = !b && b\n"
                       "  print(n)\n");
  ast_expr_t *n = init_of(2);
  ck_assert_int_eq(n->kind, AST_EXPR_UNARY);
  ck_assert_int_eq(n->as.unary.op, AST_UN_NOT);
  ck_assert_int_eq(n->type, VAL_BOOLEAN);

  ast_expr_t *m = init_of(3);
  ck_assert_int_eq(m->as.unary.op, AST_UN_NOT);
  assert_bin(m->as.unary.operand, AST_BIN_LT);

  ast_expr_t *k = init_of(4); // (!b) && b
  assert_bin(k, AST_BIN_AND);
  ck_assert_int_eq(k->as.binary.lhs->kind, AST_EXPR_UNARY);
}
END_TEST

START_TEST(op_string_concat) {
  parse_ok(PROLOG MAIN "  val a = \"x\"\n"
                       "  val b = a + \"y\" + a\n"
                       "  print(b)\n");
  ast_expr_t *b = init_of(1);
  assert_bin(b, AST_BIN_ADD);
  ck_assert_int_eq(b->type, VAL_STRING);
  assert_bin(b->as.binary.lhs, AST_BIN_ADD);
  ck_assert_int_eq(b->as.binary.lhs->as.binary.rhs->kind, AST_EXPR_STRING);
}
END_TEST

START_TEST(op_types_of_results) {
  parse_ok(PROLOG MAIN "  val i = 1 + 2\n"
                       "  val d = 1.5 * 2.0\n"
                       "  val q = 7 / 2\n"
                       "  print(i)\n");
  ck_assert_int_eq(init_of(0)->type, VAL_INT);
  ck_assert_int_eq(init_of(1)->type, VAL_DOUBLE);
  ck_assert_int_eq(init_of(2)->type, VAL_INT);
  ck_assert_int_eq(stmt(func("main")->body, 1)->as.decl.type, VAL_DOUBLE);
}
END_TEST

/* ------------------------------------------------------------------ */
/* Int -> Double conversions in expressions                            */
/* ------------------------------------------------------------------ */

START_TEST(conv_int_plus_double) {
  parse_ok(PROLOG MAIN "  val a = 1 + 2.5\n"
                       "  val b = 2.5 + 1\n"
                       "  print(a + b)\n");
  ast_expr_t *a = init_of(0);
  ck_assert_int_eq(a->type, VAL_DOUBLE);
  ck_assert(a->as.binary.lhs->int2float);
  ck_assert(!a->as.binary.rhs->int2float);

  ast_expr_t *b = init_of(1);
  ck_assert(!b->as.binary.lhs->int2float);
  ck_assert(b->as.binary.rhs->int2float);
}
END_TEST

START_TEST(conv_on_inner_node) {
  parse_ok(PROLOG MAIN "  val a = (1 + 2) + 2.5\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0);
  ast_expr_t *inner = a->as.binary.lhs;
  assert_bin(inner, AST_BIN_ADD);
  ck_assert_int_eq(inner->type, VAL_INT);
  ck_assert(inner->int2float); // whole Int subtree is converted once
  ck_assert(!inner->as.binary.lhs->int2float);
  ck_assert(!inner->as.binary.rhs->int2float);
}
END_TEST

START_TEST(conv_variable_operand) {
  parse_ok(PROLOG MAIN "  val i = 3\n"
                       "  val d = 0.5\n"
                       "  val r = i * d\n"
                       "  val c = i < d\n"
                       "  print(r)\n");
  ast_expr_t *r = init_of(2);
  ck_assert_int_eq(r->type, VAL_DOUBLE);
  ck_assert(r->as.binary.lhs->int2float);
  ast_expr_t *c = init_of(3);
  ck_assert_int_eq(c->type, VAL_BOOLEAN);
  ck_assert(c->as.binary.lhs->int2float);
}
END_TEST

START_TEST(conv_none_without_double) {
  parse_ok(PROLOG MAIN "  val a = 1 + 2 * 3 - 4\n"
                       "  print(a)\n");
  ast_expr_t *stack[16];
  size_t n = 0;
  stack[n++] = init_of(0);
  while (n > 0) {
    ast_expr_t *e = stack[--n];
    ck_assert(!e->int2float);
    if (e->kind == AST_EXPR_BINARY) {
      stack[n++] = e->as.binary.lhs;
      stack[n++] = e->as.binary.rhs;
    }
  }
}
END_TEST

/* ------------------------------------------------------------------ */
/* calls                                                               */
/* ------------------------------------------------------------------ */

START_TEST(call_builtin_types) {
  parse_ok(PROLOG MAIN "  val i = readInt()\n"
                       "  val d = readDouble()\n"
                       "  val s = readLine()\n"
                       "  val b = readBoolean()\n"
                       "  print(i)\n");
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN};
  const char *n[] = {"readInt", "readDouble", "readLine", "readBoolean"};
  for (size_t i = 0; i < 4; i++) {
    ast_expr_t *c = init_of(i);
    ck_assert_int_eq(c->kind, AST_EXPR_CALL);
    ck_assert_str_eq(c->as.call.name, n[i]);
    ck_assert_int_eq(c->type, t[i]);
    ck_assert_uint_eq(arglist_cnt(c->as.call.arglists), 1); // ()
    ck_assert_uint_eq(c->as.call.arglists->args.cnt, 0);
    ck_assert_int_eq(stmt(func("main")->body, i)->as.decl.type, t[i]);
  }
}
END_TEST

START_TEST(call_builtin_args) {
  parse_ok(PROLOG MAIN "  val s = \"abcdef\"\n"
                       "  val p = subStr(s, 1, 3)\n"
                       "  val o = ord(s, 2)\n"
                       "  val c = chr(65)\n"
                       "  val l = strLength(s)\n"
                       "  print(p + c)\n");
  ast_expr_t *p = init_of(1);
  ck_assert_str_eq(p->as.call.name, "subStr");
  ck_assert_uint_eq(p->as.call.arglists->args.cnt, 3);
  assert_var(arg(p->as.call.arglists, 0), "s");
  assert_int(arg(p->as.call.arglists, 1), 1);
  assert_int(arg(p->as.call.arglists, 2), 3);
  ck_assert_int_eq(p->type, VAL_STRING);

  ck_assert_int_eq(init_of(2)->type, VAL_INT);
  ck_assert_uint_eq(init_of(2)->as.call.arglists->args.cnt, 2);
  ck_assert_int_eq(init_of(3)->type, VAL_STRING);
  ck_assert_int_eq(init_of(4)->type, VAL_INT);
}
END_TEST

START_TEST(call_argument_order) {
  parse_ok(PROLOG "def f(a: Int, b: Int, c: Int, d: Int): Int = a\n"
                  MAIN "  print(f(1, 2, 3, 4))\n");
  ast_expr_t *f = printed(expr_of(0));
  ck_assert_str_eq(f->as.call.name, "f");
  for (int i = 0; i < 4; i++) {
    assert_int(arg(f->as.call.arglists, (size_t)i), i + 1);
  }
  ck_assert_int_eq(f->type, VAL_INT);
}
END_TEST

START_TEST(call_expression_args) {
  parse_ok(PROLOG "def f(a: Int, b: Int): Int = a + b\n"
                  MAIN "  val x = 2\n"
                       "  print(f(1 + x, x * (3 - 1)))\n");
  ast_expr_t *f = printed(expr_of(1));
  assert_bin(arg(f->as.call.arglists, 0), AST_BIN_ADD);
  ast_expr_t *b = arg(f->as.call.arglists, 1);
  assert_bin(b, AST_BIN_MUL);
  assert_bin(b->as.binary.rhs, AST_BIN_SUB);
}
END_TEST

START_TEST(call_nested) {
  parse_ok(PROLOG "def g(x: Int): Int = x\n"
                  "def f(a: Int, b: Int): Int = a\n"
                  MAIN "  print(f(g(g(1)), g(2)))\n");
  ast_expr_t *f = printed(expr_of(0));
  ast_expr_t *g1 = arg(f->as.call.arglists, 0);
  ck_assert_str_eq(g1->as.call.name, "g");
  ast_expr_t *g2 = arg(g1->as.call.arglists, 0);
  ck_assert_str_eq(g2->as.call.name, "g");
  assert_int(arg(g2->as.call.arglists, 0), 1);
  ast_expr_t *g3 = arg(f->as.call.arglists, 1);
  assert_int(arg(g3->as.call.arglists, 0), 2);
}
END_TEST

START_TEST(call_in_operators) {
  parse_ok(PROLOG "def g(x: Int): Int = x\n"
                  MAIN "  val a = g(1) + g(2) * g(3)\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0);
  assert_bin(a, AST_BIN_ADD);
  ck_assert_int_eq(a->as.binary.lhs->kind, AST_EXPR_CALL);
  assert_bin(a->as.binary.rhs, AST_BIN_MUL);
  ck_assert_int_eq(a->as.binary.rhs->as.binary.rhs->kind, AST_EXPR_CALL);
}
END_TEST

START_TEST(call_as_statement) {
  parse_ok(PROLOG "def side(): Unit =\n"
                  "  print(1)\n"
                  MAIN "  side()\n"
                       "  print(2)\n");
  ast_expr_t *s = expr_of(0);
  ck_assert_int_eq(s->kind, AST_EXPR_CALL);
  ck_assert_str_eq(s->as.call.name, "side");
  ck_assert_int_eq(s->type, VAL_UNIT);
}
END_TEST

START_TEST(call_without_parentheses) {
  parse_ok(PROLOG "def answer: Int = 42\n"
                  MAIN "  val a = answer + 1\n"
                       "  print(a)\n");
  ast_expr_t *c = init_of(0)->as.binary.lhs;
  ck_assert_int_eq(c->kind, AST_EXPR_CALL);
  ck_assert_str_eq(c->as.call.name, "answer");
  ck_assert_ptr_null(c->as.call.arglists);
  ck_assert_int_eq(c->type, VAL_INT);
}
END_TEST

START_TEST(call_paramlists) {
  parse_ok(PROLOG "def add(a: Int)(b: Int, c: Int)(): Int = a + b + c\n"
                  MAIN "  print(add(1)(2, 3)())\n");
  ast_expr_t *c = printed(expr_of(0));
  ck_assert_uint_eq(arglist_cnt(c->as.call.arglists), 3);
  ck_assert_uint_eq(c->as.call.arglists->args.cnt, 1);
  ck_assert_uint_eq(c->as.call.arglists->next->args.cnt, 2);
  ck_assert_uint_eq(c->as.call.arglists->next->next->args.cnt, 0);
  assert_int(arg(c->as.call.arglists->next, 1), 3);

  ast_paramlist_t *pl = func("add")->param_lists;
  ck_assert_uint_eq(paramlist_cnt(pl), 3);
  ck_assert_uint_eq(pl->next->cnt, 2);
  ck_assert_uint_eq(pl->next->next->cnt, 0);
}
END_TEST

START_TEST(call_paramlists_nested_args) {
  parse_ok(PROLOG "def k(a: Int)(b: Int): Int = a * b\n"
                  MAIN "  print(k(k(1)(2))(k(3)(4)))\n");
  ast_expr_t *c = printed(expr_of(0));
  ck_assert_uint_eq(arglist_cnt(c->as.call.arglists), 2);
  ast_expr_t *in1 = arg(c->as.call.arglists, 0);
  ast_expr_t *in2 = arg(c->as.call.arglists->next, 0);
  ck_assert_uint_eq(arglist_cnt(in1->as.call.arglists), 2);
  ck_assert_uint_eq(arglist_cnt(in2->as.call.arglists), 2);
  assert_int(arg(in2->as.call.arglists->next, 0), 4);
}
END_TEST

START_TEST(call_recursive) {
  parse_ok(PROLOG "def fact(n: Int): Int =\n"
                  "  if n <= 1 then\n"
                  "    return 1\n"
                  "  n * fact(n - 1)\n"
                  MAIN "  print(fact(5))\n");
  ast_block_t *b = func("fact")->body;
  ast_expr_t *last = stmt(b, 1)->as.expr;
  assert_bin(last, AST_BIN_MUL);
  ast_expr_t *rec = last->as.binary.rhs;
  ck_assert_str_eq(rec->as.call.name, "fact");
  ck_assert_int_eq(rec->type, VAL_INT); // registered before its body
  assert_bin(arg(rec->as.call.arglists, 0), AST_BIN_SUB);
}
END_TEST

START_TEST(call_int_arg_to_double_param) {
  parse_ok(PROLOG "def half(x: Double): Double = x / 2.0\n"
                  MAIN "  print(half(3))\n");
  ast_expr_t *c = printed(expr_of(0));
  ck_assert_int_eq(arg(c->as.call.arglists, 0)->type, VAL_INT);
  ck_assert_int_eq(c->type, VAL_DOUBLE);
}
END_TEST

/* ------------------------------------------------------------------ */
/* VALMEM / EXTKW members                                              */
/* ------------------------------------------------------------------ */

START_TEST(member_valmem) {
  parse_ok(PROLOG MAIN "  val s = \"abc\"\n"
                       "  val d = 2.75\n"
                       "  val i = 5\n"
                       "  val a = s.length\n"
                       "  val b = d.floor\n"
                       "  val c = d.toInt\n"
                       "  val e = i.toString\n"
                       "  print(e)\n");
  struct {
    const char *name;
    const char *recv;
    val_type_t type;
  } m[] = {{"length", "s", VAL_INT},
           {"floor", "d", VAL_DOUBLE},
           {"toInt", "d", VAL_INT},
           {"toString", "i", VAL_STRING}};
  for (size_t k = 0; k < 4; k++) {
    ast_expr_t *e = init_of(3 + k);
    ck_assert_int_eq(e->kind, AST_EXPR_MEMBER);
    ck_assert_str_eq(e->as.member.name, m[k].name);
    assert_var(e->as.member.receiver, m[k].recv);
    ck_assert_ptr_null(e->as.member.arglists);
    ck_assert_int_eq(e->type, m[k].type);
  }
}
END_TEST

START_TEST(member_chain) {
  parse_ok(PROLOG MAIN "  val i = 12345\n"
                       "  val n = i.toString.length\n"
                       "  print(n)\n");
  ast_expr_t *n = init_of(1);
  ck_assert_int_eq(n->kind, AST_EXPR_MEMBER);
  ck_assert_str_eq(n->as.member.name, "length");
  ast_expr_t *inner = n->as.member.receiver;
  ck_assert_int_eq(inner->kind, AST_EXPR_MEMBER);
  ck_assert_str_eq(inner->as.member.name, "toString");
  assert_var(inner->as.member.receiver, "i");
  ck_assert_int_eq(n->type, VAL_INT);
}
END_TEST

START_TEST(member_in_arithmetic) {
  parse_ok(PROLOG MAIN "  val s = \"abc\"\n"
                       "  val n = s.length * 2 + 1\n"
                       "  print(n)\n");
  ast_expr_t *n = init_of(1);
  assert_bin(n, AST_BIN_ADD);
  ast_expr_t *mul = n->as.binary.lhs;
  assert_bin(mul, AST_BIN_MUL);
  ck_assert_int_eq(mul->as.binary.lhs->kind, AST_EXPR_MEMBER);
}
END_TEST

START_TEST(member_on_parenthesised) {
  parse_ok(PROLOG MAIN "  val a = \"ab\"\n"
                       "  val n = (a + \"cd\").length\n"
                       "  print(n)\n");
  ast_expr_t *n = init_of(1);
  ck_assert_int_eq(n->kind, AST_EXPR_MEMBER);
  assert_bin(n->as.member.receiver, AST_BIN_ADD);
  ck_assert_int_eq(n->type, VAL_INT);
}
END_TEST

START_TEST(member_extension_args) {
  parse_ok(PROLOG "extension (v: Int)\n"
                  "  def add(a: Int)(b: Int): Int = v + a + b\n"
                  "  def neg: Int = 0 - v\n"
                  MAIN "  val x = 1\n"
                       "  print(x.add(2)(3) + x.neg)\n");
  ast_expr_t *sum = printed(expr_of(1));
  ast_expr_t *add = sum->as.binary.lhs;
  ck_assert_int_eq(add->kind, AST_EXPR_MEMBER);
  ck_assert_str_eq(add->as.member.name, "add");
  ck_assert_uint_eq(arglist_cnt(add->as.member.arglists), 2);
  assert_int(arg(add->as.member.arglists->next, 0), 3);
  assert_var(add->as.member.receiver, "x");
  ck_assert_int_eq(add->type, VAL_INT);

  ast_expr_t *neg = sum->as.binary.rhs;
  ck_assert_str_eq(neg->as.member.name, "neg");
  ck_assert_ptr_null(neg->as.member.arglists);
}
END_TEST

START_TEST(member_extension_on_string) {
  parse_ok(PROLOG "extension (s: String)\n"
                  "  def shout: String = s + \"!\"\n"
                  MAIN "  val w = \"hi\"\n"
                       "  print(w.shout)\n");
  ast_func_t *sh = func("shout");
  ck_assert_int_eq(sh->receiver->type, VAL_STRING);
  ck_assert_int_eq(sh->ret_type, VAL_STRING);
  ast_expr_t *m = printed(expr_of(1));
  ck_assert_int_eq(m->kind, AST_EXPR_MEMBER);
  ck_assert_int_eq(m->type, VAL_STRING);
}
END_TEST

/* ------------------------------------------------------------------ */
/* declarations and assignment                                         */
/* ------------------------------------------------------------------ */

START_TEST(decl_types_inferred) {
  parse_ok(PROLOG MAIN "  val a = 1\n"
                       "  val b = 1.0\n"
                       "  val c = \"c\"\n"
                       "  val d = true\n"
                       "  print(a)\n");
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN};
  for (size_t i = 0; i < 4; i++) {
    ast_stmt_t *s = stmt(func("main")->body, i);
    ck_assert_int_eq(s->as.decl.type, t[i]);
    ck_assert(!s->as.decl.is_var);
  }
}
END_TEST

START_TEST(decl_declared_types) {
  parse_ok(PROLOG MAIN "  var a: Int = 1\n"
                       "  var b: Double = 2.5\n"
                       "  var c: String = \"x\"\n"
                       "  var d: Boolean = false\n"
                       "  print(a)\n");
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN};
  for (size_t i = 0; i < 4; i++) {
    ast_stmt_t *s = stmt(func("main")->body, i);
    ck_assert(s->as.decl.is_var);
    ck_assert_int_eq(s->as.decl.type, t[i]);
    ck_assert_ptr_nonnull(s->as.decl.init);
  }
}
END_TEST

START_TEST(decl_double_from_int) {
  parse_ok(PROLOG MAIN "  val d: Double = 3\n"
                       "  print(d)\n");
  ast_stmt_t *s = stmt(func("main")->body, 0);
  ck_assert_int_eq(s->as.decl.type, VAL_DOUBLE);
  ck_assert_int_eq(s->as.decl.init->type, VAL_INT);
}
END_TEST

START_TEST(decl_unique_ids) {
  parse_ok(PROLOG MAIN "  val a = 1\n"
                       "  val b = 2\n"
                       "  var c = 3\n"
                       "  val d = a + b + c\n"
                       "  print(d)\n");
  ast_block_t *b = func("main")->body;
  int ids[4];
  for (size_t i = 0; i < 4; i++) {
    ids[i] = stmt(b, i)->as.decl.var_id;
    ck_assert_int_ge(ids[i], 0);
    for (size_t j = 0; j < i; j++) {
      ck_assert_int_ne(ids[i], ids[j]);
    }
  }
  // d = (a + b) + c refers to the three earlier ids
  ast_expr_t *d = stmt(b, 3)->as.decl.init;
  ck_assert_int_eq(d->as.binary.rhs->as.var.var_id, ids[2]);
  ck_assert_int_eq(d->as.binary.lhs->as.binary.lhs->as.var.var_id, ids[0]);
  ck_assert_int_eq(d->as.binary.lhs->as.binary.rhs->as.var.var_id, ids[1]);
}
END_TEST

START_TEST(decl_init_is_expression) {
  parse_ok(PROLOG "def f(x: Int): Int = x\n"
                  MAIN "  val a = f(2) * (3 + 4)\n"
                       "  print(a)\n");
  ast_expr_t *a = init_of(0);
  assert_bin(a, AST_BIN_MUL);
  ck_assert_int_eq(a->as.binary.lhs->kind, AST_EXPR_CALL);
}
END_TEST

START_TEST(assign_many) {
  parse_ok(PROLOG MAIN "  var x = 0\n"
                       "  x = 1\n"
                       "  x = x + 1\n"
                       "  x = x * x\n"
                       "  print(x)\n");
  ast_block_t *b = func("main")->body;
  int id = stmt(b, 0)->as.decl.var_id;
  for (size_t i = 1; i <= 3; i++) {
    ast_stmt_t *s = stmt(b, i);
    ck_assert_int_eq(s->kind, AST_STMT_ASSIGN);
    ck_assert_str_eq(s->as.assign.name, "x");
    ck_assert_int_eq(s->as.assign.var_id, id);
  }
  assert_int(stmt(b, 1)->as.assign.value, 1);
  assert_bin(stmt(b, 3)->as.assign.value, AST_BIN_MUL);
}
END_TEST

START_TEST(assign_string_and_bool) {
  parse_ok(PROLOG MAIN "  var s = \"a\"\n"
                       "  var b = true\n"
                       "  s = s + \"b\"\n"
                       "  b = !b\n"
                       "  print(s)\n");
  ast_block_t *body = func("main")->body;
  ck_assert_int_eq(stmt(body, 2)->as.assign.value->type, VAL_STRING);
  ck_assert_int_eq(stmt(body, 3)->as.assign.value->kind, AST_EXPR_UNARY);
}
END_TEST

START_TEST(assign_in_inner_block_to_outer) {
  parse_ok(PROLOG MAIN "  var total = 0\n"
                       "  for i <- 1 to 3 do\n"
                       "    total = total + i\n"
                       "  print(total)\n");
  ast_block_t *b = func("main")->body;
  int outer = stmt(b, 0)->as.decl.var_id;
  ast_stmt_t *loop = stmt(b, 1);
  ast_stmt_t *set = stmt(loop->as.for_loop.body, 0);
  ck_assert_int_eq(set->as.assign.var_id, outer);
  ast_expr_t *v = set->as.assign.value;
  ck_assert_int_eq(v->as.binary.lhs->as.var.var_id, outer);
  ck_assert_int_eq(v->as.binary.rhs->as.var.var_id, loop->as.for_loop.var_id);
}
END_TEST

START_TEST(assign_to_for_variable) {
  parse_only(PROLOG MAIN "  for i <- 1 to 3 do\n"
                         "    i = 5\n");
}
END_TEST

START_TEST(assign_double_from_string) {
  parse_only(PROLOG MAIN "  var d = 1.5\n"
                         "  d = \"x\"\n");
}
END_TEST

START_TEST(assign_int_from_double) {
  parse_only(PROLOG MAIN "  var i = 1\n"
                         "  i = 2.5\n");
}
END_TEST

START_TEST(assign_undeclared_in_function) {
  parse_only(PROLOG "def f(): Unit =\n"
                    "  missing = 1\n"
                    MAIN "  f()\n");
}
END_TEST

/* ------------------------------------------------------------------ */
/* scopes and unique ids                                               */
/* ------------------------------------------------------------------ */

START_TEST(scope_while_shadow) {
  parse_ok(PROLOG MAIN "  val x = 1\n"
                       "  var go = true\n"
                       "  while go do\n"
                       "    val x = 2.5\n"
                       "    print(x)\n"
                       "    go = false\n"
                       "  print(x)\n");
  ast_block_t *b = func("main")->body;
  int outer = stmt(b, 0)->as.decl.var_id;
  ast_block_t *wb = stmt(b, 2)->as.while_loop.body;
  ast_stmt_t *inner = stmt(wb, 0);
  ck_assert_int_eq(inner->as.decl.type, VAL_DOUBLE);
  ck_assert_int_ne(inner->as.decl.var_id, outer);
  ck_assert_int_eq(printed(stmt(wb, 1)->as.expr)->as.var.var_id,
                   inner->as.decl.var_id);
  ck_assert_int_eq(printed(stmt(b, 3)->as.expr)->as.var.var_id, outer);
}
END_TEST

START_TEST(scope_same_loop_var_twice) {
  parse_ok(PROLOG MAIN "  for i <- 0 until 2 do print(i)\n"
                       "  for i <- 0 until 3 do print(i)\n");
  ast_block_t *b = func("main")->body;
  ast_stmt_t *l1 = stmt(b, 0);
  ast_stmt_t *l2 = stmt(b, 1);
  ck_assert_int_ne(l1->as.for_loop.var_id, l2->as.for_loop.var_id);
  ck_assert_int_eq(printed(oneline(l2->as.for_loop.body))->as.var.var_id,
                   l2->as.for_loop.var_id);
}
END_TEST

START_TEST(scope_nested_loops) {
  parse_ok(PROLOG MAIN "  for i <- 0 until 3 do\n"
                       "    for j <- 0 until i do\n"
                       "      print(i * j)\n");
  ast_stmt_t *outer = stmt(func("main")->body, 0);
  ast_stmt_t *inner = stmt(outer->as.for_loop.body, 0);
  ck_assert_int_eq(inner->kind, AST_STMT_FOR);
  ck_assert_int_eq(inner->as.for_loop.to->as.var.var_id,
                   outer->as.for_loop.var_id);
  ast_expr_t *mul = printed(oneline(inner->as.for_loop.body));
  ck_assert_int_eq(mul->as.binary.lhs->as.var.var_id,
                   outer->as.for_loop.var_id);
  ck_assert_int_eq(mul->as.binary.rhs->as.var.var_id,
                   inner->as.for_loop.var_id);
}
END_TEST

START_TEST(scope_params_per_function) {
  parse_ok(PROLOG "def f(x: Int): Int = x\n"
                  "def g(x: Int): Int = x + 1\n"
                  MAIN "  print(f(1) + g(2))\n");
  ast_param_t *fx = func("f")->param_lists->first;
  ast_param_t *gx = func("g")->param_lists->first;
  ck_assert_int_ne(fx->var_id, gx->var_id);
  ck_assert_int_eq(oneline(func("f")->body)->as.var.var_id, fx->var_id);
  ck_assert_int_eq(oneline(func("g")->body)->as.binary.lhs->as.var.var_id,
                   gx->var_id);
}
END_TEST

START_TEST(scope_local_shadows_param) {
  parse_ok(PROLOG "def f(x: Int): Int =\n"
                  "  if x > 0 then\n"
                  "    val x = 10\n"
                  "    return x\n"
                  "  x\n"
                  MAIN "  print(f(1))\n");
  ast_func_t *f = func("f");
  int param = f->param_lists->first->var_id;
  ast_block_t *then_blk = stmt(f->body, 0)->as.expr->as.if_expr.then_blk;
  int local = stmt(then_blk, 0)->as.decl.var_id;
  ck_assert_int_ne(param, local);
  ck_assert_int_eq(stmt(then_blk, 1)->as.expr->as.var.var_id, local);
  ck_assert_int_eq(stmt(f->body, 1)->as.expr->as.var.var_id, param);
}
END_TEST

START_TEST(scope_all_ids_distinct) {
  parse_ok(PROLOG "def f(a: Int, b: Int): Int =\n"
                  "  val c = a + b\n"
                  "  c\n"
                  MAIN "  val d = 1\n"
                       "  for e <- 0 until 2 do\n"
                       "    val g = e\n"
                       "    print(g)\n"
                       "  print(f(d, d))\n");
  int ids[8];
  size_t n = 0;
  ast_func_t *f = func("f");
  for (ast_param_t *p = f->param_lists->first; p != NULL; p = p->next) {
    ids[n++] = p->var_id;
  }
  ids[n++] = stmt(f->body, 0)->as.decl.var_id;
  ast_block_t *mb = func("main")->body;
  ids[n++] = stmt(mb, 0)->as.decl.var_id;
  ast_stmt_t *loop = stmt(mb, 1);
  ids[n++] = loop->as.for_loop.var_id;
  ids[n++] = stmt(loop->as.for_loop.body, 0)->as.decl.var_id;
  for (size_t i = 0; i < n; i++) {
    ck_assert_int_ge(ids[i], 0);
    for (size_t j = 0; j < i; j++) {
      ck_assert_int_ne(ids[i], ids[j]);
    }
  }
}
END_TEST

/* ------------------------------------------------------------------ */
/* while                                                               */
/* ------------------------------------------------------------------ */

START_TEST(while_complex_condition) {
  parse_ok(PROLOG MAIN "  var i = 0\n"
                       "  var go = true\n"
                       "  while i < 10 && go do\n"
                       "    i = i + 1\n"
                       "    go = i != 5\n");
  ast_stmt_t *w = stmt(func("main")->body, 2);
  ck_assert_int_eq(w->kind, AST_STMT_WHILE);
  assert_bin(w->as.while_loop.cond, AST_BIN_AND);
  ck_assert_int_eq(w->as.while_loop.cond->type, VAL_BOOLEAN);
  ast_stmt_t *g = stmt(w->as.while_loop.body, 1);
  assert_bin(g->as.assign.value, AST_BIN_NEQ);
}
END_TEST

START_TEST(while_nested) {
  parse_ok(PROLOG MAIN "  var i = 0\n"
                       "  while i < 3 do\n"
                       "    var j = 0\n"
                       "    while j < i do\n"
                       "      print(j)\n"
                       "      j = j + 1\n"
                       "    i = i + 1\n");
  ast_stmt_t *w1 = stmt(func("main")->body, 1);
  ast_block_t *b1 = w1->as.while_loop.body;
  ck_assert_uint_eq(stmt_cnt(b1), 3);
  ast_stmt_t *w2 = stmt(b1, 1);
  ck_assert_int_eq(w2->kind, AST_STMT_WHILE);
  ck_assert_uint_eq(stmt_cnt(w2->as.while_loop.body), 2);
  ck_assert_int_eq(stmt(b1, 2)->kind, AST_STMT_ASSIGN);
}
END_TEST

START_TEST(while_with_if_inside) {
  parse_ok(PROLOG MAIN "  var i = 0\n"
                       "  while i < 4 do\n"
                       "    if i == 2 then\n"
                       "      print(\"two\")\n"
                       "    else\n"
                       "      print(i)\n"
                       "    i = i + 1\n");
  ast_block_t *wb = stmt(func("main")->body, 1)->as.while_loop.body;
  ck_assert_uint_eq(stmt_cnt(wb), 2);
  ast_expr_t *i = stmt(wb, 0)->as.expr;
  ck_assert_int_eq(i->kind, AST_EXPR_IF);
  ck_assert_ptr_nonnull(i->as.if_expr.else_blk);
}
END_TEST

START_TEST(while_bool_variable) {
  parse_ok(PROLOG MAIN "  var run = readBoolean()\n"
                       "  while run do\n"
                       "    run = false\n");
  ast_stmt_t *w = stmt(func("main")->body, 1);
  assert_var(w->as.while_loop.cond, "run");
  ck_assert_int_eq(w->as.while_loop.cond->type, VAL_BOOLEAN);
}
END_TEST

/* ------------------------------------------------------------------ */
/* for                                                                 */
/* ------------------------------------------------------------------ */

START_TEST(for_expression_bounds) {
  parse_ok(PROLOG MAIN "  val n = 4\n"
                       "  for i <- n - 1 to n * 2 by n / 2 do print(i)\n");
  ast_stmt_t *f = stmt(func("main")->body, 1);
  assert_bin(f->as.for_loop.from, AST_BIN_SUB);
  assert_bin(f->as.for_loop.to, AST_BIN_MUL);
  assert_bin(f->as.for_loop.step, AST_BIN_DIV);
  ck_assert(f->as.for_loop.inclusive);
}
END_TEST

START_TEST(for_negative_step) {
  parse_ok(PROLOG MAIN "  for i <- 10 to 0 by -2 do print(i)\n");
  ast_stmt_t *f = stmt(func("main")->body, 0);
  ast_expr_t *st = f->as.for_loop.step;
  ck_assert_ptr_nonnull(st);
  ck_assert(st->kind == AST_EXPR_UNARY || st->kind == AST_EXPR_INT);
  if (st->kind == AST_EXPR_UNARY) {
    ck_assert_int_eq(st->as.unary.op, AST_UN_NEG);
    assert_int(st->as.unary.operand, 2);
  } else {
    ck_assert_int_eq(st->as.int_val, -2);
  }
}
END_TEST

START_TEST(for_until_with_variable_step) {
  parse_ok(PROLOG MAIN "  val s = 3\n"
                       "  for k <- 0 until 9 by s do\n"
                       "    print(k)\n");
  ast_stmt_t *f = stmt(func("main")->body, 1);
  ck_assert(!f->as.for_loop.inclusive);
  ck_assert_int_eq(f->as.for_loop.step->as.var.var_id,
                   stmt(func("main")->body, 0)->as.decl.var_id);
}
END_TEST

START_TEST(for_block_body) {
  parse_ok(PROLOG MAIN "  for i <- 1 to 3 do\n"
                       "    val sq = i * i\n"
                       "    print(sq)\n"
                       "    print(i)\n");
  ast_stmt_t *f = stmt(func("main")->body, 0);
  ast_block_t *b = f->as.for_loop.body;
  ck_assert_uint_eq(stmt_cnt(b), 3);
  ck_assert_int_eq(stmt(b, 0)->kind, AST_STMT_DECL);
  ck_assert_int_eq(stmt(b, 0)->as.decl.init->as.binary.lhs->as.var.var_id,
                   f->as.for_loop.var_id);
}
END_TEST

START_TEST(for_one_guard) {
  parse_ok(PROLOG MAIN "  for\n"
                       "    i <- 0 until 10\n"
                       "    if i != 5\n"
                       "  do\n"
                       "    print(i)\n");
  ast_stmt_t *f = stmt(func("main")->body, 0);
  ck_assert_uint_eq(f->as.for_loop.guards.cnt, 1);
  ast_expr_t *g = f->as.for_loop.guards.first;
  ck_assert_ptr_null(g->next);
  assert_bin(g, AST_BIN_NEQ);
  ck_assert_int_eq(g->type, VAL_BOOLEAN);
}
END_TEST

START_TEST(for_guards_with_outer_variable) {
  parse_ok(PROLOG MAIN "  val skip = 2\n"
                       "  val stop = 7\n"
                       "  for\n"
                       "    i <- 0 to 9 by 1\n"
                       "    if i != skip\n"
                       "    if i < stop && i > 0\n"
                       "    if true\n"
                       "  do\n"
                       "    print(i)\n");
  ast_block_t *b = func("main")->body;
  ast_stmt_t *f = stmt(b, 2);
  ck_assert_uint_eq(f->as.for_loop.guards.cnt, 3);
  ck_assert_int_eq(f->as.for_loop.step->as.int_val, 1);
  ast_expr_t *g1 = f->as.for_loop.guards.first;
  ck_assert_int_eq(g1->as.binary.rhs->as.var.var_id,
                   stmt(b, 0)->as.decl.var_id);
  ast_expr_t *g2 = g1->next;
  assert_bin(g2, AST_BIN_AND);
  ast_expr_t *g3 = g2->next;
  ck_assert_int_eq(g3->kind, AST_EXPR_BOOL);
  ck_assert_ptr_null(g3->next);
}
END_TEST

/* ------------------------------------------------------------------ */
/* if                                                                  */
/* ------------------------------------------------------------------ */

START_TEST(if_else_chain_four) {
  parse_ok(PROLOG MAIN "  val x = readInt()\n"
                       "  if x == 1 then\n"
                       "    print(\"one\")\n"
                       "  else if x == 2 then\n"
                       "    print(\"two\")\n"
                       "  else if x == 3 then\n"
                       "    print(\"three\")\n"
                       "  else\n"
                       "    print(\"many\")\n");
  ast_expr_t *i = expr_of(1);
  for (int k = 1; k <= 3; k++) {
    ck_assert_int_eq(i->kind, AST_EXPR_IF);
    assert_bin(i->as.if_expr.cond, AST_BIN_EQ);
    assert_int(i->as.if_expr.cond->as.binary.rhs, k);
    ck_assert_ptr_nonnull(i->as.if_expr.else_blk);
    if (k < 3) {
      i = oneline(i->as.if_expr.else_blk);
    }
  }
  ast_expr_t *last = printed(oneline(i->as.if_expr.else_blk));
  ck_assert_str_eq(last->as.str_val, "many");
}
END_TEST

START_TEST(if_else_if_without_final_else) {
  parse_ok(PROLOG MAIN "  val x = readInt()\n"
                       "  if x < 0 then\n"
                       "    print(\"neg\")\n"
                       "  else if x > 0 then\n"
                       "    print(\"pos\")\n");
  ast_expr_t *i = expr_of(1);
  ast_expr_t *i2 = oneline(i->as.if_expr.else_blk);
  ck_assert_int_eq(i2->kind, AST_EXPR_IF);
  ck_assert_ptr_null(i2->as.if_expr.else_blk);
}
END_TEST

START_TEST(if_nested_in_then) {
  parse_ok(PROLOG MAIN "  val a = readInt()\n"
                       "  val b = readInt()\n"
                       "  if a > 0 then\n"
                       "    if b > 0 then\n"
                       "      print(\"both\")\n"
                       "    else\n"
                       "      print(\"a\")\n"
                       "  else\n"
                       "    print(\"none\")\n");
  ast_expr_t *outer = expr_of(2);
  ast_expr_t *inner = oneline(outer->as.if_expr.then_blk);
  ck_assert_int_eq(inner->kind, AST_EXPR_IF);
  ck_assert_ptr_nonnull(inner->as.if_expr.else_blk);
  ck_assert_int_eq(oneline(outer->as.if_expr.else_blk)->kind, AST_EXPR_CALL);
}
END_TEST

START_TEST(if_block_branches) {
  parse_ok(PROLOG MAIN "  var r = 0\n"
                       "  if readBoolean() then\n"
                       "    val t = 1\n"
                       "    r = t\n"
                       "    print(r)\n"
                       "  else\n"
                       "    r = 2\n"
                       "    print(r)\n");
  ast_expr_t *i = expr_of(1);
  ck_assert_int_eq(i->as.if_expr.cond->kind, AST_EXPR_CALL);
  ck_assert_uint_eq(stmt_cnt(i->as.if_expr.then_blk), 3);
  ck_assert_uint_eq(stmt_cnt(i->as.if_expr.else_blk), 2);
}
END_TEST

START_TEST(if_expression_branch_values) {
  parse_ok(PROLOG MAIN "  val x = readInt()\n"
                       "  val s = if x > 0 then \"pos\" else \"other\"\n"
                       "  print(s)\n");
  ast_expr_t *i = init_of(1);
  ck_assert_int_eq(i->kind, AST_EXPR_IF);
  ck_assert_int_eq(i->type, VAL_STRING);
  ck_assert_str_eq(oneline(i->as.if_expr.then_blk)->as.str_val, "pos");
  ck_assert_str_eq(oneline(i->as.if_expr.else_blk)->as.str_val, "other");
  ck_assert_int_eq(stmt(func("main")->body, 1)->as.decl.type, VAL_STRING);
}
END_TEST

START_TEST(if_expression_nested) {
  parse_ok(PROLOG MAIN "  val x = readInt()\n"
                       "  val s = if x > 0 then 1 else if x < 0 then -1 else 0\n"
                       "  print(s)\n");
  ast_expr_t *i = init_of(1);
  ck_assert_int_eq(i->type, VAL_INT);
  ast_expr_t *i2 = oneline(i->as.if_expr.else_blk);
  ck_assert_int_eq(i2->kind, AST_EXPR_IF);
  assert_int(oneline(i2->as.if_expr.else_blk), 0);
}
END_TEST

START_TEST(if_expression_as_function_body) {
  parse_ok(PROLOG "def sign(x: Int): Int = if x < 0 then -1 else 1\n"
                  MAIN "  print(sign(-3))\n");
  ast_expr_t *i = oneline(func("sign")->body);
  ck_assert_int_eq(i->kind, AST_EXPR_IF);
  ck_assert_int_eq(i->as.if_expr.cond->as.binary.lhs->as.var.var_id,
                   func("sign")->param_lists->first->var_id);
}
END_TEST

START_TEST(if_expression_in_return) {
  parse_ok(PROLOG "def pick(b: Boolean): String =\n"
                  "  return if b then \"yes\" else \"no\"\n"
                  MAIN "  print(pick(true))\n");
  ast_stmt_t *r = stmt(func("pick")->body, 0);
  ck_assert_int_eq(r->kind, AST_STMT_RETURN);
  ck_assert_int_eq(r->as.expr->kind, AST_EXPR_IF);
  ck_assert_int_eq(r->as.expr->type, VAL_STRING);
}
END_TEST

START_TEST(if_condition_shapes) {
  parse_ok(PROLOG MAIN "  val a = 1\n"
                       "  val b = true\n"
                       "  if b then print(1)\n"
                       "  if !b then print(2)\n"
                       "  if a + 1 > 2 || b then print(3)\n");
  ck_assert_int_eq(expr_of(2)->as.if_expr.cond->kind, AST_EXPR_VAR);
  ck_assert_int_eq(expr_of(3)->as.if_expr.cond->kind, AST_EXPR_UNARY);
  assert_bin(expr_of(4)->as.if_expr.cond, AST_BIN_OR);
}
END_TEST

/* ------------------------------------------------------------------ */
/* return and function bodies                                          */
/* ------------------------------------------------------------------ */

START_TEST(return_expression_kinds) {
  parse_ok(PROLOG "def a(): Int =\n"
                  "  return 1 + 2\n"
                  "def b(x: Int): Int =\n"
                  "  return x\n"
                  "def c(): String =\n"
                  "  return \"s\"\n"
                  "def d(): Int =\n"
                  "  return a()\n"
                  MAIN "  print(a() + b(1) + d())\n");
  assert_bin(stmt(func("a")->body, 0)->as.expr, AST_BIN_ADD);
  ck_assert_int_eq(stmt(func("b")->body, 0)->as.expr->kind, AST_EXPR_VAR);
  ck_assert_int_eq(stmt(func("c")->body, 0)->as.expr->kind, AST_EXPR_STRING);
  ck_assert_int_eq(stmt(func("d")->body, 0)->as.expr->kind, AST_EXPR_CALL);
}
END_TEST

START_TEST(return_in_loops) {
  parse_ok(PROLOG "def find(n: Int): Int =\n"
                  "  for i <- 0 until n do\n"
                  "    if i * i > n then\n"
                  "      return i\n"
                  "  var j = 0\n"
                  "  while true do\n"
                  "    return j\n"
                  "  0\n"
                  MAIN "  print(find(20))\n");
  ast_block_t *b = func("find")->body;
  ck_assert_uint_eq(stmt_cnt(b), 4);
  ast_stmt_t *loop = stmt(b, 0);
  ast_expr_t *i = oneline(loop->as.for_loop.body);
  ast_stmt_t *r = stmt(i->as.if_expr.then_blk, 0);
  ck_assert_int_eq(r->kind, AST_STMT_RETURN);
  ck_assert_int_eq(r->as.expr->as.var.var_id, loop->as.for_loop.var_id);
  ast_stmt_t *w = stmt(b, 2);
  ck_assert_int_eq(stmt(w->as.while_loop.body, 0)->kind, AST_STMT_RETURN);
  assert_int(stmt(b, 3)->as.expr, 0);
}
END_TEST

START_TEST(return_bare_in_unit) {
  parse_ok(PROLOG "def early(x: Int): Unit =\n"
                  "  if x < 0 then\n"
                  "    return\n"
                  "  print(x)\n"
                  MAIN "  early(1)\n");
  ast_block_t *b = func("early")->body;
  ast_stmt_t *r = stmt(stmt(b, 0)->as.expr->as.if_expr.then_blk, 0);
  ck_assert_int_eq(r->kind, AST_STMT_RETURN);
  ck_assert_ptr_null(r->as.expr);
  ck_assert_int_eq(func("early")->ret_type, VAL_UNIT);
}
END_TEST

START_TEST(body_last_expression) {
  parse_ok(PROLOG "def f(x: Int): Int =\n"
                  "  val y = x * 2\n"
                  "  val z = y + 1\n"
                  "  z * z\n"
                  MAIN "  print(f(3))\n");
  ast_block_t *b = func("f")->body;
  ck_assert_uint_eq(stmt_cnt(b), 3);
  ck_assert_int_eq(stmt(b, 2)->kind, AST_STMT_EXPR);
  assert_bin(stmt(b, 2)->as.expr, AST_BIN_MUL);
}
END_TEST

START_TEST(body_oneline_forms) {
  parse_ok(PROLOG "def a: Int = 1\n"
                  "def b(): String = \"b\"\n"
                  "def c(x: Int): Boolean = x > 0\n"
                  "def d(x: Int): Unit = print(x)\n"
                  MAIN "  d(a)\n");
  assert_int(oneline(func("a")->body), 1);
  ck_assert_int_eq(oneline(func("b")->body)->kind, AST_EXPR_STRING);
  assert_bin(oneline(func("c")->body), AST_BIN_GT);
  ck_assert_int_eq(oneline(func("d")->body)->kind, AST_EXPR_CALL);
}
END_TEST

/* ------------------------------------------------------------------ */
/* functions                                                           */
/* ------------------------------------------------------------------ */

START_TEST(fn_source_order) {
  parse_ok(PROLOG "def a: Int = 1\n"
                  "def b: Int = 2\n"
                  MAIN "  print(a + b + c + d)\n"
                  "def c: Int = 3\n"
                  "def d: Int = 4\n");
  const char *names[] = {"a", "b", "main", "c", "d"};
  ck_assert_uint_eq(func_cnt(), 5);
  ast_func_t *f = ast->first_func;
  for (size_t i = 0; i < 5; i++, f = f->next) {
    ck_assert_str_eq(f->name, names[i]);
  }
  ck_assert_ptr_null(f);
  ck_assert_str_eq(ast->last_func->name, "d");
}
END_TEST

START_TEST(fn_only_main) {
  parse_ok(PROLOG MAIN "  print(1)\n");
  ck_assert_uint_eq(func_cnt(), 1);
  ast_func_t *m = ast->first_func;
  ck_assert(m->is_main);
  ck_assert_ptr_eq(ast->first_func, ast->last_func);
  ck_assert_ptr_null(m->receiver);
}
END_TEST

START_TEST(fn_main_flag_only_on_main) {
  parse_ok(PROLOG "def helper(): Unit = print(0)\n"
                  MAIN "  helper()\n");
  ck_assert(!func("helper")->is_main);
  ck_assert(func("main")->is_main);
}
END_TEST

START_TEST(fn_param_types) {
  parse_ok(PROLOG "def f(a: Int, b: Double, c: String, d: Boolean): Unit =\n"
                  "  print(a)\n"
                  MAIN "  f(1, 2.0, \"c\", true)\n");
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN};
  const char *n[] = {"a", "b", "c", "d"};
  ast_param_t *p = func("f")->param_lists->first;
  for (size_t i = 0; i < 4; i++, p = p->next) {
    ck_assert_str_eq(p->name, n[i]);
    ck_assert_int_eq(p->type, t[i]);
  }
  ck_assert_ptr_null(p);
  ck_assert_uint_eq(func("f")->param_lists->cnt, 4);
  ck_assert_str_eq(func("f")->param_lists->last->name, "d");
}
END_TEST

START_TEST(fn_return_types) {
  parse_ok(PROLOG "def a(): Int = 1\n"
                  "def b(): Double = 1.0\n"
                  "def c(): String = \"\"\n"
                  "def d(): Boolean = true\n"
                  "def e(): Unit = print(1)\n"
                  MAIN "  e()\n");
  ck_assert_int_eq(func("a")->ret_type, VAL_INT);
  ck_assert_int_eq(func("b")->ret_type, VAL_DOUBLE);
  ck_assert_int_eq(func("c")->ret_type, VAL_STRING);
  ck_assert_int_eq(func("d")->ret_type, VAL_BOOLEAN);
  ck_assert_int_eq(func("e")->ret_type, VAL_UNIT);
}
END_TEST

START_TEST(fn_parameterless_vs_empty_list) {
  parse_ok(PROLOG "def a: Int = 1\n"
                  "def b(): Int = 2\n"
                  MAIN "  print(a + b())\n");
  ck_assert_ptr_null(func("a")->param_lists);
  ck_assert_ptr_nonnull(func("b")->param_lists);
  ck_assert_uint_eq(paramlist_cnt(func("b")->param_lists), 1);
  ck_assert_uint_eq(func("b")->param_lists->cnt, 0);
  ck_assert_ptr_null(func("b")->param_lists->first);
}
END_TEST

START_TEST(fn_many_paramlists) {
  parse_ok(PROLOG "def f(a: Int)(b: Int)(c: Int)(d: Int)(e: Int): Int =\n"
                  "  a + b + c + d + e\n"
                  MAIN "  print(f(1)(2)(3)(4)(5))\n");
  ast_func_t *f = func("f");
  ck_assert_uint_eq(paramlist_cnt(f->param_lists), 5);
  const char *names = "abcde";
  size_t i = 0;
  for (ast_paramlist_t *l = f->param_lists; l != NULL; l = l->next, i++) {
    ck_assert_uint_eq(l->cnt, 1);
    ck_assert_int_eq(l->first->name[0], names[i]);
  }
  ast_expr_t *c = printed(expr_of(0));
  ck_assert_uint_eq(arglist_cnt(c->as.call.arglists), 5);
}
END_TEST

/* ------------------------------------------------------------------ */
/* extensions                                                          */
/* ------------------------------------------------------------------ */

START_TEST(ext_two_blocks) {
  parse_ok(PROLOG "extension (i: Int)\n"
                  "  def sq: Int = i * i\n"
                  "extension (d: Double)\n"
                  "  def half: Double = d / 2.0\n"
                  MAIN "  val t = 3\n"
                       "  print(t.sq)\n");
  ast_func_t *sq = func("sq");
  ast_func_t *half = func("half");
  ck_assert_str_eq(sq->receiver->name, "i");
  ck_assert_int_eq(sq->receiver->type, VAL_INT);
  ck_assert_str_eq(half->receiver->name, "d");
  ck_assert_int_eq(half->receiver->type, VAL_DOUBLE);
  ck_assert_int_ne(sq->receiver->var_id, half->receiver->var_id);
  ck_assert(!sq->is_main && !half->is_main);
  ast_expr_t *mul = oneline(sq->body);
  assert_var(mul->as.binary.lhs, "i");
  ck_assert_int_eq(mul->as.binary.lhs->as.var.var_id, sq->receiver->var_id);
  ck_assert_int_eq(mul->as.binary.lhs->type, VAL_INT);
  ast_expr_t *div = oneline(half->body);
  assert_var(div->as.binary.lhs, "d");
  ck_assert_int_eq(div->as.binary.lhs->type, VAL_DOUBLE);
}
END_TEST

START_TEST(ext_same_name_different_types) {
  parse_ok(PROLOG "extension (i: Int)\n"
                  "  def show: String = i.toString\n"
                  "extension (s: String)\n"
                  "  def show: String = s\n"
                  MAIN "  val n = 1\n"
                       "  val t = \"t\"\n"
                       "  print(n.show + t.show)\n");
  size_t shows = 0;
  for (ast_func_t *f = ast->first_func; f != NULL; f = f->next) {
    if (strcmp(f->name, "show") == 0) {
      shows++;
      ck_assert_ptr_nonnull(f->receiver);
    }
  }
  ck_assert_uint_eq(shows, 2);
  ast_expr_t *sum = printed(expr_of(2));
  ck_assert_int_eq(sum->as.binary.lhs->kind, AST_EXPR_MEMBER);
  ck_assert_int_eq(sum->as.binary.rhs->kind, AST_EXPR_MEMBER);
  ck_assert_int_eq(sum->type, VAL_STRING);
}
END_TEST

START_TEST(ext_method_with_block_body) {
  parse_ok(PROLOG "extension (n: Int)\n"
                  "  def times(s: String): String =\n"
                  "    var out = \"\"\n"
                  "    for i <- 0 until n do\n"
                  "      out = out + s\n"
                  "    out\n"
                  MAIN "  val k = 3\n"
                       "  print(k.times(\"ab\"))\n");
  ast_func_t *t = func("times");
  ck_assert_uint_eq(stmt_cnt(t->body), 3);
  ast_stmt_t *loop = stmt(t->body, 1);
  assert_var(loop->as.for_loop.to, "n"); // the receiver is a variable
  ck_assert_int_eq(loop->as.for_loop.to->as.var.var_id, t->receiver->var_id);
  ast_stmt_t *set = stmt(loop->as.for_loop.body, 0);
  assert_var(set->as.assign.value->as.binary.rhs, "s");
  ck_assert_int_eq(t->param_lists->first->type, VAL_STRING);
}
END_TEST

START_TEST(ext_receiver_not_a_param) {
  parse_ok(PROLOG "extension (v: Int)\n"
                  "  def plus(a: Int, b: Int): Int = v + a + b\n"
                  MAIN "  val x = 1\n"
                       "  print(x.plus(2, 3))\n");
  ast_func_t *p = func("plus");
  ck_assert_uint_eq(p->param_lists->cnt, 2); // receiver is separate
  for (ast_param_t *q = p->param_lists->first; q != NULL; q = q->next) {
    ck_assert_str_ne(q->name, "v");
  }
}
END_TEST

/* ------------------------------------------------------------------ */
/* layout: comments, blank lines, semicolons                           */
/* ------------------------------------------------------------------ */

START_TEST(layout_comments_and_blank_lines) {
  parse_ok(PROLOG "// line comment\n"
                  "\n"
                  MAIN "  val a = 1 // after code\n"
                       "\n"
                       "  /* block */ val b = 2\n"
                       "  // only a comment\n"
                       "  print(a + b)\n");
  ck_assert_uint_eq(stmt_cnt(func("main")->body), 3);
}
END_TEST

START_TEST(layout_semicolons_in_blocks) {
  parse_ok(PROLOG MAIN "  var i = 0; var j = 1\n"
                       "  while i < 2 do\n"
                       "    i = i + 1; j = j * 2\n"
                       "  print(j)\n");
  ast_block_t *b = func("main")->body;
  ck_assert_uint_eq(stmt_cnt(b), 4);
  ck_assert_uint_eq(stmt_cnt(stmt(b, 2)->as.while_loop.body), 2);
}
END_TEST

/* ------------------------------------------------------------------ */
/* big programs                                                        */
/* ------------------------------------------------------------------ */

START_TEST(big_many_statements) {
  char src[16384];
  size_t n = (size_t)snprintf(src, sizeof src, PROLOG MAIN "  var x = 0\n");
  for (int i = 0; i < 300; i++) {
    n += (size_t)snprintf(src + n, sizeof src - n, "  x = x + %d\n", i);
  }
  snprintf(src + n, sizeof src - n, "  print(x)\n");
  parse_ok(src);
  ast_block_t *b = func("main")->body;
  ck_assert_uint_eq(stmt_cnt(b), 302);
  int id = stmt(b, 0)->as.decl.var_id;
  size_t i = 0;
  for (ast_stmt_t *s = b->first->next; s->next != NULL; s = s->next, i++) {
    ck_assert_int_eq(s->kind, AST_STMT_ASSIGN);
    ck_assert_int_eq(s->as.assign.var_id, id);
    assert_int(s->as.assign.value->as.binary.rhs, (int)i);
  }
  ck_assert_uint_eq(i, 300);
}
END_TEST

START_TEST(big_many_functions) {
  char src[16384];
  size_t n = (size_t)snprintf(src, sizeof src, PROLOG);
  for (int i = 0; i < 100; i++) {
    n += (size_t)snprintf(src + n, sizeof src - n,
                          "def f%d(x: Int): Int = x + %d\n", i, i);
  }
  snprintf(src + n, sizeof src - n, MAIN "  print(f0(1) + f99(1))\n");
  parse_ok(src);
  ck_assert_uint_eq(func_cnt(), 101);
  int i = 0;
  for (ast_func_t *f = ast->first_func; f->next != NULL; f = f->next, i++) {
    char name[16];
    snprintf(name, sizeof name, "f%d", i);
    ck_assert_str_eq(f->name, name);
    assert_int(oneline(f->body)->as.binary.rhs, i);
  }
  ck_assert(ast->last_func->is_main);
}
END_TEST

START_TEST(big_deep_nesting) {
  parse_ok(PROLOG MAIN "  var n = 0\n"
                       "  for a <- 0 until 2 do\n"
                       "    for b <- 0 until 2 do\n"
                       "      while n < 100 do\n"
                       "        if a == b then\n"
                       "          for c <- 0 until 2 do\n"
                       "            n = n + c\n"
                       "        else\n"
                       "          n = n + 1\n"
                       "        n = n + 50\n");
  ast_stmt_t *fa = stmt(func("main")->body, 1);
  ast_stmt_t *fb = stmt(fa->as.for_loop.body, 0);
  ast_stmt_t *w = stmt(fb->as.for_loop.body, 0);
  ck_assert_int_eq(w->kind, AST_STMT_WHILE);
  ck_assert_uint_eq(stmt_cnt(w->as.while_loop.body), 2);
  ast_expr_t *i = stmt(w->as.while_loop.body, 0)->as.expr;
  ck_assert_int_eq(i->as.if_expr.cond->as.binary.lhs->as.var.var_id,
                   fa->as.for_loop.var_id);
  ck_assert_int_eq(i->as.if_expr.cond->as.binary.rhs->as.var.var_id,
                   fb->as.for_loop.var_id);
  ast_stmt_t *fc = stmt(i->as.if_expr.then_blk, 0);
  ck_assert_int_eq(fc->kind, AST_STMT_FOR);
  ast_stmt_t *set = stmt(fc->as.for_loop.body, 0);
  ck_assert_int_eq(set->as.assign.value->as.binary.rhs->as.var.var_id,
                   fc->as.for_loop.var_id);
}
END_TEST

START_TEST(big_program_all_features) {
  parse_ok(PROLOG
           "extension (v: Int)\n"
           "  def isEven: Boolean = v - v / 2 * 2 == 0\n"
           "def sum(lo: Int)(hi: Int): Int =\n"
           "  var s = 0\n"
           "  for\n"
           "    i <- lo to hi\n"
           "    if i.isEven\n"
           "  do\n"
           "    s = s + i\n"
           "  s\n"
           "def label(x: Int): String =\n"
           "  if x > 10 then \"big\" else \"small\"\n"
           MAIN "  val total = sum(1)(10)\n"
                "  var avg: Double = total\n"
                "  avg = avg / 5.0\n"
                "  print(label(total) + \" \" + avg.toString)\n");
  ck_assert_uint_eq(func_cnt(), 4);
  ast_func_t *s = func("sum");
  ck_assert_uint_eq(paramlist_cnt(s->param_lists), 2);
  ast_stmt_t *loop = stmt(s->body, 1);
  ck_assert_uint_eq(loop->as.for_loop.guards.cnt, 1);
  ast_expr_t *g = loop->as.for_loop.guards.first;
  ck_assert_int_eq(g->kind, AST_EXPR_MEMBER);
  ck_assert_str_eq(g->as.member.name, "isEven");
  ck_assert_int_eq(g->type, VAL_BOOLEAN);
  ck_assert_int_eq(loop->as.for_loop.from->as.var.var_id,
                   s->param_lists->first->var_id);

  ast_block_t *mb = func("main")->body;
  ck_assert_uint_eq(stmt_cnt(mb), 4);
  ck_assert_int_eq(stmt(mb, 1)->as.decl.type, VAL_DOUBLE);
  ast_expr_t *p = printed(stmt(mb, 3)->as.expr);
  ck_assert_int_eq(p->type, VAL_STRING);
  ck_assert_int_eq(p->as.binary.rhs->kind, AST_EXPR_MEMBER);
}
END_TEST

/* ------------------------------------------------------------------ */
/* freeing the tree built by parse()                                   */
/* ------------------------------------------------------------------ */

START_TEST(destroy_parsed_tree) {
  parse_ok(PROLOG "extension (v: Int)\n"
                  "  def twice: Int = v * 2\n"
                  "def f(a: Int)(b: Int): Int =\n"
                  "  for i <- 0 until a do\n"
                  "    if i != b then print(i)\n"
                  "  if a > b then a else b\n"
                  MAIN "  var x = f(1)(2)\n"
                       "  while x < 5 do\n"
                       "    x = x.twice\n"
                       "  print(x)\n");
  ck_assert_ptr_nonnull(ast->first_func);
  ast_destroy(ast);
  ck_assert_ptr_null(ast->first_func);
  ck_assert_ptr_null(ast->last_func);
  ast_destroy(ast); // twice is fine
}
END_TEST

START_TEST(destroy_and_parse_again) {
  parse_ok(PROLOG MAIN "  print(1)\n");
  ast_destroy(ast);
  ast_init(ast);
  ast_func_t *f = ast_func_new(ast, "extra");
  ast_add_func(ast, f);
  ck_assert_ptr_eq(ast->first_func, f);
  ast_destroy(ast);
  ck_assert_ptr_null(ast->first_func);
}
END_TEST

/* ------------------------------------------------------------------ */
/* errors found while the tree is built                                */
/* ------------------------------------------------------------------ */

/* an unknown name is a call of a function defined later until
 * ast_resolve() finds no such function (error 3) */
START_TEST(err_undefined_variable) {
  parse_only(PROLOG MAIN "  print(nope)\n");
}
END_TEST

START_TEST(err_variable_out_of_scope) {
  parse_only(PROLOG MAIN "  if true then\n"
                         "    val inner = 1\n"
                         "    print(inner)\n"
                         "  print(inner)\n");
}
END_TEST

START_TEST(err_loop_var_after_loop) {
  parse_only(PROLOG MAIN "  for i <- 0 until 2 do print(i)\n"
                         "  print(i)\n");
}
END_TEST

START_TEST(err_redefinition_in_block) {
  parse_only(PROLOG MAIN "  val a = 1\n"
                         "  val a = 2\n");
}
END_TEST

START_TEST(err_duplicate_param) {
  parse_only(PROLOG "def f(a: Int, a: Int): Int = a\n"
                    MAIN "  print(f(1, 2))\n");
}
END_TEST

START_TEST(err_function_redefinition) {
  parse_only(PROLOG "def f(): Int = 1\n"
                    "def f(): Int = 2\n"
                    MAIN "  print(f())\n");
}
END_TEST

START_TEST(err_decl_type_mismatch) {
  parse_only(PROLOG MAIN "  val s: String = 1\n");
}
END_TEST

START_TEST(err_missing_then) {
  parse_only(PROLOG MAIN "  if true print(1)\n");
}
END_TEST

START_TEST(err_missing_do) {
  parse_only(PROLOG MAIN "  while true print(1)\n");
}
END_TEST

START_TEST(err_for_without_arrow) {
  parse_only(PROLOG MAIN "  for i = 0 to 3 do print(i)\n");
}
END_TEST

/* ------------------------------------------------------------------ */
/* suite                                                               */
/* ------------------------------------------------------------------ */

static TCase *new_tcase(Suite *s, const char *name) {
  TCase *tc = tcase_create(name);
  tcase_set_timeout(tc, 2);
  suite_add_tcase(s, tc);
  return tc;
}

int main(void) {
  Suite *s = suite_create("ast_tree");
  TCase *tc;

  tc = new_tcase(s, "literals");
  tcase_add_test(tc, lit_int);
  tcase_add_test(tc, lit_double);
  tcase_add_test(tc, lit_string);
  tcase_add_test(tc, lit_bool);
  tcase_add_test(tc, lit_parenthesised);

  tc = new_tcase(s, "operators");
  tcase_add_test(tc, op_mul_before_add);
  tcase_add_test(tc, op_div_and_sub);
  tcase_add_test(tc, op_left_assoc_sub);
  tcase_add_test(tc, op_left_assoc_div);
  tcase_add_test(tc, op_parentheses_override);
  tcase_add_test(tc, op_long_chain);
  tcase_add_test(tc, op_comparisons);
  tcase_add_test(tc, op_comparison_of_sums);
  tcase_add_test(tc, op_and_before_or);
  tcase_add_test(tc, op_relation_under_logic);
  tcase_add_test(tc, op_unary_minus);
  tcase_add_test(tc, op_minus_binary_vs_unary);
  tcase_add_test(tc, op_double_negation);
  tcase_add_test(tc, op_not);
  tcase_add_test(tc, op_string_concat);
  tcase_add_test(tc, op_types_of_results);

  tc = new_tcase(s, "conversions");
  tcase_add_test(tc, conv_int_plus_double);
  tcase_add_test(tc, conv_on_inner_node);
  tcase_add_test(tc, conv_variable_operand);
  tcase_add_test(tc, conv_none_without_double);

  tc = new_tcase(s, "calls");
  tcase_add_test(tc, call_builtin_types);
  tcase_add_test(tc, call_builtin_args);
  tcase_add_test(tc, call_argument_order);
  tcase_add_test(tc, call_expression_args);
  tcase_add_test(tc, call_nested);
  tcase_add_test(tc, call_in_operators);
  tcase_add_test(tc, call_as_statement);
  tcase_add_test(tc, call_without_parentheses);
  tcase_add_test(tc, call_paramlists);
  tcase_add_test(tc, call_paramlists_nested_args);
  tcase_add_test(tc, call_recursive);
  tcase_add_test(tc, call_int_arg_to_double_param);

  tc = new_tcase(s, "members");
  tcase_add_test(tc, member_valmem);
  tcase_add_test(tc, member_chain);
  tcase_add_test(tc, member_in_arithmetic);
  tcase_add_test(tc, member_on_parenthesised);
  tcase_add_test(tc, member_extension_args);
  tcase_add_test(tc, member_extension_on_string);

  tc = new_tcase(s, "declarations");
  tcase_add_test(tc, decl_types_inferred);
  tcase_add_test(tc, decl_declared_types);
  tcase_add_test(tc, decl_double_from_int);
  tcase_add_test(tc, decl_unique_ids);
  tcase_add_test(tc, decl_init_is_expression);
  tcase_add_test(tc, assign_many);
  tcase_add_test(tc, assign_string_and_bool);
  tcase_add_test(tc, assign_in_inner_block_to_outer);
  tcase_add_exit_test(tc, assign_to_for_variable, SEM_ERR_UNMOD);
  tcase_add_exit_test(tc, assign_double_from_string, SEM_ERR_COMP);
  tcase_add_exit_test(tc, assign_int_from_double, SEM_ERR_COMP);
  tcase_add_exit_test(tc, assign_undeclared_in_function, SEM_ERR_UNDEF);

  tc = new_tcase(s, "scopes");
  tcase_add_test(tc, scope_while_shadow);
  tcase_add_test(tc, scope_same_loop_var_twice);
  tcase_add_test(tc, scope_nested_loops);
  tcase_add_test(tc, scope_params_per_function);
  tcase_add_test(tc, scope_local_shadows_param);
  tcase_add_test(tc, scope_all_ids_distinct);

  tc = new_tcase(s, "while");
  tcase_add_test(tc, while_complex_condition);
  tcase_add_test(tc, while_nested);
  tcase_add_test(tc, while_with_if_inside);
  tcase_add_test(tc, while_bool_variable);

  tc = new_tcase(s, "for");
  tcase_add_test(tc, for_expression_bounds);
  tcase_add_test(tc, for_negative_step);
  tcase_add_test(tc, for_until_with_variable_step);
  tcase_add_test(tc, for_block_body);
  tcase_add_test(tc, for_one_guard);
  tcase_add_test(tc, for_guards_with_outer_variable);

  tc = new_tcase(s, "if");
  tcase_add_test(tc, if_else_chain_four);
  tcase_add_test(tc, if_else_if_without_final_else);
  tcase_add_test(tc, if_nested_in_then);
  tcase_add_test(tc, if_block_branches);
  tcase_add_test(tc, if_expression_branch_values);
  tcase_add_test(tc, if_expression_nested);
  tcase_add_test(tc, if_expression_as_function_body);
  tcase_add_test(tc, if_expression_in_return);
  tcase_add_test(tc, if_condition_shapes);

  tc = new_tcase(s, "return");
  tcase_add_test(tc, return_expression_kinds);
  tcase_add_test(tc, return_in_loops);
  tcase_add_test(tc, return_bare_in_unit);
  tcase_add_test(tc, body_last_expression);
  tcase_add_test(tc, body_oneline_forms);

  tc = new_tcase(s, "functions");
  tcase_add_test(tc, fn_source_order);
  tcase_add_test(tc, fn_only_main);
  tcase_add_test(tc, fn_main_flag_only_on_main);
  tcase_add_test(tc, fn_param_types);
  tcase_add_test(tc, fn_return_types);
  tcase_add_test(tc, fn_parameterless_vs_empty_list);
  tcase_add_test(tc, fn_many_paramlists);

  tc = new_tcase(s, "extensions");
  tcase_add_test(tc, ext_two_blocks);
  tcase_add_test(tc, ext_same_name_different_types);
  tcase_add_test(tc, ext_method_with_block_body);
  tcase_add_test(tc, ext_receiver_not_a_param);

  tc = new_tcase(s, "layout");
  tcase_add_test(tc, layout_comments_and_blank_lines);
  tcase_add_test(tc, layout_semicolons_in_blocks);

  tc = new_tcase(s, "big");
  tcase_add_test(tc, big_many_statements);
  tcase_add_test(tc, big_many_functions);
  tcase_add_test(tc, big_deep_nesting);
  tcase_add_test(tc, big_program_all_features);

  tc = new_tcase(s, "destroy");
  tcase_add_test(tc, destroy_parsed_tree);
  tcase_add_test(tc, destroy_and_parse_again);

  tc = new_tcase(s, "errors");
  tcase_add_exit_test(tc, err_undefined_variable, SEM_ERR_UNDEF);
  tcase_add_exit_test(tc, err_variable_out_of_scope, SEM_ERR_UNDEF);
  tcase_add_exit_test(tc, err_loop_var_after_loop, SEM_ERR_UNDEF);
  tcase_add_exit_test(tc, err_redefinition_in_block, SEM_ERR_REDEF);
  tcase_add_exit_test(tc, err_duplicate_param, SEM_ERR_REDEF);
  tcase_add_exit_test(tc, err_function_redefinition, SEM_ERR_REDEF);
  tcase_add_exit_test(tc, err_decl_type_mismatch, SEM_ERR_COMP);
  tcase_add_exit_test(tc, err_missing_then, SYNTAX_ERR);
  tcase_add_exit_test(tc, err_missing_do, SYNTAX_ERR);
  tcase_add_exit_test(tc, err_for_without_arrow, SYNTAX_ERR);

  SRunner *sr = srunner_create(s);
  srunner_set_fork_status(sr, CK_FORK);
  srunner_run_all(sr, CK_NORMAL);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

/**
 * @file tests/parser_ast/test_parser_ast.c
 * @brief The AST built by parse(): real scanner, parser, expression parser and
 *        symtable, nothing mocked.
 *
 * Every test writes an IFJ26 program to stdin, calls parse() and checks the
 * tree returned by parser_get_ast(): functions, parameter lists, blocks,
 * statements, unique ids of variables, one-line bodies and if as statement /
 * expression. Semantic errors that the AST building added (assignment) are
 * checked as exit codes.
 *
 * Fork mode is required (the scanner keeps static state).
 *
 * AI-ASSISTED (Claude). Prompt: "Tak mi priprav aj zmeny v parseri"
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
  size_t n = 0;
  for (ast_stmt_t *s = b->first; s != NULL; s = s->next) {
    n++;
  }
  return n;
}

static ast_expr_t *arg(ast_arglist_t *l, size_t i) {
  ast_expr_t *e = l->args.first;
  while (i-- > 0 && e != NULL) {
    e = e->next;
  }
  return e;
}

/* the only statement of a one-line body is an expression statement */
static ast_expr_t *oneline(ast_block_t *b) {
  ck_assert_uint_eq(stmt_cnt(b), 1);
  ck_assert_int_eq(stmt(b, 0)->kind, AST_STMT_EXPR);
  return stmt(b, 0)->as.expr;
}

/* ------------------------------------------------------------------ */
/* functions and parameters                                            */
/* ------------------------------------------------------------------ */

START_TEST(fn_header) {
  parse_ok(PROLOG
           "def add(a: Int, b: Double): Double = a + b\n"
           "@main def main(): Unit =\n"
           "  print(1)\n");
  ck_assert_uint_eq(func_cnt(), 2);
  ck_assert_str_eq(ast->first_func->name, "add"); // source order

  ast_func_t *f = func("add");
  ck_assert(!f->is_main);
  ck_assert_int_eq(f->ret_type, VAL_DOUBLE);
  ck_assert_ptr_null(f->receiver);
  ck_assert_ptr_nonnull(f->param_lists);
  ck_assert_ptr_null(f->param_lists->next);
  ck_assert_uint_eq(f->param_lists->cnt, 2);
  ast_param_t *a = f->param_lists->first;
  ast_param_t *b = a->next;
  ck_assert_str_eq(a->name, "a");
  ck_assert_int_eq(a->type, VAL_INT);
  ck_assert_str_eq(b->name, "b");
  ck_assert_int_eq(b->type, VAL_DOUBLE);
  ck_assert_int_ge(a->var_id, 0);
  ck_assert_int_ne(a->var_id, b->var_id);

  // one-line body: a + b uses the parameters' ids
  ast_expr_t *body = oneline(f->body);
  ck_assert_int_eq(body->kind, AST_EXPR_BINARY);
  ck_assert_int_eq(body->as.binary.lhs->as.var.var_id, a->var_id);
  ck_assert_int_eq(body->as.binary.rhs->as.var.var_id, b->var_id);
  ck_assert(body->as.binary.lhs->int2float);

  ast_func_t *m = func("main");
  ck_assert(m->is_main);
  ck_assert_int_eq(m->ret_type, VAL_UNIT);
  ck_assert_ptr_nonnull(m->param_lists); // () -> one empty list
  ck_assert_uint_eq(m->param_lists->cnt, 0);
}
END_TEST

START_TEST(fn_return_type_omitted) {
  parse_ok(PROLOG "def f(x: Int) = x\n"
                  "@main def main() =\n"
                  "  print(f(1))\n");
  ck_assert_int_eq(func("f")->ret_type, UNKNOWN);
  ck_assert_int_eq(func("main")->ret_type, UNKNOWN);
}
END_TEST

START_TEST(fn_paramlists) {
  parse_ok(PROLOG
           "def answer: Int = 40\n"
           "def add(l: Int)(m: Int)(r: Int): Int = l + m + r\n"
           "def offset()(v: Int): Int = v + 1\n"
           "@main def main(): Unit =\n"
           "  val t = add(answer)(1)(2)\n"
           "  print(offset()(t))\n");
  ck_assert_ptr_null(func("answer")->param_lists); // no parentheses

  ast_paramlist_t *l = func("add")->param_lists;
  for (int i = 0; i < 3; i++) {
    ck_assert_ptr_nonnull(l);
    ck_assert_uint_eq(l->cnt, 1);
    l = l->next;
  }
  ck_assert_ptr_null(l);

  l = func("offset")->param_lists;
  ck_assert_uint_eq(l->cnt, 0);
  ck_assert_uint_eq(l->next->cnt, 1);

  // the calls in main got their lists from the postfix
  ast_expr_t *call = stmt(func("main")->body, 0)->as.decl.init;
  ck_assert_int_eq(call->kind, AST_EXPR_CALL);
  ck_assert_str_eq(call->as.call.name, "add");
  ck_assert_ptr_null(arg(call->as.call.arglists, 0)->as.call.arglists);
}
END_TEST

START_TEST(fn_forward_call) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  print(later(1))\n"
                  "def later(x: Int): Int = x\n");
  ast_expr_t *print = oneline(func("main")->body);
  ast_expr_t *later = arg(print->as.call.arglists, 0);
  ck_assert_int_eq(later->kind, AST_EXPR_CALL);
  ck_assert_str_eq(later->as.call.name, "later");
  ck_assert_int_eq(later->type, UNKNOWN); // not in the symtable yet
  ck_assert_uint_eq(later->as.call.arglists->args.cnt, 1);
}
END_TEST

/* ------------------------------------------------------------------ */
/* variables and assignment                                            */
/* ------------------------------------------------------------------ */

START_TEST(decl_val_var) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  val a = 1\n"
                  "  var b: Double = a\n"
                  "  b = b * 2\n"
                  "  print(b)\n");
  ast_block_t *body = func("main")->body;
  ck_assert_uint_eq(stmt_cnt(body), 4);

  ast_stmt_t *a = stmt(body, 0);
  ck_assert_int_eq(a->kind, AST_STMT_DECL);
  ck_assert_str_eq(a->as.decl.name, "a");
  ck_assert(!a->as.decl.is_var);
  ck_assert_int_eq(a->as.decl.type, VAL_INT);
  ck_assert_int_eq(a->as.decl.init->as.int_val, 1);
  ck_assert_int_ge(a->as.decl.var_id, 0);

  ast_stmt_t *b = stmt(body, 1);
  ck_assert(b->as.decl.is_var);
  ck_assert_int_eq(b->as.decl.type, VAL_DOUBLE); // declared type
  ck_assert_int_eq(b->as.decl.init->type, VAL_INT); // codegen converts
  ck_assert_int_eq(b->as.decl.init->as.var.var_id, a->as.decl.var_id);
  ck_assert_int_ne(b->as.decl.var_id, a->as.decl.var_id);

  ast_stmt_t *set = stmt(body, 2);
  ck_assert_int_eq(set->kind, AST_STMT_ASSIGN);
  ck_assert_str_eq(set->as.assign.name, "b");
  ck_assert_int_eq(set->as.assign.var_id, b->as.decl.var_id);
  ck_assert_int_eq(set->as.assign.value->kind, AST_EXPR_BINARY);

  ck_assert_int_eq(stmt(body, 3)->kind, AST_STMT_EXPR);
}
END_TEST

START_TEST(decl_shadowing) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  val x = 1\n"
                  "  if x > 0 then\n"
                  "    val x = \"s\"\n"
                  "    print(x)\n"
                  "  print(x)\n");
  ast_block_t *body = func("main")->body;
  int outer = stmt(body, 0)->as.decl.var_id;
  ast_block_t *then_blk = stmt(body, 1)->as.expr->as.if_expr.then_blk;
  int inner = stmt(then_blk, 0)->as.decl.var_id;
  ck_assert_int_ne(outer, inner);
  ast_expr_t *p_in = stmt(then_blk, 1)->as.expr;
  ast_expr_t *p_out = stmt(body, 2)->as.expr;
  ck_assert_int_eq(arg(p_in->as.call.arglists, 0)->as.var.var_id, inner);
  ck_assert_int_eq(arg(p_out->as.call.arglists, 0)->as.var.var_id, outer);
}
END_TEST

START_TEST(assign_undefined) {
  parse_only(PROLOG "@main def main(): Unit =\n"
                    "  y = 1\n");
}
END_TEST

START_TEST(assign_to_val) {
  parse_only(PROLOG "@main def main(): Unit =\n"
                    "  val y = 1\n"
                    "  y = 2\n");
}
END_TEST

START_TEST(assign_to_param) {
  parse_only(PROLOG "def f(p: Int): Int =\n"
                    "  p = 2\n"
                    "  p\n"
                    "@main def main(): Unit =\n"
                    "  print(f(1))\n");
}
END_TEST

START_TEST(assign_wrong_type) {
  parse_only(PROLOG "@main def main(): Unit =\n"
                    "  var y = 1\n"
                    "  y = \"s\"\n");
}
END_TEST

START_TEST(assign_int_to_double) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  var d = 1.5\n"
                  "  d = 2\n");
  ck_assert_int_eq(stmt(func("main")->body, 1)->as.assign.value->type,
                   VAL_INT);
}
END_TEST

/* ------------------------------------------------------------------ */
/* control flow                                                        */
/* ------------------------------------------------------------------ */

START_TEST(while_loop) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  var i = 0\n"
                  "  while i < 3 do\n"
                  "    print(i)\n"
                  "    i = i + 1\n"
                  "  print(i)\n");
  ast_block_t *body = func("main")->body;
  ck_assert_uint_eq(stmt_cnt(body), 3);
  ast_stmt_t *w = stmt(body, 1);
  ck_assert_int_eq(w->kind, AST_STMT_WHILE);
  ck_assert_int_eq(w->as.while_loop.cond->as.binary.op, AST_BIN_LT);
  ck_assert_uint_eq(stmt_cnt(w->as.while_loop.body), 2);
  ck_assert_int_eq(stmt(w->as.while_loop.body, 1)->kind, AST_STMT_ASSIGN);
}
END_TEST

START_TEST(for_oneline) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  for i <- 1 to 10 by 2 do print(i)\n"
                  "  for j <- 0 until 3 do\n"
                  "    print(j)\n");
  ast_block_t *body = func("main")->body;
  ast_stmt_t *f = stmt(body, 0);
  ck_assert_int_eq(f->kind, AST_STMT_FOR);
  ck_assert_str_eq(f->as.for_loop.var, "i");
  ck_assert(f->as.for_loop.inclusive);
  ck_assert_int_eq(f->as.for_loop.from->as.int_val, 1);
  ck_assert_int_eq(f->as.for_loop.to->as.int_val, 10);
  ck_assert_int_eq(f->as.for_loop.step->as.int_val, 2);
  ck_assert_uint_eq(f->as.for_loop.guards.cnt, 0);
  ast_expr_t *print = oneline(f->as.for_loop.body);
  ck_assert_int_eq(arg(print->as.call.arglists, 0)->as.var.var_id,
                   f->as.for_loop.var_id);

  ast_stmt_t *g = stmt(body, 1);
  ck_assert(!g->as.for_loop.inclusive);
  ck_assert_ptr_null(g->as.for_loop.step);
  ck_assert_int_ne(g->as.for_loop.var_id, f->as.for_loop.var_id);
}
END_TEST

START_TEST(for_guards) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  val limit = 10\n"
                  "  for\n"
                  "    i <- 0 until limit\n"
                  "    if i != 3\n"
                  "    if i < 8\n"
                  "  do\n"
                  "    print(i)\n");
  ast_stmt_t *f = stmt(func("main")->body, 1);
  ck_assert_int_eq(f->kind, AST_STMT_FOR);
  ck_assert_uint_eq(f->as.for_loop.guards.cnt, 2);
  ast_expr_t *g1 = f->as.for_loop.guards.first;
  ck_assert_int_eq(g1->as.binary.op, AST_BIN_NEQ);
  ck_assert_int_eq(g1->as.binary.lhs->as.var.var_id, f->as.for_loop.var_id);
  ck_assert_int_eq(g1->next->as.binary.op, AST_BIN_LT);
  ck_assert_int_eq(f->as.for_loop.to->kind, AST_EXPR_VAR);
}
END_TEST

START_TEST(if_statement) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  val x = readInt()\n"
                  "  if x < 0 then\n"
                  "    print(\"negative\")\n"
                  "  else if x == 0 then\n"
                  "    print(\"zero\")\n"
                  "  else\n"
                  "    print(\"positive\")\n"
                  "  if x > 5 then print(\"big\")\n");
  ast_block_t *body = func("main")->body;
  ck_assert_uint_eq(stmt_cnt(body), 3);

  ast_expr_t *i1 = stmt(body, 1)->as.expr;
  ck_assert_int_eq(i1->kind, AST_EXPR_IF);
  ck_assert_int_eq(i1->as.if_expr.cond->as.binary.op, AST_BIN_LT);
  ck_assert_uint_eq(stmt_cnt(i1->as.if_expr.then_blk), 1);
  ast_expr_t *i2 = oneline(i1->as.if_expr.else_blk); // else if
  ck_assert_int_eq(i2->kind, AST_EXPR_IF);
  ck_assert_int_eq(i2->as.if_expr.cond->as.binary.op, AST_BIN_EQ);
  ck_assert_ptr_nonnull(i2->as.if_expr.else_blk);

  ast_expr_t *i3 = stmt(body, 2)->as.expr; // BOOLTHEN: no else
  ck_assert_ptr_null(i3->as.if_expr.else_blk);
  ck_assert_int_eq(oneline(i3->as.if_expr.then_blk)->kind, AST_EXPR_CALL);
}
END_TEST

START_TEST(if_expression) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  var x = -5\n"
                  "  val a = if x < 0 then 0 - x else x\n"
                  "  val b = if x < 0 then 1 else 2.5\n"
                  "  print(a)\n");
  ast_block_t *body = func("main")->body;
  ast_expr_t *a = stmt(body, 1)->as.decl.init;
  ck_assert_int_eq(a->kind, AST_EXPR_IF);
  ck_assert_int_eq(a->type, VAL_INT);
  ck_assert_int_eq(oneline(a->as.if_expr.then_blk)->kind, AST_EXPR_BINARY);
  ck_assert_int_eq(oneline(a->as.if_expr.else_blk)->kind, AST_EXPR_VAR);

  ast_expr_t *b = stmt(body, 2)->as.decl.init;
  ck_assert_int_eq(b->type, VAL_DOUBLE); // Int / Double branches
}
END_TEST

START_TEST(return_statements) {
  parse_ok(PROLOG "def f(x: Int): Int =\n"
                  "  if x > 0 then\n"
                  "    return x\n"
                  "  0\n"
                  "def g(): Unit =\n"
                  "  return\n"
                  "@main def main(): Unit =\n"
                  "  g()\n");
  ast_block_t *fb = func("f")->body;
  ast_block_t *then_blk = stmt(fb, 0)->as.expr->as.if_expr.then_blk;
  ast_stmt_t *r = stmt(then_blk, 0);
  ck_assert_int_eq(r->kind, AST_STMT_RETURN);
  ck_assert_int_eq(r->as.expr->kind, AST_EXPR_VAR);
  // last statement 0 is the implicit result of the body
  ck_assert_int_eq(stmt(fb, 1)->kind, AST_STMT_EXPR);

  ast_stmt_t *bare = stmt(func("g")->body, 0);
  ck_assert_int_eq(bare->kind, AST_STMT_RETURN);
  ck_assert_ptr_null(bare->as.expr);
}
END_TEST

START_TEST(semicolons) {
  parse_ok(PROLOG "@main def main(): Unit =\n"
                  "  val a = 1; val b = 2; print(a + b)\n");
  ck_assert_uint_eq(stmt_cnt(func("main")->body), 3);
}
END_TEST

/* ------------------------------------------------------------------ */
/* EXTKW                                                               */
/* ------------------------------------------------------------------ */

START_TEST(extension_methods) {
  parse_ok(PROLOG
           "extension (value: Int)\n"
           "  def twice: Int = value * 2\n"
           "  def plus(other: Int): Int = value + other\n"
           "@main def main(): Unit =\n"
           "  val n = 6\n"
           "  print(n.twice + n.plus(3))\n");
  ast_func_t *tw = func("twice");
  ck_assert_ptr_nonnull(tw->receiver);
  ck_assert_str_eq(tw->receiver->name, "value");
  ck_assert_int_eq(tw->receiver->type, VAL_INT);
  ck_assert_ptr_null(tw->param_lists);
  ast_expr_t *b = oneline(tw->body);
  ck_assert_int_eq(b->as.binary.lhs->as.var.var_id, tw->receiver->var_id);

  ast_func_t *pl = func("plus");
  ck_assert_int_ne(pl->receiver->var_id, tw->receiver->var_id);
  ck_assert_uint_eq(pl->param_lists->cnt, 1);

  // n.twice + n.plus(3): methods registered as Int.twice / Int.plus
  ast_expr_t *print = stmt(func("main")->body, 1)->as.expr;
  ast_expr_t *sum = arg(print->as.call.arglists, 0);
  ast_expr_t *m1 = sum->as.binary.lhs;
  ast_expr_t *m2 = sum->as.binary.rhs;
  ck_assert_int_eq(m1->kind, AST_EXPR_MEMBER);
  ck_assert_str_eq(m1->as.member.name, "twice");
  ck_assert_int_eq(m1->type, VAL_INT);
  ck_assert_ptr_null(m1->as.member.arglists);
  ck_assert_str_eq(m2->as.member.name, "plus");
  ck_assert_uint_eq(m2->as.member.arglists->args.cnt, 1);
  ck_assert_int_eq(sum->type, VAL_INT);
}

START_TEST(extension_redefinition) {
  parse_only(PROLOG "extension (v: Int)\n"
                    "  def m: Int = v\n"
                    "  def m: Int = v\n"
                    "@main def main(): Unit =\n"
                    "  print(1)\n");
}
END_TEST

START_TEST(syntax_def_without_name) {
  parse_only(PROLOG "def 5(): Int = 1\n");
}
END_TEST

START_TEST(syntax_val_name_literal) {
  parse_only(PROLOG "@main def main(): Unit =\n"
                    "  val 5 = 1\n");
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
  Suite *s = suite_create("parser_ast");
  TCase *tc;

  tc = new_tcase(s, "functions");
  tcase_add_test(tc, fn_header);
  tcase_add_test(tc, fn_return_type_omitted);
  tcase_add_test(tc, fn_paramlists);
  tcase_add_test(tc, fn_forward_call);

  tc = new_tcase(s, "variables");
  tcase_add_test(tc, decl_val_var);
  tcase_add_test(tc, decl_shadowing);
  tcase_add_test(tc, assign_int_to_double);
  tcase_add_exit_test(tc, assign_undefined, SEM_ERR_UNDEF);
  tcase_add_exit_test(tc, assign_to_val, SEM_ERR_UNMOD);
  tcase_add_exit_test(tc, assign_to_param, SEM_ERR_UNMOD);
  tcase_add_exit_test(tc, assign_wrong_type, SEM_ERR_COMP);

  tc = new_tcase(s, "control");
  tcase_add_test(tc, while_loop);
  tcase_add_test(tc, for_oneline);
  tcase_add_test(tc, for_guards);
  tcase_add_test(tc, if_statement);
  tcase_add_test(tc, if_expression);
  tcase_add_test(tc, return_statements);
  tcase_add_test(tc, semicolons);

  tc = new_tcase(s, "extkw");
  tcase_add_test(tc, extension_methods);
  tcase_add_exit_test(tc, extension_redefinition, SEM_ERR_REDEF);

  tc = new_tcase(s, "syntax");
  tcase_add_exit_test(tc, syntax_def_without_name, SYNTAX_ERR);
  tcase_add_exit_test(tc, syntax_val_name_literal, SYNTAX_ERR);

  SRunner *sr = srunner_create(s);
  srunner_set_fork_status(sr, CK_FORK);
  srunner_run_all(sr, CK_NORMAL);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

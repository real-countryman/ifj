/**
 * @file tests/ast_postfix/test_ast_postfix.c
 * @brief Unit tests of ast_from_postfix() (src/ast/ast_postfix.c)
 *
 * Postfixes are written by hand in the shape parse_expression() produces
 * (including braces_cnt / brace_sizes of call items), the symtable is the
 * real one (src/symtable) and holds only variables. Check framework, fork
 * mode.
 */

#include <check.h>
#include <stdlib.h>
#include <string.h>

#include "ast/ast.h"
#include "../../src/ast/ast_postfix.h"

// ---- fixture ----

static ast_t ast;
static symtable_t *st;

// trees of the test, they are not in a function of the tree -> freed here
#define MAX_KEPT 64
static ast_expr_t *kept[MAX_KEPT];
static size_t kept_cnt;

static ast_expr_t *keep(ast_expr_t *e) {
  if (e != NULL) {
    ck_assert_uint_lt(kept_cnt, MAX_KEPT);
    kept[kept_cnt++] = e;
  }
  return e;
}

static void setup(void) {
  ast_init(&ast);
  kept_cnt = 0;
  st = symtable_init();
  ck_assert_ptr_nonnull(st);
}

static void teardown(void) {
  destroy_symtable(st);
  for (size_t i = 0; i < kept_cnt; i++) {
    ast_expr_free(kept[i]);
  }
  kept_cnt = 0;
  ast_destroy(&ast);
}

// ---- postfix builders ----

static symtable_token_t item(TokenTypeKeyword tt, val_type_t type) {
  symtable_token_t it;
  memset(&it, 0, sizeof(it));
  it.token.type = tt;
  it.identifier_type = LITERAL;
  it.type = type;
  return it;
}

static symtable_token_t I(int v) {
  symtable_token_t it = item(TYPE_INT, VAL_INT);
  it.token.att.integer = v;
  return it;
}

static symtable_token_t D(double v) {
  symtable_token_t it = item(TYPE_DOUBLE, VAL_DOUBLE);
  it.token.att.decimal = v;
  return it;
}

static symtable_token_t S(char *v) {
  symtable_token_t it = item(TYPE_STRING, VAL_STRING);
  it.token.att.string = v;
  return it;
}

static symtable_token_t ID(char *name, val_type_t type) {
  symtable_token_t it = item(TYPE_IDENTIFIER, type);
  it.token.att.string = name;
  return it;
}

static symtable_token_t OP(TokenTypeKeyword tt, val_type_t type) {
  return item(tt, type);
}

static symtable_token_t NEG(val_type_t type) {
  symtable_token_t it = item(TYPE_MINUS, type);
  it.uminus = true;
  return it;
}

// call item; sizes has cnt numbers (arguments per list), NULL for cnt == 0
static symtable_token_t CALL(char *name, val_type_t ret, size_t cnt,
                             size_t *sizes) {
  symtable_token_t it = ID(name, ret);
  it.identifier_type = FUNC;
  it.braces_cnt = cnt;
  it.brace_sizes = sizes;
  return it;
}

static symtable_token_t MEM(char *name, val_type_t ret) {
  symtable_token_t it = ID(name, ret);
  it.identifier_type = VALMEM;
  return it;
}

static symtable_token_t EXT(char *name, val_type_t ret, size_t cnt,
                            size_t *sizes) {
  symtable_token_t it = CALL(name, ret, cnt, sizes);
  it.identifier_type = EXTKW;
  return it;
}

static symtable_token_t CONV(symtable_token_t it) {
  it.impl_int_conversion = true;
  return it;
}

#define SIZES(...) ((size_t[]){__VA_ARGS__})

#define PF(...)                                                                \
  keep(ast_from_postfix(&ast,                                                  \
                        &(postfix_t){.expr_type = VAL_UNKNOWN,                 \
                                     .tokens =                                 \
                                         (symtable_token_t[]){__VA_ARGS__},    \
                                     .token_cnt = sizeof((symtable_token_t[]){  \
                                                      __VA_ARGS__}) /          \
                                                  sizeof(symtable_token_t)},   \
                        st))

// ---- helpers ----

static void add_var(char *name, val_type_t type, int id) {
  sym_data_t d = {.kind = SYM_VAR};
  d.details.var.type = type;
  d.details.var.unique_id = id;
  ck_assert_ptr_nonnull(insert_symbol(st, name, &d));
}

static ast_expr_t *arg(ast_arglist_t *l, size_t i) {
  ast_expr_t *e = l->args.first;
  while (i-- && e != NULL) {
    e = e->next;
  }
  return e;
}

// ---- base: literals, variables, operators ----

START_TEST(single_literal) {
  ast_expr_t *e = PF(I(42));
  ck_assert_ptr_nonnull(e);
  ck_assert_int_eq(e->kind, AST_EXPR_INT);
  ck_assert_int_eq(e->as.int_val, 42);
  ck_assert_int_eq(e->type, VAL_INT);
  ck_assert(!e->int2float);
}
END_TEST

START_TEST(literal_kinds) {
  ck_assert_int_eq(PF(D(1.5))->kind, AST_EXPR_DOUBLE);
  ck_assert_str_eq(PF(S("ab"))->as.str_val, "ab");
  ck_assert_int_eq(PF(OP(KEYWORD_TRUE, VAL_BOOLEAN))->as.bool_val, true);
  ck_assert_int_eq(PF(OP(KEYWORD_FALSE, VAL_BOOLEAN))->as.bool_val, false);
  ast_expr_t *u = PF(OP(TYPE_UNIT, VAL_UNIT));
  ck_assert_int_eq(u->kind, AST_EXPR_UNIT);
  ck_assert_int_eq(u->type, VAL_UNIT);
}
END_TEST

START_TEST(variable_gets_id_and_type) {
  add_var("x", VAL_DOUBLE, 17);
  ast_expr_t *e = PF(ID("x", VAL_DOUBLE));
  ck_assert_int_eq(e->kind, AST_EXPR_VAR);
  ck_assert_str_eq(e->as.var.name, "x");
  ck_assert_int_eq(e->as.var.var_id, 17);
  ck_assert_int_eq(e->type, VAL_DOUBLE);
}
END_TEST

START_TEST(variable_inner_scope_shadows) {
  add_var("x", VAL_INT, 1);
  enter_scope(st);
  add_var("x", VAL_STRING, 2);
  ast_expr_t *e = PF(ID("x", VAL_STRING));
  ck_assert_int_eq(e->as.var.var_id, 2);
  ck_assert_int_eq(e->type, VAL_STRING);
}
END_TEST

// 1 + 2 * 3  ->  1 2 3 * +
START_TEST(precedence_tree) {
  ast_expr_t *e = PF(I(1), I(2), I(3), OP(TYPE_MUL, VAL_INT),
                     OP(TYPE_PLUS, VAL_INT));
  ck_assert_int_eq(e->kind, AST_EXPR_BINARY);
  ck_assert_int_eq(e->as.binary.op, AST_BIN_ADD);
  ck_assert_int_eq(e->as.binary.lhs->as.int_val, 1);
  ast_expr_t *r = e->as.binary.rhs;
  ck_assert_int_eq(r->as.binary.op, AST_BIN_MUL);
  ck_assert_int_eq(r->as.binary.lhs->as.int_val, 2);
  ck_assert_int_eq(r->as.binary.rhs->as.int_val, 3);
}
END_TEST

// 10 - 4 - 3  ->  10 4 - 3 -   (left associative)
START_TEST(left_assoc_sub) {
  ast_expr_t *e = PF(I(10), I(4), OP(TYPE_MINUS, VAL_INT), I(3),
                     OP(TYPE_MINUS, VAL_INT));
  ck_assert_int_eq(e->as.binary.op, AST_BIN_SUB);
  ck_assert_int_eq(e->as.binary.rhs->as.int_val, 3);
  ck_assert_int_eq(e->as.binary.lhs->as.binary.lhs->as.int_val, 10);
}
END_TEST

START_TEST(all_binops) {
  struct {
    TokenTypeKeyword t;
    ast_binop_t op;
  } map[] = {{TYPE_PLUS, AST_BIN_ADD}, {TYPE_MINUS, AST_BIN_SUB},
             {TYPE_MUL, AST_BIN_MUL},  {TYPE_DIV, AST_BIN_DIV},
             {TYPE_LT, AST_BIN_LT},    {TYPE_LEQ, AST_BIN_LEQ},
             {TYPE_GT, AST_BIN_GT},    {TYPE_GEQ, AST_BIN_GEQ},
             {TYPE_EQ, AST_BIN_EQ},    {TYPE_NEQ, AST_BIN_NEQ},
             {TYPE_AND, AST_BIN_AND},  {TYPE_OR, AST_BIN_OR}};
  for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
    ast_expr_t *e = PF(I(1), I(2), OP(map[i].t, VAL_INT));
    ck_assert_ptr_nonnull(e);
    ck_assert_int_eq(e->as.binary.op, map[i].op);
  }
}
END_TEST

START_TEST(result_type_from_postfix) {
  // 7 / 2 is Int (IDIV), "a" + "b" is String (CONCAT), 1 < 2 Boolean
  ck_assert_int_eq(PF(I(7), I(2), OP(TYPE_DIV, VAL_INT))->type, VAL_INT);
  ck_assert_int_eq(PF(S("a"), S("b"), OP(TYPE_PLUS, VAL_STRING))->type,
                   VAL_STRING);
  ck_assert_int_eq(PF(I(1), I(2), OP(TYPE_LT, VAL_BOOLEAN))->type,
                   VAL_BOOLEAN);
}
END_TEST

// -x  vs  a - b
START_TEST(unary_minus_vs_binary) {
  add_var("x", VAL_INT, 0);
  ast_expr_t *u = PF(ID("x", VAL_INT), NEG(VAL_INT));
  ck_assert_int_eq(u->kind, AST_EXPR_UNARY);
  ck_assert_int_eq(u->as.unary.op, AST_UN_NEG);
  ck_assert_int_eq(u->as.unary.operand->kind, AST_EXPR_VAR);

  // 1 - -2  ->  1 2 -u -
  ast_expr_t *b = PF(I(1), I(2), NEG(VAL_INT), OP(TYPE_MINUS, VAL_INT));
  ck_assert_int_eq(b->kind, AST_EXPR_BINARY);
  ck_assert_int_eq(b->as.binary.rhs->kind, AST_EXPR_UNARY);
}
END_TEST

// !a && b  ->  a ! b &&
START_TEST(not_and) {
  add_var("a", VAL_BOOLEAN, 0);
  add_var("b", VAL_BOOLEAN, 1);
  ast_expr_t *e = PF(ID("a", VAL_BOOLEAN), OP(TYPE_NOT, VAL_BOOLEAN),
                     ID("b", VAL_BOOLEAN), OP(TYPE_AND, VAL_BOOLEAN));
  ck_assert_int_eq(e->as.binary.op, AST_BIN_AND);
  ck_assert_int_eq(e->as.binary.lhs->kind, AST_EXPR_UNARY);
  ck_assert_int_eq(e->as.binary.lhs->as.unary.op, AST_UN_NOT);
  ck_assert_int_eq(e->type, VAL_BOOLEAN);
}
END_TEST

// ---- INT2FLOAT ----

// i + 1.5 -> i(conv) 1.5 +
START_TEST(int2float_left_operand) {
  add_var("i", VAL_INT, 3);
  ast_expr_t *e = PF(CONV(ID("i", VAL_INT)), D(1.5), OP(TYPE_PLUS, VAL_DOUBLE));
  ck_assert(e->as.binary.lhs->int2float);
  ck_assert_int_eq(e->as.binary.lhs->type, VAL_INT); // type stays Int
  ck_assert(!e->as.binary.rhs->int2float);
  ck_assert_int_eq(e->type, VAL_DOUBLE);
}
END_TEST

// 1.5 * (2 + 3) -> 1.5 2 3 +(conv) *   the flag lands on the subtree root
START_TEST(int2float_on_subtree_root) {
  ast_expr_t *e = PF(D(1.5), I(2), I(3), CONV(OP(TYPE_PLUS, VAL_INT)),
                     OP(TYPE_MUL, VAL_DOUBLE));
  ast_expr_t *r = e->as.binary.rhs;
  ck_assert_int_eq(r->kind, AST_EXPR_BINARY);
  ck_assert(r->int2float);
  ck_assert(!r->as.binary.lhs->int2float);
  ck_assert(!r->as.binary.rhs->int2float);
}
END_TEST

// a stray flag on a non-Int item is ignored
START_TEST(int2float_ignored_on_double) {
  ast_expr_t *e = PF(CONV(D(1.0)));
  ck_assert(!e->int2float);
}
END_TEST

// f(2) with f(Double): expression.c puts the flag on the argument's last item
START_TEST(int2float_on_argument) {
  ast_expr_t *e = PF(CONV(I(2)), CALL("f", VAL_DOUBLE, 1, SIZES(1)));
  ck_assert(arg(e->as.call.arglists, 0)->int2float);
  ck_assert(!e->int2float);
}
END_TEST

// ---- FUNEXP: calls, argument lists from brace_sizes ----

// f(a + 1, 2): a 1 + 2 f{2}
START_TEST(call_args) {
  add_var("a", VAL_INT, 5);
  ast_expr_t *e = PF(ID("a", VAL_INT), I(1), OP(TYPE_PLUS, VAL_INT), I(2),
                     CALL("f", VAL_STRING, 1, SIZES(2)));
  ck_assert_int_eq(e->kind, AST_EXPR_CALL);
  ck_assert_str_eq(e->as.call.name, "f");
  ck_assert_int_eq(e->type, VAL_STRING);
  ast_arglist_t *l = e->as.call.arglists;
  ck_assert_ptr_nonnull(l);
  ck_assert_ptr_null(l->next);
  ck_assert_uint_eq(l->args.cnt, 2);
  ck_assert_int_eq(arg(l, 0)->kind, AST_EXPR_BINARY);
  ck_assert_int_eq(arg(l, 1)->as.int_val, 2);
}
END_TEST

// foo() -> one empty list (not NULL)
START_TEST(call_empty_list) {
  ast_expr_t *e = PF(CALL("foo", VAL_INT, 1, SIZES(0)));
  ck_assert_ptr_nonnull(e->as.call.arglists);
  ck_assert_uint_eq(e->as.call.arglists->args.cnt, 0);
}
END_TEST

// f(g(1), 2) + 3  ->  1 g{1} 2 f{2} 3 +
START_TEST(call_nested_in_expression) {
  ast_expr_t *e = PF(I(1), CALL("g", VAL_INT, 1, SIZES(1)), I(2),
                     CALL("f", VAL_INT, 1, SIZES(2)), I(3),
                     OP(TYPE_PLUS, VAL_INT));
  ast_expr_t *f = e->as.binary.lhs;
  ck_assert_str_eq(f->as.call.name, "f");
  ast_expr_t *g = arg(f->as.call.arglists, 0);
  ck_assert_str_eq(g->as.call.name, "g");
  ck_assert_int_eq(arg(g->as.call.arglists, 0)->as.int_val, 1);
  ck_assert_int_eq(arg(f->as.call.arglists, 1)->as.int_val, 2);
}
END_TEST

// later(1, 2) of a function that is not in the symtable yet
START_TEST(call_unknown_function) {
  ast_expr_t *e = PF(I(1), I(2), CALL("later", UNKNOWN, 1, SIZES(2)));
  ck_assert_int_eq(e->kind, AST_EXPR_CALL);
  ck_assert_int_eq(e->type, UNKNOWN);
  ck_assert_uint_eq(e->as.call.arglists->args.cnt, 2);
}
END_TEST

// ---- PARAMLISTS ----

// 1 + answer -> arglists NULL
START_TEST(paramlists_parameterless) {
  ast_expr_t *e = PF(I(1), CALL("answer", VAL_INT, 0, NULL),
                     OP(TYPE_PLUS, VAL_INT));
  ck_assert_ptr_null(e->as.binary.rhs->as.call.arglists);
}
END_TEST

// add(1)(2.5)() -> lists {1}, {1}, {}
START_TEST(paramlists_split) {
  ast_expr_t *e = PF(I(1), D(2.5), CALL("add", VAL_DOUBLE, 3, SIZES(1, 1, 0)));
  ast_arglist_t *l = e->as.call.arglists;
  ck_assert_uint_eq(l->args.cnt, 1);
  ck_assert_int_eq(arg(l, 0)->as.int_val, 1);
  l = l->next;
  ck_assert_uint_eq(l->args.cnt, 1);
  ck_assert_int_eq(arg(l, 0)->kind, AST_EXPR_DOUBLE);
  l = l->next;
  ck_assert_ptr_nonnull(l);
  ck_assert_uint_eq(l->args.cnt, 0);
  ck_assert_ptr_null(l->next);
}
END_TEST

// f(1, 2)(3) -> {2}, {1}
START_TEST(paramlists_multi_arg_list) {
  ast_expr_t *e = PF(I(1), I(2), I(3), CALL("f", VAL_INT, 2, SIZES(2, 1)));
  ast_arglist_t *l = e->as.call.arglists;
  ck_assert_uint_eq(l->args.cnt, 2);
  ck_assert_int_eq(arg(l, 1)->as.int_val, 2);
  ck_assert_uint_eq(l->next->args.cnt, 1);
  ck_assert_int_eq(arg(l->next, 0)->as.int_val, 3);
}
END_TEST

// ---- VALMEM / EXTKW ----

// "abc".length + 1
START_TEST(valmem_member) {
  ast_expr_t *e = PF(S("abc"), MEM("length", VAL_INT), I(1),
                     OP(TYPE_PLUS, VAL_INT));
  ast_expr_t *m = e->as.binary.lhs;
  ck_assert_int_eq(m->kind, AST_EXPR_MEMBER);
  ck_assert_str_eq(m->as.member.name, "length");
  ck_assert_ptr_null(m->as.member.arglists);
  ck_assert_str_eq(m->as.member.receiver->as.str_val, "abc");
  ck_assert_int_eq(m->type, VAL_INT);
}
END_TEST

// d.floor.toInt -> d floor toInt
START_TEST(valmem_chain) {
  add_var("d", VAL_DOUBLE, 0);
  ast_expr_t *e = PF(ID("d", VAL_DOUBLE), MEM("floor", VAL_DOUBLE),
                     MEM("toInt", VAL_INT));
  ck_assert_str_eq(e->as.member.name, "toInt");
  ck_assert_str_eq(e->as.member.receiver->as.member.name, "floor");
  ck_assert_int_eq(e->as.member.receiver->as.member.receiver->kind,
                   AST_EXPR_VAR);
}
END_TEST

// x.plus(1 + 2), x.twice, x.foo()
START_TEST(extkw_methods) {
  add_var("x", VAL_INT, 9);

  ast_expr_t *e = PF(ID("x", VAL_INT), I(1), I(2), OP(TYPE_PLUS, VAL_INT),
                     EXT("plus", VAL_INT, 1, SIZES(1)));
  ck_assert_int_eq(e->kind, AST_EXPR_MEMBER);
  ck_assert_int_eq(e->as.member.receiver->as.var.var_id, 9);
  ck_assert_uint_eq(e->as.member.arglists->args.cnt, 1);
  ck_assert_int_eq(arg(e->as.member.arglists, 0)->kind, AST_EXPR_BINARY);

  e = PF(ID("x", VAL_INT), EXT("twice", VAL_INT, 0, NULL));
  ck_assert_ptr_null(e->as.member.arglists);
  ck_assert_int_eq(e->as.member.receiver->kind, AST_EXPR_VAR);

  e = PF(ID("x", VAL_INT), EXT("foo", VAL_STRING, 1, SIZES(0)));
  ck_assert_ptr_nonnull(e->as.member.arglists);
  ck_assert_uint_eq(e->as.member.arglists->args.cnt, 0);
}
END_TEST

// x.later(1)(2, 3): extension method not known yet
START_TEST(extkw_unknown_method) {
  add_var("x", VAL_INT, 4);
  ast_expr_t *e = PF(ID("x", VAL_INT), I(1), I(2), I(3),
                     EXT("later", UNKNOWN, 2, SIZES(1, 2)));
  ck_assert_int_eq(e->type, UNKNOWN);
  ck_assert_int_eq(e->as.member.receiver->as.var.var_id, 4);
  ck_assert_uint_eq(e->as.member.arglists->args.cnt, 1);
  ck_assert_uint_eq(e->as.member.arglists->next->args.cnt, 2);
}
END_TEST

// ---- malformed -> NULL ----

START_TEST(empty_postfix) {
  postfix_t pf = {.expr_type = VAL_UNKNOWN, .token_cnt = 0, .tokens = NULL};
  ck_assert_ptr_null(ast_from_postfix(&ast, &pf, st));
  ck_assert_ptr_null(ast_from_postfix(&ast, NULL, st));
}
END_TEST

START_TEST(malformed) {
  ck_assert_ptr_null(PF(I(1), OP(TYPE_PLUS, VAL_INT)));     // missing operand
  ck_assert_ptr_null(PF(I(1), I(2)));                       // two roots
  ck_assert_ptr_null(PF(NEG(VAL_INT)));                     // -u alone
  ck_assert_ptr_null(PF(I(1), OP(TYPE_ASSIGN, VAL_INT)));   // not an operator
}
END_TEST

START_TEST(unknown_variable) {
  // expression.c writes an unknown name as FUNC, a LITERAL identifier is
  // always a variable from the symtable
  ck_assert_ptr_null(PF(ID("nope", VAL_INT)));
}
END_TEST

START_TEST(call_missing_args) {
  ck_assert_ptr_null(PF(I(1), CALL("f", VAL_INT, 1, SIZES(2))));
  ck_assert_ptr_null(PF(CALL("f", VAL_INT, 1, NULL))); // sizes missing
}
END_TEST

START_TEST(member_missing_receiver) {
  ck_assert_ptr_null(PF(MEM("length", VAL_INT)));
  ck_assert_ptr_null(PF(I(1), EXT("plus", VAL_INT, 1, SIZES(1))));
}
END_TEST

// ---- runner ----

static TCase *tcase(Suite *s, const char *name) {
  TCase *tc = tcase_create(name);
  tcase_add_checked_fixture(tc, setup, teardown);
  suite_add_tcase(s, tc);
  return tc;
}

int main(void) {
  Suite *s = suite_create("ast_postfix");
  TCase *tc;

  tc = tcase(s, "base");
  tcase_add_test(tc, single_literal);
  tcase_add_test(tc, literal_kinds);
  tcase_add_test(tc, variable_gets_id_and_type);
  tcase_add_test(tc, variable_inner_scope_shadows);
  tcase_add_test(tc, precedence_tree);
  tcase_add_test(tc, left_assoc_sub);
  tcase_add_test(tc, all_binops);
  tcase_add_test(tc, result_type_from_postfix);
  tcase_add_test(tc, unary_minus_vs_binary);
  tcase_add_test(tc, not_and);

  tc = tcase(s, "int2float");
  tcase_add_test(tc, int2float_left_operand);
  tcase_add_test(tc, int2float_on_subtree_root);
  tcase_add_test(tc, int2float_ignored_on_double);
  tcase_add_test(tc, int2float_on_argument);

  tc = tcase(s, "funexp");
  tcase_add_test(tc, call_args);
  tcase_add_test(tc, call_empty_list);
  tcase_add_test(tc, call_nested_in_expression);
  tcase_add_test(tc, call_unknown_function);

  tc = tcase(s, "paramlists");
  tcase_add_test(tc, paramlists_parameterless);
  tcase_add_test(tc, paramlists_split);
  tcase_add_test(tc, paramlists_multi_arg_list);

  tc = tcase(s, "members");
  tcase_add_test(tc, valmem_member);
  tcase_add_test(tc, valmem_chain);
  tcase_add_test(tc, extkw_methods);
  tcase_add_test(tc, extkw_unknown_method);

  tc = tcase(s, "errors");
  tcase_add_test(tc, empty_postfix);
  tcase_add_test(tc, malformed);
  tcase_add_test(tc, unknown_variable);
  tcase_add_test(tc, call_missing_args);
  tcase_add_test(tc, member_missing_receiver);

  SRunner *sr = srunner_create(s);
  srunner_run_all(sr, CK_NORMAL);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

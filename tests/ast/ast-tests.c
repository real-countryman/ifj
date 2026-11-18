/**
 * @file tests/ast/ast-tests.c
 * @brief Unit tests of the AST module (src/ast/ast.c, src/ast/ast.h), written
 *        in STAGES so they can really be driven test-first.
 *
 * Why stages: ast.h / ast.c grow step by step. A test file that needs the whole
 * API does not even compile until everything exists, so you never get a clean
 * red -> green cycle. Here every group belongs to a stage N (name test_sN_*)
 * and is compiled only when AST_STAGE >= N:
 *
 *   1 memory       ast_init, ast_destroy, ast_strdup
 *   2 literals     ast_int_lit / double / string / unit / bool
 *   3 operators    ast_var, ast_unary, ast_binary, ast_expr_list_append
 *   4 calls        ast_arglist_new, ast_arglists_append, ast_call, ast_member
 *   5 statements   ast_block_*, ast_var_decl, ast_assign, ast_while, ast_for,
 *                  ast_return, ast_expr_stmt
 *   6 if           ast_if_expr
 *   7 functions    ast_param_new, ast_paramlist(s)_*, ast_func_new, ast_add_func
 *   8 shapes       what the parser builds (FUNEXP, CONTROL, VALMEM, EXTKW,
 *                  PARAMLISTS) - needs everything above
 *   9 freeing      ast_destroy and ast_*_free give back every allocation
 *                  (counted through -Wl,--wrap, see live_allocs)
 *
 * TDD loop for one stage N:
 *   1. RED   add the declarations to ast.h and empty bodies to ast.c, then
 *            `make unit STAGE=N FILTER=test_sN_`  -> compiles, groups FAIL
 *   2. GREEN implement until it passes
 *   3. `make tdd` shows the first stage that is still red
 *
 * Run one group:  ./build/test_ast_sN GROUP_SUBSTRING
 *
 * Not covered (needs a failing malloc): the out-of-memory path, which exits
 * with INTERN_ERR through SAFE_MALLOC. Leaks: stage 9 counts them itself,
 * `make memcheck` / `make unit SAN=1` check the rest.
 *
 * AI-ASSISTED (Claude). Prompt: "Urob mi mega vela unit testov v C na TDD pre AST"
 *                       (split into stages, make tdd)
 */
#define _POSIX_C_SOURCE 200809L

#ifndef AST_STAGE
#define AST_STAGE 9
#endif

#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* POSIX stack_t (signal.h) collides with the project stack_t used by symtable.h */
#define stack_t proj_stack_t
#include "ast/ast.h"
#include "../scanner/testlib.h"

#define SETUP                                                                 \
  ast_t ast;                                                                  \
  ast_init (&ast)
#define TEARDOWN ast_destroy (&ast)

#if defined(__GNUC__)
#define MAYBE_UNUSED __attribute__ ((unused))
#else
#define MAYBE_UNUSED
#endif

MAYBE_UNUSED static char ctx_buf[128];
#define BEGINF(...)                                                           \
  do                                                                          \
    {                                                                         \
      snprintf (ctx_buf, sizeof ctx_buf, __VA_ARGS__);                        \
      t_begin (ctx_buf);                                                      \
    }                                                                         \
  while (0)

/* ------------------------------------------------------------ helpers --- */

/* --- allocation tracking (test side only)
 *
 * The binary is linked with -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,
 * --wrap=free, so every allocation of ast.c and of the tests goes through the
 * functions below. They keep the set of live pointers:
 *   - live_allocs()   how many are live now, so a test can check that a
 *                     constructor allocates exactly n blocks and that
 *                     ast_destroy() / ast_*_free() give all of them back
 *   - track_sweep()   after every group frees what the group left behind
 *                     (nodes a test never attached to a tree), so valgrind
 *                     stays clean without freeing by hand in every test
 * The ownership tests (stage 9) check live_allocs() BEFORE any sweep, so the
 * sweep cannot hide a leak of ast_destroy(). */
void *__real_malloc (size_t n);
void *__real_calloc (size_t n, size_t size);
void *__real_realloc (void *p, size_t n);
void __real_free (void *p);

#define TRACK_TOMB ((void *)1)
static void **track_tab;
static size_t track_cap, track_used, track_live;

static size_t
track_slot (const void *p)
{
  return (size_t)(((uintptr_t)p >> 4) * 11400714819323198485ull) & (track_cap - 1);
}

static void track_add (void *p);

static void
track_grow (void)
{
  void **old = track_tab;
  size_t old_cap = track_cap;
  track_cap = old_cap ? old_cap * 2 : 1024;
  track_tab = __real_calloc (track_cap, sizeof *track_tab);
  if (track_tab == NULL)
    abort ();
  track_used = track_live = 0;
  for (size_t i = 0; i < old_cap; i++)
    if (old[i] != NULL && old[i] != TRACK_TOMB)
      track_add (old[i]);
  __real_free (old);
}

static void
track_add (void *p)
{
  if (p == NULL)
    return;
  if ((track_used + 1) * 2 > track_cap)
    track_grow ();
  size_t i = track_slot (p);
  while (track_tab[i] != NULL && track_tab[i] != TRACK_TOMB)
    i = (i + 1) & (track_cap - 1);
  if (track_tab[i] == NULL)
    track_used++;
  track_tab[i] = p;
  track_live++;
}

/* false: not allocated through the wrappers (libc-internal) */
static int
track_remove (void *p)
{
  if (p == NULL || track_cap == 0)
    return 0;
  size_t i = track_slot (p);
  while (track_tab[i] != NULL)
    {
      if (track_tab[i] == p)
        {
          track_tab[i] = TRACK_TOMB;
          track_live--;
          return 1;
        }
      i = (i + 1) & (track_cap - 1);
    }
  return 0;
}

void *
__wrap_malloc (size_t n)
{
  void *p = __real_malloc (n);
  track_add (p);
  return p;
}

void *
__wrap_calloc (size_t n, size_t size)
{
  void *p = __real_calloc (n, size);
  track_add (p);
  return p;
}

void *
__wrap_realloc (void *old, size_t n)
{
  void *p = __real_realloc (old, n);
  if (p != NULL || n == 0)
    {
      track_remove (old);
      track_add (p);
    }
  return p;
}

void
__wrap_free (void *p)
{
  track_remove (p);
  __real_free (p);
}

MAYBE_UNUSED static size_t
live_allocs (void)
{
  return track_live;
}

/* frees everything still live (called between groups) */
MAYBE_UNUSED static void
track_sweep (void)
{
  for (size_t i = 0; i < track_cap; i++)
    if (track_tab[i] != NULL && track_tab[i] != TRACK_TOMB)
      {
        __real_free (track_tab[i]);
        track_tab[i] = NULL;
      }
  if (track_tab != NULL)
    memset (track_tab, 0, track_cap * sizeof *track_tab);
  track_used = track_live = 0;
}

/* number of live allocations (the tree argument is kept for readability) */
static size_t
n_allocs (const ast_t *a)
{
  (void)a;
  return live_allocs ();
}

/* ast_t ast must be in scope; expr is evaluated once, n is the expected
 * number of NEW allocations */
#define EXPECT_ALLOCS(label, expr, n)                                         \
  do                                                                          \
    {                                                                         \
      size_t before_ = n_allocs (&ast);                                       \
      t_begin (label);                                                        \
      CHECK ((expr) != NULL);                                                 \
      EXPECT_INT (n_allocs (&ast) - before_, n);                              \
    }                                                                         \
  while (0)

#if AST_STAGE >= 2
MAYBE_UNUSED static ast_expr_t *
num (ast_t *a, int v)
{
  return ast_int_lit (a, v);
}
#endif

#if AST_STAGE >= 3
static ast_expr_t *
id (ast_t *a, const char *name)
{
  return ast_var (a, name);
}

static size_t
n_exprs (const ast_expr_t *e)
{
  size_t n = 0;
  for (; e != NULL; e = e->next)
    n++;
  return n;
}

static const ast_binop_t ALL_BINOPS[]
    = { AST_BIN_ADD, AST_BIN_SUB, AST_BIN_MUL, AST_BIN_DIV,
        AST_BIN_LT,  AST_BIN_LEQ, AST_BIN_GT,  AST_BIN_GEQ,
        AST_BIN_EQ,  AST_BIN_NEQ, AST_BIN_AND, AST_BIN_OR };
#define ALL_BINOPS_CNT (sizeof ALL_BINOPS / sizeof ALL_BINOPS[0])
#endif

#if AST_STAGE >= 4
/* One argument list with n expressions. */
static ast_arglist_t *
args (ast_t *a, size_t n, ...)
{
  ast_arglist_t *l = ast_arglist_new (a);
  va_list ap;
  va_start (ap, n);
  for (size_t i = 0; l != NULL && i < n; i++)
    ast_expr_list_append (&l->args, va_arg (ap, ast_expr_t *));
  va_end (ap);
  return l;
}

static size_t
n_arglists (const ast_arglist_t *l)
{
  size_t n = 0;
  for (; l != NULL; l = l->next)
    n++;
  return n;
}
#endif

#if AST_STAGE >= 5
static ast_block_t *
blk1 (ast_t *a, ast_stmt_t *s)
{
  ast_block_t *b = ast_block_new (a);
  ast_block_append (b, s);
  return b;
}

static ast_block_t *
blk_expr (ast_t *a, ast_expr_t *e)
{
  return blk1 (a, ast_expr_stmt (a, e));
}

static size_t
n_stmts (const ast_block_t *b)
{
  size_t n = 0;
  for (const ast_stmt_t *s = b->first; s != NULL; s = s->next)
    n++;
  return n;
}

static const val_type_t ALL_TYPES[]
    = { VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_UNIT, VAL_BOOLEAN };
#define ALL_TYPES_CNT (sizeof ALL_TYPES / sizeof ALL_TYPES[0])
#endif

#if AST_STAGE >= 7
static ast_func_t *
mkfunc (ast_t *a, const char *name)
{
  ast_func_t *f = ast_func_new (a, name);
  if (f != NULL)
    ast_add_func (a, f);
  return f;
}

static size_t
n_params (const ast_param_t *p)
{
  size_t n = 0;
  for (; p != NULL; p = p->next)
    n++;
  return n;
}

static size_t
n_paramlists (const ast_paramlist_t *l)
{
  size_t n = 0;
  for (; l != NULL; l = l->next)
    n++;
  return n;
}

static size_t
n_funcs (const ast_t *a)
{
  size_t n = 0;
  for (const ast_func_t *f = a->first_func; f != NULL; f = f->next)
    n++;
  return n;
}
#endif

/* ------------------------------------------------------------ */
/* ===== STAGE 1: memory (init/destroy/strdup) ===== */
#if AST_STAGE >= 1

static void
test_s1_init_destroy (void)
{
  ast_t ast;

  t_begin ("init creates an empty tree");
  memset (&ast, 0xFF, sizeof ast);
  size_t live0 = live_allocs ();
  ast_init (&ast);
  EXPECT (ast.first_func == NULL);
  EXPECT (ast.last_func == NULL);

  t_begin ("init allocates nothing");
  EXPECT_INT (live_allocs () - live0, 0);

  t_begin ("destroy of an empty ast");
  ast_destroy (&ast);
  EXPECT (ast.first_func == NULL);
  EXPECT (ast.last_func == NULL);
  EXPECT_INT (live_allocs (), live0);

  t_begin ("destroy twice in a row");
  ast_destroy (&ast);
  EXPECT (ast.first_func == NULL);

  t_begin ("usable again after destroy + init");
  ast_init (&ast);
  char *s = ast_strdup (&ast, "again");
  CHECK (s != NULL);
  EXPECT_STR (s, "again");
  free (s); /* a string that is in no node belongs to the caller */
  ast_destroy (&ast);

  t_begin ("two asts are independent");
  ast_t a, b;
  ast_init (&a);
  ast_init (&b);
  char *sa = ast_strdup (&a, "one");
  char *sb = ast_strdup (&b, "two");
  CHECK (sa != NULL && sb != NULL);
  ast_destroy (&a);
  EXPECT_STR (sb, "two");
  ast_destroy (&b);
  free (sa);
  free (sb);
}

static void
test_s1_ownership_tracking (void)
{
  SETUP;
  size_t live0 = live_allocs ();

  t_begin ("strdup is exactly one allocation");
  char *one = ast_strdup (&ast, "abc");
  CHECK (one != NULL);
  EXPECT_INT (live_allocs () - live0, 1);

  t_begin ("every further strdup adds exactly one");
  char *more[10];
  for (int i = 0; i < 10; i++)
    {
      more[i] = ast_strdup (&ast, "x");
      CHECK (more[i] != NULL);
    }
  EXPECT_INT (live_allocs () - live0, 11);

  t_begin ("every copy is a distinct pointer");
  int ok = 1;
  for (int i = 0; i < 10; i++)
    {
      if (more[i] == one)
        ok = 0;
      for (int j = i + 1; j < 10; j++)
        if (more[i] == more[j])
          ok = 0;
    }
  EXPECT (ok);

  t_begin ("the copy is freed with plain free()");
  free (one);
  for (int i = 0; i < 10; i++)
    free (more[i]);
  EXPECT_INT (live_allocs (), live0);
  TEARDOWN;
}

static void
test_s1_strdup (void)
{
  SETUP;
  char src[] = "hello";

  t_begin ("copy has the same content");
  char *c = ast_strdup (&ast, src);
  CHECK (c != NULL);
  EXPECT_STR (c, "hello");

  t_begin ("copy is a different buffer");
  EXPECT (c != src);

  t_begin ("changing the source does not change the copy");
  src[0] = 'J';
  EXPECT_STR (c, "hello");

  t_begin ("empty string");
  char *e = ast_strdup (&ast, "");
  CHECK (e != NULL);
  EXPECT_STR (e, "");

  t_begin ("special characters survive");
  char *sp = ast_strdup (&ast, "a\nb\"c\\d\te #");
  CHECK (sp != NULL);
  EXPECT_STR (sp, "a\nb\"c\\d\te #");

  t_begin ("very long string (20000 chars)");
  size_t n = 20000;
  char *big = malloc (n + 1);
  CHECK (big != NULL);
  memset (big, 'x', n);
  big[n] = '\0';
  char *bc = ast_strdup (&ast, big);
  CHECK (bc != NULL);
  EXPECT_INT (strlen (bc), n);
  EXPECT (strcmp (bc, big) == 0);
  free (big);

  t_begin ("earlier strings survive later allocations");
  EXPECT_STR (c, "hello");
  EXPECT_STR (sp, "a\nb\"c\\d\te #");

  t_begin ("1000 strings are intact and distinct from their neighbours");
  char *ptrs[1000];
  char tmp[32];
  int ok = 1;
  for (int i = 0; i < 1000; i++)
    {
      snprintf (tmp, sizeof tmp, "str%d", i);
      ptrs[i] = ast_strdup (&ast, tmp);
      if (ptrs[i] == NULL)
        ok = 0;
    }
  CHECK (ok);
  for (int i = 0; i < 1000; i++)
    {
      snprintf (tmp, sizeof tmp, "str%d", i);
      if (strcmp (ptrs[i], tmp) != 0)
        ok = 0;
      if (i > 0 && ptrs[i] == ptrs[i - 1])
        ok = 0;
    }
  EXPECT (ok);
  TEARDOWN;
}
#endif /* AST_STAGE >= 1 */

/* ------------------------------------------------------------ */
/* ===== STAGE 2: literals ===== */
#if AST_STAGE >= 2

static void
test_s2_ownership_tracking (void)
{
  SETUP;
  EXPECT_ALLOCS ("an int literal is one allocation", ast_int_lit (&ast, 1), 1);
  EXPECT_ALLOCS ("a double literal is one allocation", ast_double_lit (&ast, 1.5), 1);
  EXPECT_ALLOCS ("a bool literal is one allocation", ast_bool_lit (&ast, true), 1);
  EXPECT_ALLOCS ("a unit literal is one allocation", ast_unit_lit (&ast), 1);
  EXPECT_ALLOCS ("a string literal is the node plus its copy", ast_string_lit (&ast, "s"), 2);
  TEARDOWN;
}

static void
test_s2_node_memory (void)
{
  SETUP;

  t_begin ("node after a 1-byte string is intact");
  CHECK (ast_strdup (&ast, "a") != NULL);
  ast_expr_t *d = ast_double_lit (&ast, 3.25);
  CHECK (d != NULL);
  EXPECT_DBL (d->as.double_val, 3.25);

  for (int len = 1; len <= 17; len++)
    {
      BEGINF ("nodes are 8-byte aligned after a string of %d chars", len);
      char s[32];
      memset (s, 'q', (size_t)len);
      s[len] = '\0';
      CHECK (ast_strdup (&ast, s) != NULL);
      ast_expr_t *e = ast_unit_lit (&ast);
      ast_expr_t *f = ast_double_lit (&ast, 1.0);
      CHECK (e != NULL && f != NULL);
      EXPECT_INT ((uintptr_t)e % 8, 0);
      EXPECT_INT ((uintptr_t)f % 8, 0);
    }
  TEARDOWN;
}

static void
test_s2_many_nodes (void)
{
  SETUP;
  enum { N = 20000 };
  ast_expr_t **v = malloc (N * sizeof *v);
  CHECK (v != NULL);

  t_begin ("20000 literals all allocate");
  int ok = 1;
  for (int i = 0; i < N; i++)
    {
      v[i] = ast_int_lit (&ast, i);
      if (v[i] == NULL)
        ok = 0;
      /* a big string now and then, mixed in with the nodes */
      if (i % 1000 == 0)
        {
          char *s = malloc (6001);
          if (s == NULL || ok == 0)
            {
              ok = 0;
              free (s);
              continue;
            }
          memset (s, 'z', 6000);
          s[6000] = '\0';
          if (ast_strdup (&ast, s) == NULL)
            ok = 0;
          free (s);
        }
    }
  CHECK (ok);

  t_begin ("no node was overwritten by a later one");
  for (int i = 0; i < N; i++)
    if (v[i]->as.int_val != i || v[i]->kind != AST_EXPR_INT)
      ok = 0;
  EXPECT (ok);

  t_begin ("all nodes are distinct");
  for (int i = 1; i < N; i++)
    if (v[i] == v[i - 1])
      ok = 0;
  EXPECT (ok);
  free (v);
  TEARDOWN;
}

static void
test_s2_literal_int (void)
{
  SETUP;
  const int vals[] = { 0, 1, -1, 42, 255, 65536, INT_MAX, INT_MIN, -INT_MAX };
  for (size_t i = 0; i < sizeof vals / sizeof vals[0]; i++)
    {
      BEGINF ("int literal %d", vals[i]);
      ast_expr_t *e = ast_int_lit (&ast, vals[i]);
      CHECK (e != NULL);
      EXPECT_INT (e->kind, AST_EXPR_INT);
      EXPECT_INT (e->type, VAL_INT);
      EXPECT_INT (e->as.int_val, vals[i]);
      EXPECT (e->next == NULL);
    }
  TEARDOWN;
}

static void
test_s2_literal_double (void)
{
  SETUP;
  const double vals[] = { 0.0, 1.5, -2.25, 3.14159, 1e300, 1e-300, 1e10, 0.1 };
  for (size_t i = 0; i < sizeof vals / sizeof vals[0]; i++)
    {
      BEGINF ("double literal %g", vals[i]);
      ast_expr_t *e = ast_double_lit (&ast, vals[i]);
      CHECK (e != NULL);
      EXPECT_INT (e->kind, AST_EXPR_DOUBLE);
      EXPECT_INT (e->type, VAL_DOUBLE);
      EXPECT_DBL (e->as.double_val, vals[i]);
      EXPECT (e->next == NULL);
    }
  TEARDOWN;
}

static void
test_s2_literal_string (void)
{
  SETUP;
  const char *vals[] = { "",
                         "a",
                         "abc",
                         "line1\nline2",
                         "tab\there",
                         "quote\"inside",
                         "back\\slash",
                         "  leading and trailing  ",
                         "hash # and // and /* */",
                         "dollar $x ${y}" };
  for (size_t i = 0; i < sizeof vals / sizeof vals[0]; i++)
    {
      BEGINF ("string literal #%zu", i);
      ast_expr_t *e = ast_string_lit (&ast, vals[i]);
      CHECK (e != NULL);
      EXPECT_INT (e->kind, AST_EXPR_STRING);
      EXPECT_INT (e->type, VAL_STRING);
      EXPECT_STR (e->as.str_val, vals[i]);
      EXPECT (e->as.str_val != vals[i]);
      EXPECT (e->next == NULL);
    }

  t_begin ("literal is a copy of its source buffer");
  char buf[] = "orig";
  ast_expr_t *e = ast_string_lit (&ast, buf);
  CHECK (e != NULL);
  buf[0] = 'X';
  EXPECT_STR (e->as.str_val, "orig");

  t_begin ("5000 character literal");
  char *big = malloc (5001);
  CHECK (big != NULL);
  memset (big, 'x', 5000);
  big[5000] = '\0';
  ast_expr_t *b = ast_string_lit (&ast, big);
  CHECK (b != NULL);
  EXPECT_INT (strlen (b->as.str_val), 5000);
  free (big);
  TEARDOWN;
}

static void
test_s2_literal_unit_and_bool (void)
{
  SETUP;

  t_begin ("unit literal");
  ast_expr_t *u = ast_unit_lit (&ast);
  CHECK (u != NULL);
  EXPECT_INT (u->kind, AST_EXPR_UNIT);
  EXPECT_INT (u->type, VAL_UNIT);
  EXPECT (u->next == NULL);

  t_begin ("true literal");
  ast_expr_t *t = ast_bool_lit (&ast, true);
  CHECK (t != NULL);
  EXPECT_INT (t->kind, AST_EXPR_BOOL);
  EXPECT_INT (t->type, VAL_BOOLEAN);
  EXPECT (t->as.bool_val);

  t_begin ("false literal");
  ast_expr_t *f = ast_bool_lit (&ast, false);
  CHECK (f != NULL);
  EXPECT_INT (f->kind, AST_EXPR_BOOL);
  EXPECT_INT (f->type, VAL_BOOLEAN);
  EXPECT (!f->as.bool_val);

  t_begin ("two unit literals are two nodes");
  EXPECT (ast_unit_lit (&ast) != u);
  TEARDOWN;
}
#endif /* AST_STAGE >= 2 */

/* ------------------------------------------------------------ */
/* ===== STAGE 3: variables + operators + expr list ===== */
#if AST_STAGE >= 3

static void
test_s3_ownership_tracking (void)
{
  SETUP;
  EXPECT_ALLOCS ("a variable is the node plus its name copy", ast_var (&ast, "x"), 2);
  EXPECT_ALLOCS ("a unary operation is one allocation", ast_unary (&ast, AST_UN_NEG, NULL), 1);
  EXPECT_ALLOCS ("a binary operation is one allocation", ast_binary (&ast, AST_BIN_ADD, NULL, NULL), 1);
  TEARDOWN;
}

static void
test_s3_semantic_slots (void)
{
  SETUP;

  t_begin ("expression type can be filled in later");
  ast_expr_t *e = id (&ast, "x");
  CHECK (e != NULL);
  e->type = VAL_DOUBLE;
  EXPECT_INT (e->type, VAL_DOUBLE);

  t_begin ("var id slot");
  e->as.var.var_id = 7;
  EXPECT_INT (e->as.var.var_id, 7);
  t_begin ("int2float flag starts off");
  EXPECT (!e->int2float);

  t_begin ("unary and binary nodes start without a type");
  ast_expr_t *u = ast_unary (&ast, AST_UN_NEG, num (&ast, 1));
  ast_expr_t *b = ast_binary (&ast, AST_BIN_ADD, num (&ast, 1), num (&ast, 2));
  CHECK (u != NULL && b != NULL);
  EXPECT_INT (u->type, UNKNOWN);
  EXPECT_INT (b->type, UNKNOWN);
  TEARDOWN;
}

static void
test_s3_var_expr (void)
{
  SETUP;
  const char *names[] = { "x", "_tmp", "veryLongIdentifier_123", "A", "_" };
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    {
      BEGINF ("var %s", names[i]);
      ast_expr_t *e = id (&ast, names[i]);
      CHECK (e != NULL);
      EXPECT_INT (e->kind, AST_EXPR_VAR);
      EXPECT_STR (e->as.var.name, names[i]);
      EXPECT (e->as.var.name != names[i]);
      EXPECT_INT (e->type, UNKNOWN);
      EXPECT_INT (e->as.var.var_id, -1);
      EXPECT (e->next == NULL);
    }

  t_begin ("name is copied");
  char buf[] = "abc";
  ast_expr_t *e = id (&ast, buf);
  CHECK (e != NULL);
  buf[0] = 'Z';
  EXPECT_STR (e->as.var.name, "abc");
  TEARDOWN;
}

static void
test_s3_unary_expr (void)
{
  SETUP;
  const ast_unop_t ops[] = { AST_UN_NEG, AST_UN_PLUS, AST_UN_NOT };
  for (size_t i = 0; i < 3; i++)
    {
      BEGINF ("unary op #%d", (int)ops[i]);
      ast_expr_t *operand = num (&ast, 5);
      ast_expr_t *e = ast_unary (&ast, ops[i], operand);
      CHECK (e != NULL);
      EXPECT_INT (e->kind, AST_EXPR_UNARY);
      EXPECT_INT (e->as.unary.op, ops[i]);
      EXPECT (e->as.unary.operand == operand);
      EXPECT_INT (e->type, UNKNOWN);
      EXPECT (e->next == NULL);
    }

  t_begin ("nested unary: -(-5)");
  ast_expr_t *inner = ast_unary (&ast, AST_UN_NEG, num (&ast, 5));
  ast_expr_t *outer = ast_unary (&ast, AST_UN_NEG, inner);
  CHECK (inner != NULL && outer != NULL);
  EXPECT (outer->as.unary.operand == inner);
  EXPECT_INT (inner->as.unary.operand->as.int_val, 5);

  t_begin ("!(a < b)");
  ast_expr_t *cmp = ast_binary (&ast, AST_BIN_LT, id (&ast, "a"), id (&ast, "b"));
  ast_expr_t *neg = ast_unary (&ast, AST_UN_NOT, cmp);
  CHECK (neg != NULL);
  EXPECT_INT (neg->as.unary.operand->kind, AST_EXPR_BINARY);
  TEARDOWN;
}

static void
test_s3_binary_expr (void)
{
  SETUP;
  for (size_t i = 0; i < ALL_BINOPS_CNT; i++)
    {
      BEGINF ("binary op #%d", (int)ALL_BINOPS[i]);
      ast_expr_t *l = num (&ast, 1);
      ast_expr_t *r = num (&ast, 2);
      ast_expr_t *e = ast_binary (&ast, ALL_BINOPS[i], l, r);
      CHECK (e != NULL);
      EXPECT_INT (e->kind, AST_EXPR_BINARY);
      EXPECT_INT (e->as.binary.op, ALL_BINOPS[i]);
      EXPECT (e->as.binary.lhs == l);
      EXPECT (e->as.binary.rhs == r);
      EXPECT_INT (e->type, UNKNOWN);
      EXPECT (e->next == NULL);
    }

  t_begin ("operand order is kept: 1 - 2");
  ast_expr_t *s = ast_binary (&ast, AST_BIN_SUB, num (&ast, 1), num (&ast, 2));
  CHECK (s != NULL);
  EXPECT_INT (s->as.binary.lhs->as.int_val, 1);
  EXPECT_INT (s->as.binary.rhs->as.int_val, 2);

  t_begin ("(1 + 2) * 3");
  ast_expr_t *sum = ast_binary (&ast, AST_BIN_ADD, num (&ast, 1), num (&ast, 2));
  ast_expr_t *prod = ast_binary (&ast, AST_BIN_MUL, sum, num (&ast, 3));
  CHECK (prod != NULL);
  EXPECT_INT (prod->as.binary.op, AST_BIN_MUL);
  EXPECT (prod->as.binary.lhs == sum);
  EXPECT_INT (sum->as.binary.op, AST_BIN_ADD);
  EXPECT_INT (prod->as.binary.rhs->as.int_val, 3);

  t_begin ("1 + 2 * 3 (precedence is the parser's job, shape is kept)");
  ast_expr_t *m = ast_binary (&ast, AST_BIN_MUL, num (&ast, 2), num (&ast, 3));
  ast_expr_t *p = ast_binary (&ast, AST_BIN_ADD, num (&ast, 1), m);
  CHECK (p != NULL);
  EXPECT (p->as.binary.rhs == m);

  t_begin ("left-associative chain of 1000 subtractions");
  ast_expr_t *chain = num (&ast, 0);
  for (int i = 1; i <= 1000; i++)
    chain = ast_binary (&ast, AST_BIN_SUB, chain, num (&ast, i));
  CHECK (chain != NULL);
  int depth = 0;
  const ast_expr_t *cur = chain;
  while (cur->kind == AST_EXPR_BINARY)
    {
      depth++;
      cur = cur->as.binary.lhs;
    }
  EXPECT_INT (depth, 1000);
  EXPECT_INT (cur->as.int_val, 0);

  t_begin ("a && b || c with comparison operands");
  ast_expr_t *lt = ast_binary (&ast, AST_BIN_LT, id (&ast, "a"), num (&ast, 1));
  ast_expr_t *gt = ast_binary (&ast, AST_BIN_GT, id (&ast, "b"), num (&ast, 2));
  ast_expr_t *an = ast_binary (&ast, AST_BIN_AND, lt, gt);
  ast_expr_t *orr = ast_binary (&ast, AST_BIN_OR, an, id (&ast, "c"));
  CHECK (orr != NULL);
  EXPECT (orr->as.binary.lhs == an);
  EXPECT (an->as.binary.rhs == gt);
  TEARDOWN;
}

static void
test_s3_expr_list (void)
{
  SETUP;
  ast_expr_list_t l = { NULL, NULL, 0 };

  t_begin ("fresh list is empty");
  EXPECT (l.first == NULL);
  EXPECT (l.last == NULL);
  EXPECT_INT (l.cnt, 0);

  t_begin ("one element: first == last");
  ast_expr_t *a = num (&ast, 1);
  CHECK (a != NULL);
  ast_expr_list_append (&l, a);
  EXPECT (l.first == a);
  EXPECT (l.last == a);
  EXPECT_INT (l.cnt, 1);
  EXPECT (a->next == NULL);

  t_begin ("second element goes to the end");
  ast_expr_t *b = num (&ast, 2);
  CHECK (b != NULL);
  ast_expr_list_append (&l, b);
  EXPECT (l.first == a);
  EXPECT (l.last == b);
  EXPECT (a->next == b);
  EXPECT (b->next == NULL);
  EXPECT_INT (l.cnt, 2);

  t_begin ("stale next pointer of the appended node is cleared");
  ast_expr_t *c = num (&ast, 3);
  CHECK (c != NULL);
  c->next = a;
  ast_expr_list_append (&l, c);
  EXPECT (c->next == NULL);
  EXPECT_INT (n_exprs (l.first), 3);

  t_begin ("order of 50 elements");
  ast_expr_list_t big = { NULL, NULL, 0 };
  for (int i = 0; i < 50; i++)
    ast_expr_list_append (&big, num (&ast, i));
  EXPECT_INT (big.cnt, 50);
  int ok = 1, i = 0;
  for (const ast_expr_t *e = big.first; e != NULL; e = e->next, i++)
    if (e->as.int_val != i)
      ok = 0;
  EXPECT (ok);
  EXPECT_INT (big.last->as.int_val, 49);

  t_begin ("two lists are independent");
  ast_expr_list_t l2 = { NULL, NULL, 0 };
  ast_expr_list_append (&l2, num (&ast, 99));
  EXPECT_INT (l2.cnt, 1);
  EXPECT_INT (l.cnt, 3);
  EXPECT_INT (n_exprs (l.first), 3);
  TEARDOWN;
}
#endif /* AST_STAGE >= 3 */

/* ------------------------------------------------------------ */
/* ===== STAGE 4: argument lists, calls, members ===== */
#if AST_STAGE >= 4

static void
test_s4_ownership_tracking (void)
{
  SETUP;
  EXPECT_ALLOCS ("an argument list is one allocation", ast_arglist_new (&ast), 1);
  EXPECT_ALLOCS ("a call is the node plus its name copy", ast_call (&ast, "f", NULL), 2);
  EXPECT_ALLOCS ("a member access is the node plus its name copy",
                 ast_member (&ast, NULL, "m", NULL), 2);
  TEARDOWN;
}

static void
test_s4_arglist_new (void)
{
  SETUP;
  t_begin ("new argument list is zeroed");
  ast_arglist_t *al = ast_arglist_new (&ast);
  CHECK (al != NULL);
  EXPECT (al->args.first == NULL);
  EXPECT (al->args.last == NULL);
  EXPECT_INT (al->args.cnt, 0);
  EXPECT (al->next == NULL);
  TEARDOWN;
}

static void
test_s4_semantic_slots (void)
{
  SETUP;

  t_begin ("call keeps only the name (no symtable pointer)");
  ast_expr_t *c = ast_call (&ast, "f", NULL);
  CHECK (c != NULL);
  EXPECT_STR (c->as.call.name, "f");

  t_begin ("member keeps only the name (no symtable pointer)");
  ast_expr_t *m = ast_member (&ast, id (&ast, "x"), "y", NULL);
  CHECK (m != NULL);
  EXPECT_STR (m->as.member.name, "y");
  TEARDOWN;
}

static void
test_s4_arglists_chain (void)
{
  SETUP;

  t_begin ("new argument list is empty and unlinked");
  ast_arglist_t *a = ast_arglist_new (&ast);
  CHECK (a != NULL);
  EXPECT_INT (a->args.cnt, 0);
  EXPECT (a->next == NULL);

  t_begin ("append to an empty chain sets the head");
  ast_arglist_t *head = NULL;
  ast_arglists_append (&head, a);
  EXPECT (head == a);

  t_begin ("append second");
  ast_arglist_t *b = ast_arglist_new (&ast);
  ast_arglists_append (&head, b);
  EXPECT (head == a);
  EXPECT (a->next == b);
  EXPECT (b->next == NULL);

  t_begin ("append third keeps order");
  ast_arglist_t *c = ast_arglist_new (&ast);
  ast_arglists_append (&head, c);
  EXPECT (head == a);
  EXPECT (a->next == b);
  EXPECT (b->next == c);
  EXPECT_INT (n_arglists (head), 3);

  t_begin ("20 lists");
  ast_arglist_t *h = NULL;
  ast_arglist_t *items[20];
  for (int i = 0; i < 20; i++)
    {
      items[i] = ast_arglist_new (&ast);
      ast_arglists_append (&h, items[i]);
    }
  int ok = 1;
  const ast_arglist_t *cur = h;
  for (int i = 0; i < 20; i++, cur = cur->next)
    if (cur != items[i])
      ok = 0;
  EXPECT (ok);
  EXPECT_INT (n_arglists (h), 20);
  TEARDOWN;
}

static void
test_s4_call_expr (void)
{
  SETUP;

  t_begin ("call without parentheses (PARAMLISTS): arglists == NULL");
  ast_expr_t *c0 = ast_call (&ast, "answer", NULL);
  CHECK (c0 != NULL);
  EXPECT_INT (c0->kind, AST_EXPR_CALL);
  EXPECT_STR (c0->as.call.name, "answer");
  EXPECT (c0->as.call.arglists == NULL);
  EXPECT_INT (c0->type, UNKNOWN);
    EXPECT (c0->next == NULL);

  t_begin ("call with an empty list: f()");
  ast_arglist_t *empty = ast_arglist_new (&ast);
  ast_expr_t *c1 = ast_call (&ast, "f", empty);
  CHECK (c1 != NULL);
  CHECK (c1->as.call.arglists == empty);
  EXPECT_INT (c1->as.call.arglists->args.cnt, 0);
  EXPECT (c1->as.call.arglists->args.first == NULL);
  EXPECT (c1->as.call.arglists->next == NULL);

  t_begin ("one list, three arguments in order");
  ast_expr_t *c3 = ast_call (&ast, "g", args (&ast, 3, num (&ast, 10), num (&ast, 20), num (&ast, 30)));
  CHECK (c3 != NULL);
  const ast_arglist_t *l = c3->as.call.arglists;
  CHECK (l != NULL);
  EXPECT_INT (l->args.cnt, 3);
  EXPECT_INT (l->args.first->as.int_val, 10);
  EXPECT_INT (l->args.first->next->as.int_val, 20);
  EXPECT_INT (l->args.last->as.int_val, 30);
  EXPECT (l->next == NULL);

  t_begin ("several lists: f(1)(2, 3)()");
  ast_arglist_t *chain = NULL;
  ast_arglists_append (&chain, args (&ast, 1, num (&ast, 1)));
  ast_arglists_append (&chain, args (&ast, 2, num (&ast, 2), num (&ast, 3)));
  ast_arglists_append (&chain, args (&ast, 0));
  ast_expr_t *cm = ast_call (&ast, "f", chain);
  CHECK (cm != NULL);
  EXPECT_INT (n_arglists (cm->as.call.arglists), 3);
  EXPECT_INT (cm->as.call.arglists->args.cnt, 1);
  EXPECT_INT (cm->as.call.arglists->next->args.cnt, 2);
  EXPECT_INT (cm->as.call.arglists->next->next->args.cnt, 0);
  EXPECT_INT (cm->as.call.arglists->next->args.last->as.int_val, 3);

  t_begin ("nested call as an argument: f(g(x))");
  ast_expr_t *inner = ast_call (&ast, "g", args (&ast, 1, id (&ast, "x")));
  ast_expr_t *outer = ast_call (&ast, "f", args (&ast, 1, inner));
  CHECK (outer != NULL);
  EXPECT (outer->as.call.arglists->args.first == inner);
  EXPECT_INT (inner->kind, AST_EXPR_CALL);

  t_begin ("expression arguments: f(a + 1, b * 2)");
  ast_expr_t *a1 = ast_binary (&ast, AST_BIN_ADD, id (&ast, "a"), num (&ast, 1));
  ast_expr_t *b2 = ast_binary (&ast, AST_BIN_MUL, id (&ast, "b"), num (&ast, 2));
  ast_expr_t *ce = ast_call (&ast, "f", args (&ast, 2, a1, b2));
  CHECK (ce != NULL);
  EXPECT (ce->as.call.arglists->args.first == a1);
  EXPECT (ce->as.call.arglists->args.last == b2);

  t_begin ("name is copied");
  char buf[] = "foo";
  ast_expr_t *cn = ast_call (&ast, buf, NULL);
  CHECK (cn != NULL);
  buf[0] = 'X';
  EXPECT_STR (cn->as.call.name, "foo");

  t_begin ("an argument expression is not linked to anything else");
  ast_expr_t *solo = num (&ast, 5);
  ast_expr_t *c = ast_call (&ast, "p", args (&ast, 1, solo));
  CHECK (c != NULL);
  EXPECT (solo->next == NULL);
  TEARDOWN;
}

static void
test_s4_member_expr (void)
{
  SETUP;

  t_begin ("s.length - no parentheses");
  ast_expr_t *recv = id (&ast, "s");
  ast_expr_t *m = ast_member (&ast, recv, "length", NULL);
  CHECK (m != NULL);
  EXPECT_INT (m->kind, AST_EXPR_MEMBER);
  EXPECT (m->as.member.receiver == recv);
  EXPECT_STR (m->as.member.name, "length");
  EXPECT (m->as.member.arglists == NULL);
  EXPECT_INT (m->type, UNKNOWN);
    EXPECT (m->next == NULL);

  t_begin ("x.foo() - empty argument list is not the same as none");
  ast_expr_t *m2 = ast_member (&ast, id (&ast, "x"), "foo", ast_arglist_new (&ast));
  CHECK (m2 != NULL);
  CHECK (m2->as.member.arglists != NULL);
  EXPECT_INT (m2->as.member.arglists->args.cnt, 0);

  t_begin ("x.plus(12)");
  ast_expr_t *m3 = ast_member (&ast, id (&ast, "x"), "plus", args (&ast, 1, num (&ast, 12)));
  CHECK (m3 != NULL);
  EXPECT_INT (m3->as.member.arglists->args.first->as.int_val, 12);

  t_begin ("chain number.floor.toInt");
  ast_expr_t *fl = ast_member (&ast, id (&ast, "number"), "floor", NULL);
  ast_expr_t *ti = ast_member (&ast, fl, "toInt", NULL);
  CHECK (ti != NULL);
  EXPECT_STR (ti->as.member.name, "toInt");
  EXPECT (ti->as.member.receiver == fl);
  EXPECT_STR (fl->as.member.name, "floor");
  EXPECT_INT (fl->as.member.receiver->kind, AST_EXPR_VAR);

  t_begin ("member of a call: readInt().toString");
  ast_expr_t *call = ast_call (&ast, "readInt", ast_arglist_new (&ast));
  ast_expr_t *ts = ast_member (&ast, call, "toString", NULL);
  CHECK (ts != NULL);
  EXPECT_INT (ts->as.member.receiver->kind, AST_EXPR_CALL);

  t_begin ("member of a literal: \"abc\".length");
  ast_expr_t *sl = ast_member (&ast, ast_string_lit (&ast, "abc"), "length", NULL);
  CHECK (sl != NULL);
  EXPECT_INT (sl->as.member.receiver->kind, AST_EXPR_STRING);

  t_begin ("member of a parenthesised expression: (a + b).toString");
  ast_expr_t *sum = ast_binary (&ast, AST_BIN_ADD, id (&ast, "a"), id (&ast, "b"));
  ast_expr_t *ms = ast_member (&ast, sum, "toString", NULL);
  CHECK (ms != NULL);
  EXPECT (ms->as.member.receiver == sum);

  t_begin ("several argument lists: x.add(1)(2)");
  ast_arglist_t *chain = NULL;
  ast_arglists_append (&chain, args (&ast, 1, num (&ast, 1)));
  ast_arglists_append (&chain, args (&ast, 1, num (&ast, 2)));
  ast_expr_t *mm = ast_member (&ast, id (&ast, "x"), "add", chain);
  CHECK (mm != NULL);
  EXPECT_INT (n_arglists (mm->as.member.arglists), 2);

  t_begin ("name is copied");
  char buf[] = "length";
  ast_expr_t *mn = ast_member (&ast, id (&ast, "s"), buf, NULL);
  CHECK (mn != NULL);
  buf[0] = 'X';
  EXPECT_STR (mn->as.member.name, "length");

  t_begin ("member as a call argument: f(s.length)");
  ast_expr_t *arg = ast_member (&ast, id (&ast, "s"), "length", NULL);
  ast_expr_t *c = ast_call (&ast, "f", args (&ast, 1, arg));
  CHECK (c != NULL);
  EXPECT (c->as.call.arglists->args.first == arg);
  TEARDOWN;
}
#endif /* AST_STAGE >= 4 */

/* ------------------------------------------------------------ */
/* ===== STAGE 5: blocks + statements ===== */
#if AST_STAGE >= 5

static void
test_s5_ownership_tracking (void)
{
  SETUP;
  EXPECT_ALLOCS ("a block is one allocation", ast_block_new (&ast), 1);
  EXPECT_ALLOCS ("an expression statement is one allocation", ast_expr_stmt (&ast, NULL), 1);
  EXPECT_ALLOCS ("a return is one allocation", ast_return (&ast, NULL), 1);
  EXPECT_ALLOCS ("a while loop is one allocation", ast_while (&ast, NULL, NULL), 1);
  EXPECT_ALLOCS ("a declaration is the node plus its name copy",
                 ast_var_decl (&ast, "x", false, UNKNOWN, NULL), 2);
  EXPECT_ALLOCS ("an assignment is the node plus its name copy", ast_assign (&ast, "x", NULL), 2);
  EXPECT_ALLOCS ("a for loop is the node plus its variable name",
                 ast_for (&ast, "i", NULL, NULL, true, NULL, NULL), 2);
  TEARDOWN;
}

static void
test_s5_new_nodes (void)
{
  SETUP;

  t_begin ("new block is zeroed");
  ast_block_t *b = ast_block_new (&ast);
  CHECK (b != NULL);
  EXPECT (b->first == NULL);
  EXPECT (b->last == NULL);

  for (int len = 1; len <= 9; len++)
    {
      BEGINF ("block and statement are 8-byte aligned after a string of %d chars", len);
      char s[32];
      memset (s, 'q', (size_t)len);
      s[len] = '\0';
      CHECK (ast_strdup (&ast, s) != NULL);
      ast_block_t *bb = ast_block_new (&ast);
      ast_stmt_t *st = ast_return (&ast, NULL);
      CHECK (bb != NULL && st != NULL);
      EXPECT_INT ((uintptr_t)bb % 8, 0);
      EXPECT_INT ((uintptr_t)st % 8, 0);
    }
  TEARDOWN;
}

static void
test_s5_semantic_slots (void)
{
  SETUP;

  t_begin ("declaration var_id slot");
  ast_stmt_t *d = ast_var_decl (&ast, "v", false, UNKNOWN, num (&ast, 1));
  CHECK (d != NULL);
  EXPECT_INT (d->as.decl.var_id, -1);
  d->as.decl.var_id = 3;
  EXPECT_INT (d->as.decl.var_id, 3);

  t_begin ("assignment var_id slot");
  ast_stmt_t *a = ast_assign (&ast, "v", num (&ast, 1));
  CHECK (a != NULL);
  a->as.assign.var_id = 4;
  EXPECT_INT (a->as.assign.var_id, 4);

  t_begin ("for-loop variable var_id slot");
  ast_stmt_t *f = ast_for (&ast, "i", num (&ast, 0), num (&ast, 1), true, NULL, blk_expr (&ast, num (&ast, 0)));
  CHECK (f != NULL);
  f->as.for_loop.var_id = 5;
  EXPECT_INT (f->as.for_loop.var_id, 5);
  TEARDOWN;
}

static void
test_s5_block (void)
{
  SETUP;

  t_begin ("new block is empty");
  ast_block_t *b = ast_block_new (&ast);
  CHECK (b != NULL);
  EXPECT (b->first == NULL);
  EXPECT (b->last == NULL);
  EXPECT_INT (n_stmts (b), 0);

  t_begin ("one statement: first == last");
  ast_stmt_t *s1 = ast_expr_stmt (&ast, num (&ast, 1));
  ast_block_append (b, s1);
  EXPECT (b->first == s1);
  EXPECT (b->last == s1);
  EXPECT (s1->next == NULL);

  t_begin ("second statement");
  ast_stmt_t *s2 = ast_expr_stmt (&ast, num (&ast, 2));
  ast_block_append (b, s2);
  EXPECT (b->first == s1);
  EXPECT (b->last == s2);
  EXPECT (s1->next == s2);
  EXPECT (s2->next == NULL);

  t_begin ("stale next pointer is cleared");
  ast_stmt_t *s3 = ast_return (&ast, NULL);
  s3->next = s1;
  ast_block_append (b, s3);
  EXPECT (s3->next == NULL);
  EXPECT_INT (n_stmts (b), 3);

  t_begin ("100 statements keep their order");
  ast_block_t *big = ast_block_new (&ast);
  for (int i = 0; i < 100; i++)
    ast_block_append (big, ast_expr_stmt (&ast, num (&ast, i)));
  int ok = 1, i = 0;
  for (const ast_stmt_t *s = big->first; s != NULL; s = s->next, i++)
    if (s->as.expr->as.int_val != i)
      ok = 0;
  EXPECT (ok);
  EXPECT_INT (i, 100);
  EXPECT_INT (big->last->as.expr->as.int_val, 99);

  t_begin ("two blocks are independent");
  ast_block_t *other = ast_block_new (&ast);
  ast_block_append (other, ast_return (&ast, NULL));
  EXPECT_INT (n_stmts (other), 1);
  EXPECT_INT (n_stmts (b), 3);

  t_begin ("blocks can hold every statement kind");
  ast_block_t *mix = ast_block_new (&ast);
  ast_block_append (mix, ast_var_decl (&ast, "x", false, UNKNOWN, num (&ast, 1)));
  ast_block_append (mix, ast_assign (&ast, "x", num (&ast, 2)));
  ast_block_append (mix, ast_while (&ast, ast_bool_lit (&ast, true), ast_block_new (&ast)));
  ast_block_append (mix, ast_for (&ast, "i", num (&ast, 0), num (&ast, 1), true, NULL, ast_block_new (&ast)));
  ast_block_append (mix, ast_return (&ast, num (&ast, 3)));
  ast_block_append (mix, ast_expr_stmt (&ast, num (&ast, 4)));
  const ast_stmt_kind_t kinds[] = { AST_STMT_DECL,   AST_STMT_ASSIGN,
                                    AST_STMT_WHILE,  AST_STMT_FOR,
                                    AST_STMT_RETURN, AST_STMT_EXPR };
  const ast_stmt_t *s = mix->first;
  for (size_t k = 0; k < 6; k++, s = s ? s->next : NULL)
    {
      BEGINF ("mixed block, statement #%zu", k);
      CHECK (s != NULL);
      EXPECT_INT (s->kind, kinds[k]);
    }
  TEARDOWN;
}

static void
test_s5_stmt_decl (void)
{
  SETUP;

  t_begin ("val x = 5");
  ast_expr_t *init = num (&ast, 5);
  ast_stmt_t *s = ast_var_decl (&ast, "x", false, UNKNOWN, init);
  CHECK (s != NULL);
  EXPECT_INT (s->kind, AST_STMT_DECL);
  EXPECT_STR (s->as.decl.name, "x");
  EXPECT (!s->as.decl.is_var);
  EXPECT_INT (s->as.decl.type, UNKNOWN);
  EXPECT (s->as.decl.init == init);
  EXPECT_INT (s->as.decl.var_id, -1);
  EXPECT (s->next == NULL);

  t_begin ("var y = 1");
  ast_stmt_t *v = ast_var_decl (&ast, "y", true, UNKNOWN, num (&ast, 1));
  CHECK (v != NULL);
  EXPECT (v->as.decl.is_var);

  for (size_t i = 0; i < ALL_TYPES_CNT; i++)
    {
      BEGINF ("declared type #%d is stored", (int)ALL_TYPES[i]);
      ast_stmt_t *t = ast_var_decl (&ast, "t", true, ALL_TYPES[i], num (&ast, 0));
      CHECK (t != NULL);
      EXPECT_INT (t->as.decl.type, ALL_TYPES[i]);
    }

  t_begin ("name is copied");
  char buf[] = "name";
  ast_stmt_t *n = ast_var_decl (&ast, buf, false, UNKNOWN, num (&ast, 0));
  CHECK (n != NULL);
  buf[0] = 'X';
  EXPECT_STR (n->as.decl.name, "name");

  t_begin ("initialiser is a call: val n = readInt()");
  ast_stmt_t *c = ast_var_decl (&ast, "n", false, UNKNOWN, ast_call (&ast, "readInt", ast_arglist_new (&ast)));
  CHECK (c != NULL);
  EXPECT_INT (c->as.decl.init->kind, AST_EXPR_CALL);
  TEARDOWN;
}

static void
test_s5_stmt_assign (void)
{
  SETUP;

  t_begin ("x = 5");
  ast_expr_t *val = num (&ast, 5);
  ast_stmt_t *s = ast_assign (&ast, "x", val);
  CHECK (s != NULL);
  EXPECT_INT (s->kind, AST_STMT_ASSIGN);
  EXPECT_STR (s->as.assign.name, "x");
  EXPECT (s->as.assign.value == val);
  EXPECT_INT (s->as.assign.var_id, -1);
  EXPECT (s->next == NULL);

  t_begin ("i = i - 1");
  ast_expr_t *sub = ast_binary (&ast, AST_BIN_SUB, id (&ast, "i"), num (&ast, 1));
  ast_stmt_t *d = ast_assign (&ast, "i", sub);
  CHECK (d != NULL);
  EXPECT (d->as.assign.value == sub);

  t_begin ("name is copied");
  char buf[] = "abc";
  ast_stmt_t *n = ast_assign (&ast, buf, num (&ast, 1));
  CHECK (n != NULL);
  buf[0] = 'Z';
  EXPECT_STR (n->as.assign.name, "abc");
  TEARDOWN;
}

static void
test_s5_stmt_while (void)
{
  SETUP;

  t_begin ("while i > 1 do ...");
  ast_expr_t *cond = ast_binary (&ast, AST_BIN_GT, id (&ast, "i"), num (&ast, 1));
  ast_block_t *body = blk1 (&ast, ast_assign (&ast, "i", num (&ast, 0)));
  ast_stmt_t *s = ast_while (&ast, cond, body);
  CHECK (s != NULL);
  EXPECT_INT (s->kind, AST_STMT_WHILE);
  EXPECT (s->as.while_loop.cond == cond);
  EXPECT (s->as.while_loop.body == body);
  EXPECT (s->next == NULL);

  t_begin ("while with a boolean variable condition");
  ast_stmt_t *b = ast_while (&ast, id (&ast, "running"), blk_expr (&ast, num (&ast, 0)));
  CHECK (b != NULL);
  EXPECT_INT (b->as.while_loop.cond->kind, AST_EXPR_VAR);

  t_begin ("nested while");
  ast_stmt_t *in = ast_while (&ast, id (&ast, "b"), blk_expr (&ast, num (&ast, 0)));
  ast_stmt_t *out = ast_while (&ast, id (&ast, "a"), blk1 (&ast, in));
  CHECK (out != NULL);
  EXPECT (out->as.while_loop.body->first == in);
  EXPECT_INT (in->kind, AST_STMT_WHILE);
  TEARDOWN;
}

static void
test_s5_stmt_for (void)
{
  SETUP;

  t_begin ("for i <- 1 to 10: inclusive, no step, no guards");
  ast_expr_t *from = num (&ast, 1), *to = num (&ast, 10);
  ast_block_t *body = blk_expr (&ast, num (&ast, 0));
  ast_stmt_t *s = ast_for (&ast, "i", from, to, true, NULL, body);
  CHECK (s != NULL);
  EXPECT_INT (s->kind, AST_STMT_FOR);
  EXPECT_STR (s->as.for_loop.var, "i");
  EXPECT (s->as.for_loop.from == from);
  EXPECT (s->as.for_loop.to == to);
  EXPECT (s->as.for_loop.inclusive);
  EXPECT (s->as.for_loop.step == NULL);
  EXPECT_INT (s->as.for_loop.guards.cnt, 0);
  EXPECT (s->as.for_loop.guards.first == NULL);
  EXPECT (s->as.for_loop.body == body);
  EXPECT_INT (s->as.for_loop.var_id, -1);
  EXPECT (s->next == NULL);

  t_begin ("for i <- 0 until limit: not inclusive");
  ast_stmt_t *u = ast_for (&ast, "i", num (&ast, 0), id (&ast, "limit"), false, NULL, blk_expr (&ast, num (&ast, 0)));
  CHECK (u != NULL);
  EXPECT (!u->as.for_loop.inclusive);
  EXPECT_INT (u->as.for_loop.to->kind, AST_EXPR_VAR);

  t_begin ("for i <- 1 to 10 by 2: step is stored");
  ast_expr_t *step = num (&ast, 2);
  ast_stmt_t *b = ast_for (&ast, "i", num (&ast, 1), num (&ast, 10), true, step, blk_expr (&ast, num (&ast, 0)));
  CHECK (b != NULL);
  EXPECT (b->as.for_loop.step == step);

  t_begin ("negative step: by -2");
  ast_expr_t *neg = ast_unary (&ast, AST_UN_NEG, num (&ast, 2));
  ast_stmt_t *n = ast_for (&ast, "i", num (&ast, 10), num (&ast, 1), true, neg, blk_expr (&ast, num (&ast, 0)));
  CHECK (n != NULL);
  EXPECT_INT (n->as.for_loop.step->kind, AST_EXPR_UNARY);

  t_begin ("three guards keep their order");
  ast_stmt_t *g = ast_for (&ast, "i", num (&ast, 0), num (&ast, 100), false, NULL, blk_expr (&ast, num (&ast, 0)));
  CHECK (g != NULL);
  for (int k = 1; k <= 3; k++)
    ast_expr_list_append (&g->as.for_loop.guards, ast_binary (&ast, AST_BIN_NEQ, id (&ast, "i"), num (&ast, k)));
  EXPECT_INT (g->as.for_loop.guards.cnt, 3);
  int ok = 1, k = 1;
  for (const ast_expr_t *e = g->as.for_loop.guards.first; e != NULL; e = e->next, k++)
    if (e->as.binary.rhs->as.int_val != k)
      ok = 0;
  EXPECT (ok);
  EXPECT_INT (g->as.for_loop.guards.last->as.binary.rhs->as.int_val, 3);

  t_begin ("guards of two loops are independent");
  EXPECT_INT (s->as.for_loop.guards.cnt, 0);
  EXPECT_INT (u->as.for_loop.guards.cnt, 0);

  t_begin ("expression bounds: for i <- a + 1 to f(n)");
  ast_expr_t *lo = ast_binary (&ast, AST_BIN_ADD, id (&ast, "a"), num (&ast, 1));
  ast_expr_t *hi = ast_call (&ast, "f", args (&ast, 1, id (&ast, "n")));
  ast_stmt_t *x = ast_for (&ast, "i", lo, hi, true, NULL, blk_expr (&ast, num (&ast, 0)));
  CHECK (x != NULL);
  EXPECT (x->as.for_loop.from == lo);
  EXPECT (x->as.for_loop.to == hi);

  t_begin ("loop variable name is copied");
  char buf[] = "idx";
  ast_stmt_t *c = ast_for (&ast, buf, num (&ast, 0), num (&ast, 1), true, NULL, blk_expr (&ast, num (&ast, 0)));
  CHECK (c != NULL);
  buf[0] = 'X';
  EXPECT_STR (c->as.for_loop.var, "idx");

  t_begin ("multi-statement body");
  ast_block_t *mb = ast_block_new (&ast);
  ast_block_append (mb, ast_expr_stmt (&ast, num (&ast, 1)));
  ast_block_append (mb, ast_expr_stmt (&ast, num (&ast, 2)));
  ast_stmt_t *m = ast_for (&ast, "i", num (&ast, 0), num (&ast, 1), true, NULL, mb);
  CHECK (m != NULL);
  EXPECT_INT (n_stmts (m->as.for_loop.body), 2);
  TEARDOWN;
}

static void
test_s5_stmt_return_and_expr (void)
{
  SETUP;

  t_begin ("return with a value");
  ast_expr_t *v = num (&ast, 7);
  ast_stmt_t *r = ast_return (&ast, v);
  CHECK (r != NULL);
  EXPECT_INT (r->kind, AST_STMT_RETURN);
  EXPECT (r->as.expr == v);
  EXPECT (r->next == NULL);

  t_begin ("bare return keeps a NULL expression");
  ast_stmt_t *b = ast_return (&ast, NULL);
  CHECK (b != NULL);
  EXPECT_INT (b->kind, AST_STMT_RETURN);
  EXPECT (b->as.expr == NULL);

  t_begin ("return of a call");
  ast_stmt_t *rc = ast_return (&ast, ast_call (&ast, "f", args (&ast, 1, id (&ast, "x"))));
  CHECK (rc != NULL);
  EXPECT_INT (rc->as.expr->kind, AST_EXPR_CALL);

  t_begin ("return of a unit literal: return ()");
  ast_stmt_t *ru = ast_return (&ast, ast_unit_lit (&ast));
  CHECK (ru != NULL);
  EXPECT_INT (ru->as.expr->kind, AST_EXPR_UNIT);

  t_begin ("expression statement");
  ast_expr_t *e = id (&ast, "result");
  ast_stmt_t *s = ast_expr_stmt (&ast, e);
  CHECK (s != NULL);
  EXPECT_INT (s->kind, AST_STMT_EXPR);
  EXPECT (s->as.expr == e);
  EXPECT (s->next == NULL);

  t_begin ("call as a statement: print(x)");
  ast_stmt_t *pc = ast_expr_stmt (&ast, ast_call (&ast, "print", args (&ast, 1, id (&ast, "x"))));
  CHECK (pc != NULL);
  EXPECT_INT (pc->as.expr->kind, AST_EXPR_CALL);

  t_begin ("unit literal body: ()");
  ast_stmt_t *un = ast_expr_stmt (&ast, ast_unit_lit (&ast));
  CHECK (un != NULL);
  EXPECT_INT (un->as.expr->type, VAL_UNIT);
  TEARDOWN;
}
#endif /* AST_STAGE >= 5 */

/* ------------------------------------------------------------ */
/* ===== STAGE 6: if expression ===== */
#if AST_STAGE >= 6

static void
test_s6_if_extras (void)
{
  SETUP;
  EXPECT_ALLOCS ("an if expression is one allocation",
                 ast_if_expr (&ast, NULL, NULL, NULL), 1);

  t_begin ("if expression starts without a type");
  ast_expr_t *i = ast_if_expr (&ast, ast_bool_lit (&ast, true), blk_expr (&ast, num (&ast, 1)), NULL);
  CHECK (i != NULL);
  EXPECT_INT (i->type, UNKNOWN);

  t_begin ("if as a statement");
  ast_stmt_t *is = ast_expr_stmt (&ast, ast_if_expr (&ast, ast_bool_lit (&ast, true), blk_expr (&ast, ast_unit_lit (&ast)), NULL));
  CHECK (is != NULL);
  EXPECT_INT (is->as.expr->kind, AST_EXPR_IF);
  TEARDOWN;
}

static void
test_s6_if_expr (void)
{
  SETUP;

  t_begin ("if with else");
  ast_expr_t *cond = ast_binary (&ast, AST_BIN_LT, id (&ast, "x"), num (&ast, 0));
  ast_block_t *th = blk_expr (&ast, num (&ast, 1));
  ast_block_t *el = blk_expr (&ast, num (&ast, 2));
  ast_expr_t *e = ast_if_expr (&ast, cond, th, el);
  CHECK (e != NULL);
  EXPECT_INT (e->kind, AST_EXPR_IF);
  EXPECT (e->as.if_expr.cond == cond);
  EXPECT (e->as.if_expr.then_blk == th);
  EXPECT (e->as.if_expr.else_blk == el);
  EXPECT_INT (e->type, UNKNOWN);
  EXPECT (e->next == NULL);

  t_begin ("short if: else block is NULL");
  ast_expr_t *s = ast_if_expr (&ast, ast_bool_lit (&ast, true), blk_expr (&ast, num (&ast, 1)), NULL);
  CHECK (s != NULL);
  EXPECT (s->as.if_expr.else_blk == NULL);
  EXPECT (s->as.if_expr.then_blk != NULL);

  t_begin ("else if chain: else block holds one if statement");
  ast_expr_t *inner = ast_if_expr (&ast, ast_bool_lit (&ast, false), blk_expr (&ast, num (&ast, 2)), blk_expr (&ast, num (&ast, 3)));
  ast_expr_t *outer = ast_if_expr (&ast, ast_bool_lit (&ast, true), blk_expr (&ast, num (&ast, 1)), blk_expr (&ast, inner));
  CHECK (outer != NULL);
  const ast_block_t *eb = outer->as.if_expr.else_blk;
  CHECK (eb != NULL);
  EXPECT_INT (n_stmts (eb), 1);
  EXPECT_INT (eb->first->kind, AST_STMT_EXPR);
  EXPECT (eb->first->as.expr == inner);
  EXPECT_INT (eb->first->as.expr->kind, AST_EXPR_IF);

  t_begin ("three-way else if / else if / else");
  ast_expr_t *c3 = ast_if_expr (&ast, id (&ast, "c"), blk_expr (&ast, num (&ast, 3)), blk_expr (&ast, num (&ast, 4)));
  ast_expr_t *c2 = ast_if_expr (&ast, id (&ast, "b"), blk_expr (&ast, num (&ast, 2)), blk_expr (&ast, c3));
  ast_expr_t *c1 = ast_if_expr (&ast, id (&ast, "a"), blk_expr (&ast, num (&ast, 1)), blk_expr (&ast, c2));
  CHECK (c1 != NULL);
  int depth = 0;
  const ast_expr_t *cur = c1;
  while (cur->kind == AST_EXPR_IF && cur->as.if_expr.else_blk != NULL
         && cur->as.if_expr.else_blk->first->as.expr->kind == AST_EXPR_IF)
    {
      depth++;
      cur = cur->as.if_expr.else_blk->first->as.expr;
    }
  EXPECT_INT (depth, 2);

  t_begin ("multi-statement then block");
  ast_block_t *big = ast_block_new (&ast);
  ast_block_append (big, ast_var_decl (&ast, "t", false, UNKNOWN, num (&ast, 1)));
  ast_block_append (big, ast_assign (&ast, "x", id (&ast, "t")));
  ast_block_append (big, ast_expr_stmt (&ast, id (&ast, "t")));
  ast_expr_t *m = ast_if_expr (&ast, ast_bool_lit (&ast, true), big, NULL);
  CHECK (m != NULL);
  EXPECT_INT (n_stmts (m->as.if_expr.then_blk), 3);

  t_begin ("nested if in the then branch");
  ast_expr_t *nested = ast_if_expr (&ast, id (&ast, "y"), blk_expr (&ast, num (&ast, 1)), NULL);
  ast_expr_t *wrap = ast_if_expr (&ast, id (&ast, "x"), blk_expr (&ast, nested), NULL);
  CHECK (wrap != NULL);
  EXPECT (wrap->as.if_expr.then_blk->first->as.expr == nested);

  t_begin ("if as the initialiser of a val");
  ast_stmt_t *d = ast_var_decl (&ast, "abs", false, UNKNOWN, ast_if_expr (&ast, id (&ast, "c"), blk_expr (&ast, num (&ast, 1)), blk_expr (&ast, num (&ast, 2))));
  CHECK (d != NULL);
  EXPECT_INT (d->as.decl.init->kind, AST_EXPR_IF);

  t_begin ("if as an operand: 1 + if c then 2 else 3");
  ast_expr_t *op = ast_binary (&ast, AST_BIN_ADD, num (&ast, 1), ast_if_expr (&ast, id (&ast, "c"), blk_expr (&ast, num (&ast, 2)), blk_expr (&ast, num (&ast, 3))));
  CHECK (op != NULL);
  EXPECT_INT (op->as.binary.rhs->kind, AST_EXPR_IF);
  TEARDOWN;
}
#endif /* AST_STAGE >= 6 */

/* ------------------------------------------------------------ */
/* ===== STAGE 7: parameters + functions ===== */
#if AST_STAGE >= 7

static void
test_s7_ownership_tracking (void)
{
  SETUP;
  EXPECT_ALLOCS ("a parameter is the node plus its name copy", ast_param_new (&ast, "p", VAL_INT), 2);
  EXPECT_ALLOCS ("a parameter list is one allocation", ast_paramlist_new (&ast), 1);
  EXPECT_ALLOCS ("a function is the node plus its name copy", ast_func_new (&ast, "f"), 2);
  TEARDOWN;
}

static void
test_s7_new_objects_zeroed (void)
{
  SETUP;

  t_begin ("new parameter list is zeroed");
  ast_paramlist_t *pl = ast_paramlist_new (&ast);
  CHECK (pl != NULL);
  EXPECT (pl->first == NULL);
  EXPECT (pl->last == NULL);
  EXPECT_INT (pl->cnt, 0);
  EXPECT (pl->next == NULL);

  t_begin ("new function is zeroed");
  ast_func_t *f = ast_func_new (&ast, "f");
  CHECK (f != NULL);
  EXPECT (f->receiver == NULL);
  EXPECT (f->param_lists == NULL);
  EXPECT_INT (f->ret_type, UNKNOWN);
  EXPECT (!f->is_main);
  EXPECT (f->body == NULL);
  EXPECT (f->next == NULL);
  TEARDOWN;
}

static void
test_s7_destroy_with_functions (void)
{
  SETUP;
  t_begin ("destroy releases a tree and clears the function list");
  size_t live0 = live_allocs ();
  ast_func_t *f = mkfunc (&ast, "f");
  CHECK (f != NULL);
  EXPECT (ast.first_func == f);
  EXPECT (ast.last_func == f);
  ast_destroy (&ast);
  EXPECT_INT (live_allocs (), live0);
  EXPECT (ast.first_func == NULL);
  EXPECT (ast.last_func == NULL);
}

static void
test_s7_semantic_slots (void)
{
  SETUP;
  t_begin ("function return type can be inferred later");
  ast_func_t *fn = mkfunc (&ast, "g");
  CHECK (fn != NULL);
  fn->ret_type = VAL_STRING;
  EXPECT_INT (fn->ret_type, VAL_STRING);
  TEARDOWN;
}

static void
test_s7_params (void)
{
  SETUP;

  for (size_t i = 0; i < ALL_TYPES_CNT; i++)
    {
      BEGINF ("param n : type #%d", (int)ALL_TYPES[i]);
      ast_param_t *p = ast_param_new (&ast, "n", ALL_TYPES[i]);
      CHECK (p != NULL);
      EXPECT_STR (p->name, "n");
      EXPECT_INT (p->type, ALL_TYPES[i]);
      EXPECT (p->next == NULL);
    }

  t_begin ("name is copied");
  char buf[] = "abc";
  ast_param_t *c = ast_param_new (&ast, buf, VAL_INT);
  CHECK (c != NULL);
  buf[0] = 'Z';
  EXPECT_STR (c->name, "abc");

  t_begin ("new parameter list is empty");
  ast_paramlist_t *l = ast_paramlist_new (&ast);
  CHECK (l != NULL);
  EXPECT (l->first == NULL);
  EXPECT (l->last == NULL);
  EXPECT_INT (l->cnt, 0);
  EXPECT (l->next == NULL);

  t_begin ("append one parameter");
  ast_param_t *a = ast_param_new (&ast, "a", VAL_INT);
  ast_paramlist_append (l, a);
  EXPECT (l->first == a);
  EXPECT (l->last == a);
  EXPECT_INT (l->cnt, 1);

  t_begin ("append two more, order kept");
  ast_param_t *b = ast_param_new (&ast, "b", VAL_DOUBLE);
  ast_param_t *d = ast_param_new (&ast, "d", VAL_STRING);
  ast_paramlist_append (l, b);
  ast_paramlist_append (l, d);
  EXPECT_INT (l->cnt, 3);
  EXPECT (l->first == a);
  EXPECT (a->next == b);
  EXPECT (b->next == d);
  EXPECT (d->next == NULL);
  EXPECT (l->last == d);
  EXPECT_INT (n_params (l->first), 3);

  t_begin ("stale next pointer is cleared");
  ast_param_t *e = ast_param_new (&ast, "e", VAL_INT);
  e->next = a;
  ast_paramlist_append (l, e);
  EXPECT (e->next == NULL);
  EXPECT_INT (n_params (l->first), 4);

  t_begin ("50 parameters");
  ast_paramlist_t *big = ast_paramlist_new (&ast);
  for (int i = 0; i < 50; i++)
    {
      char nm[16];
      snprintf (nm, sizeof nm, "p%d", i);
      ast_paramlist_append (big, ast_param_new (&ast, nm, VAL_INT));
    }
  EXPECT_INT (big->cnt, 50);
  EXPECT_STR (big->first->name, "p0");
  EXPECT_STR (big->last->name, "p49");

  t_begin ("two parameter lists are independent");
  ast_paramlist_t *other = ast_paramlist_new (&ast);
  ast_paramlist_append (other, ast_param_new (&ast, "z", VAL_INT));
  EXPECT_INT (other->cnt, 1);
  EXPECT_INT (l->cnt, 4);
  TEARDOWN;
}

static void
test_s7_paramlists_chain (void)
{
  SETUP;

  t_begin ("append to an empty chain sets the head");
  ast_paramlist_t *head = NULL;
  ast_paramlist_t *a = ast_paramlist_new (&ast);
  CHECK (a != NULL);
  ast_paramlists_append (&head, a);
  EXPECT (head == a);

  t_begin ("append second and third, order kept");
  ast_paramlist_t *b = ast_paramlist_new (&ast);
  ast_paramlist_t *c = ast_paramlist_new (&ast);
  CHECK (b != NULL && c != NULL);
  ast_paramlists_append (&head, b);
  ast_paramlists_append (&head, c);
  EXPECT (head == a);
  EXPECT (a->next == b);
  EXPECT (b->next == c);
  EXPECT (c->next == NULL);
  EXPECT_INT (n_paramlists (head), 3);

  t_begin ("an empty list in the middle: f(a: Int)()(b: Int)");
  ast_paramlist_t *h = NULL;
  ast_paramlist_t *l1 = ast_paramlist_new (&ast);
  ast_paramlist_append (l1, ast_param_new (&ast, "a", VAL_INT));
  ast_paramlist_t *l2 = ast_paramlist_new (&ast);
  ast_paramlist_t *l3 = ast_paramlist_new (&ast);
  ast_paramlist_append (l3, ast_param_new (&ast, "b", VAL_INT));
  ast_paramlists_append (&h, l1);
  ast_paramlists_append (&h, l2);
  ast_paramlists_append (&h, l3);
  EXPECT_INT (n_paramlists (h), 3);
  EXPECT_INT (h->cnt, 1);
  EXPECT_INT (h->next->cnt, 0);
  EXPECT_INT (h->next->next->cnt, 1);
  TEARDOWN;
}

static void
test_s7_func_basic (void)
{
  SETUP;

  t_begin ("a fresh ast has no functions");
  EXPECT (ast.first_func == NULL);
  EXPECT (ast.last_func == NULL);
  EXPECT_INT (n_funcs (&ast), 0);

  t_begin ("new function has neutral defaults");
  ast_func_t *f = ast_func_new (&ast, "foo");
  CHECK (f != NULL);
  EXPECT_STR (f->name, "foo");
  EXPECT (f->receiver == NULL);
  EXPECT (f->param_lists == NULL);
  EXPECT_INT (f->ret_type, UNKNOWN);
  EXPECT (!f->is_main);
  EXPECT (f->body == NULL);
  EXPECT (f->next == NULL);

  t_begin ("creating a function does not register it");
  EXPECT (ast.first_func == NULL);

  t_begin ("name is copied");
  char buf[] = "name";
  ast_func_t *g = ast_func_new (&ast, buf);
  CHECK (g != NULL);
  buf[0] = 'X';
  EXPECT_STR (g->name, "name");

  t_begin ("the parser can fill in every public field");
  f->is_main = true;
  f->ret_type = VAL_UNIT;
  f->body = ast_block_new (&ast);
  EXPECT (f->is_main);
  EXPECT_INT (f->ret_type, VAL_UNIT);
  EXPECT (f->body != NULL);
  TEARDOWN;
}

static void
test_s7_func_registration (void)
{
  SETUP;
  ast_func_t *a = ast_func_new (&ast, "a");
  ast_func_t *b = ast_func_new (&ast, "b");
  ast_func_t *c = ast_func_new (&ast, "c");
  CHECK (a != NULL && b != NULL && c != NULL);

  t_begin ("first function: first == last");
  ast_add_func (&ast, a);
  EXPECT (ast.first_func == a);
  EXPECT (ast.last_func == a);
  EXPECT (a->next == NULL);

  t_begin ("second function goes to the end");
  ast_add_func (&ast, b);
  EXPECT (ast.first_func == a);
  EXPECT (ast.last_func == b);
  EXPECT (a->next == b);
  EXPECT (b->next == NULL);

  t_begin ("third function");
  ast_add_func (&ast, c);
  EXPECT (ast.first_func == a);
  EXPECT (ast.last_func == c);
  EXPECT (b->next == c);
  EXPECT_INT (n_funcs (&ast), 3);

  t_begin ("stale next pointer is cleared");
  ast_func_t *d = ast_func_new (&ast, "d");
  CHECK (d != NULL);
  d->next = a;
  ast_add_func (&ast, d);
  EXPECT (d->next == NULL);
  EXPECT_INT (n_funcs (&ast), 4);

  t_begin ("1000 functions keep their order");
  ast_t big;
  ast_init (&big);
  for (int i = 0; i < 1000; i++)
    {
      char nm[16];
      snprintf (nm, sizeof nm, "f%d", i);
      ast_add_func (&big, ast_func_new (&big, nm));
    }
  EXPECT_INT (n_funcs (&big), 1000);
  int ok = 1, i = 0;
  for (const ast_func_t *f = big.first_func; f != NULL; f = f->next, i++)
    {
      char nm[16];
      snprintf (nm, sizeof nm, "f%d", i);
      if (strcmp (f->name, nm) != 0)
        ok = 0;
    }
  EXPECT (ok);
  EXPECT_STR (big.last_func->name, "f999");
  ast_destroy (&big);
  TEARDOWN;
}

static void
test_s7_func_param_shapes (void)
{
  SETUP;

  t_begin ("def answer: Int  -> no parameter list at all");
  ast_func_t *a = mkfunc (&ast, "answer");
  CHECK (a != NULL);
  EXPECT (a->param_lists == NULL);

  t_begin ("def f(): Int  -> one empty list");
  ast_func_t *f = mkfunc (&ast, "f");
  CHECK (f != NULL);
  ast_paramlists_append (&f->param_lists, ast_paramlist_new (&ast));
  CHECK (f->param_lists != NULL);
  EXPECT_INT (f->param_lists->cnt, 0);
  EXPECT (f->param_lists->next == NULL);

  t_begin ("def add(a: Int)(b: Int)(c: Int)");
  ast_func_t *add = mkfunc (&ast, "add");
  CHECK (add != NULL);
  const char *names[] = { "a", "b", "c" };
  for (int i = 0; i < 3; i++)
    {
      ast_paramlist_t *l = ast_paramlist_new (&ast);
      ast_paramlist_append (l, ast_param_new (&ast, names[i], VAL_INT));
      ast_paramlists_append (&add->param_lists, l);
    }
  EXPECT_INT (n_paramlists (add->param_lists), 3);
  EXPECT_STR (add->param_lists->first->name, "a");
  EXPECT_STR (add->param_lists->next->first->name, "b");
  EXPECT_STR (add->param_lists->next->next->first->name, "c");

  t_begin ("def offset()(value: Int)");
  ast_func_t *off = mkfunc (&ast, "offset");
  CHECK (off != NULL);
  ast_paramlists_append (&off->param_lists, ast_paramlist_new (&ast));
  ast_paramlist_t *vl = ast_paramlist_new (&ast);
  ast_paramlist_append (vl, ast_param_new (&ast, "value", VAL_INT));
  ast_paramlists_append (&off->param_lists, vl);
  EXPECT_INT (off->param_lists->cnt, 0);
  EXPECT_INT (off->param_lists->next->cnt, 1);

  t_begin ("def f(a: Int, b: Double, c: String)");
  ast_func_t *m = mkfunc (&ast, "m");
  CHECK (m != NULL);
  ast_paramlist_t *ml = ast_paramlist_new (&ast);
  ast_paramlist_append (ml, ast_param_new (&ast, "a", VAL_INT));
  ast_paramlist_append (ml, ast_param_new (&ast, "b", VAL_DOUBLE));
  ast_paramlist_append (ml, ast_param_new (&ast, "c", VAL_STRING));
  ast_paramlists_append (&m->param_lists, ml);
  EXPECT_INT (ml->cnt, 3);
  EXPECT_INT (m->param_lists->first->next->type, VAL_DOUBLE);

  t_begin ("extension method receiver");
  ast_func_t *tw = mkfunc (&ast, "twice");
  CHECK (tw != NULL);
  tw->receiver = ast_param_new (&ast, "value", VAL_INT);
  CHECK (tw->receiver != NULL);
  EXPECT_STR (tw->receiver->name, "value");
  EXPECT_INT (tw->receiver->type, VAL_INT);
  EXPECT (tw->param_lists == NULL);

  t_begin ("two extension methods with the same receiver");
  ast_func_t *pl = mkfunc (&ast, "plus");
  CHECK (pl != NULL);
  pl->receiver = ast_param_new (&ast, "value", VAL_INT);
  EXPECT (pl->receiver != tw->receiver);
  EXPECT_INT (n_funcs (&ast), 7);
  TEARDOWN;
}
#endif /* AST_STAGE >= 7 */

/* ------------------------------------------------------------ */
/* ===== STAGE 8: what the parser will build (integration) ===== */
#if AST_STAGE >= 8

static void
test_s8_shape_factorial (void)
{
  SETUP;
  ast_func_t *f = mkfunc (&ast, "factorial");
  CHECK (f != NULL);
  ast_paramlist_t *pl = ast_paramlist_new (&ast);
  ast_paramlist_append (pl, ast_param_new (&ast, "n", VAL_INT));
  ast_paramlists_append (&f->param_lists, pl);
  f->ret_type = VAL_INT;
  f->body = ast_block_new (&ast);
  ast_block_append (f->body, ast_var_decl (&ast, "result", true, UNKNOWN, num (&ast, 1)));
  ast_block_append (f->body, ast_var_decl (&ast, "i", true, VAL_INT, id (&ast, "n")));
  ast_block_t *loop = ast_block_new (&ast);
  ast_block_append (loop, ast_assign (&ast, "result", ast_binary (&ast, AST_BIN_MUL, id (&ast, "result"), id (&ast, "i"))));
  ast_block_append (loop, ast_assign (&ast, "i", ast_binary (&ast, AST_BIN_SUB, id (&ast, "i"), num (&ast, 1))));
  ast_block_append (f->body, ast_while (&ast, ast_binary (&ast, AST_BIN_GT, id (&ast, "i"), num (&ast, 1)), loop));
  ast_block_append (f->body, ast_expr_stmt (&ast, id (&ast, "result")));

  t_begin ("header");
  EXPECT_STR (f->name, "factorial");
  EXPECT_INT (f->ret_type, VAL_INT);
  EXPECT (!f->is_main);
  EXPECT_INT (n_paramlists (f->param_lists), 1);
  EXPECT_INT (f->param_lists->cnt, 1);
  EXPECT_STR (f->param_lists->first->name, "n");

  t_begin ("body is four statements in source order");
  CHECK (n_stmts (f->body) == 4);
  const ast_stmt_t *s0 = f->body->first;
  const ast_stmt_t *s1 = s0->next;
  const ast_stmt_t *s2 = s1->next;
  const ast_stmt_t *s3 = s2->next;
  EXPECT_INT (s0->kind, AST_STMT_DECL);
  EXPECT_INT (s1->kind, AST_STMT_DECL);
  EXPECT_INT (s2->kind, AST_STMT_WHILE);
  EXPECT_INT (s3->kind, AST_STMT_EXPR);
  EXPECT (f->body->last == s3);

  t_begin ("declarations");
  EXPECT_STR (s0->as.decl.name, "result");
  EXPECT (s0->as.decl.is_var);
  EXPECT_INT (s0->as.decl.type, UNKNOWN);
  EXPECT_STR (s1->as.decl.name, "i");
  EXPECT_INT (s1->as.decl.type, VAL_INT);

  t_begin ("while condition i > 1");
  const ast_expr_t *cond = s2->as.while_loop.cond;
  CHECK (cond->kind == AST_EXPR_BINARY);
  EXPECT_INT (cond->as.binary.op, AST_BIN_GT);
  EXPECT_STR (cond->as.binary.lhs->as.var.name, "i");
  EXPECT_INT (cond->as.binary.rhs->as.int_val, 1);

  t_begin ("loop body is two assignments");
  const ast_block_t *lb = s2->as.while_loop.body;
  CHECK (n_stmts (lb) == 2);
  EXPECT_INT (lb->first->kind, AST_STMT_ASSIGN);
  EXPECT_STR (lb->first->as.assign.name, "result");
  EXPECT_INT (lb->first->as.assign.value->as.binary.op, AST_BIN_MUL);
  EXPECT_STR (lb->last->as.assign.name, "i");
  EXPECT_INT (lb->last->as.assign.value->as.binary.op, AST_BIN_SUB);

  t_begin ("last statement is the result expression");
  EXPECT_STR (s3->as.expr->as.var.name, "result");
  TEARDOWN;
}

static void
test_s8_shape_funexp (void)
{
  SETUP;

  t_begin ("val result = 2 * factorial(readInt() + 1)");
  ast_expr_t *rd = ast_call (&ast, "readInt", ast_arglist_new (&ast));
  ast_expr_t *plus = ast_binary (&ast, AST_BIN_ADD, rd, num (&ast, 1));
  ast_expr_t *fc = ast_call (&ast, "factorial", args (&ast, 1, plus));
  ast_expr_t *mul = ast_binary (&ast, AST_BIN_MUL, num (&ast, 2), fc);
  ast_stmt_t *d = ast_var_decl (&ast, "result", false, UNKNOWN, mul);
  CHECK (d != NULL);
  const ast_expr_t *init = d->as.decl.init;
  EXPECT_INT (init->kind, AST_EXPR_BINARY);
  EXPECT_INT (init->as.binary.op, AST_BIN_MUL);
  const ast_expr_t *call = init->as.binary.rhs;
  CHECK (call->kind == AST_EXPR_CALL);
  EXPECT_STR (call->as.call.name, "factorial");
  const ast_expr_t *arg = call->as.call.arglists->args.first;
  CHECK (arg != NULL);
  EXPECT_INT (arg->kind, AST_EXPR_BINARY);
  EXPECT_INT (arg->as.binary.lhs->kind, AST_EXPR_CALL);
  EXPECT_STR (arg->as.binary.lhs->as.call.name, "readInt");
  EXPECT_INT (arg->as.binary.lhs->as.call.arglists->args.cnt, 0);

  t_begin ("print(toStr(result + strLength(subStr(\"abcd\", 1, 3))))");
  ast_expr_t *sub = ast_call (&ast, "subStr", args (&ast, 3, ast_string_lit (&ast, "abcd"), num (&ast, 1), num (&ast, 3)));
  ast_expr_t *len = ast_call (&ast, "strLength", args (&ast, 1, sub));
  ast_expr_t *add = ast_binary (&ast, AST_BIN_ADD, id (&ast, "result"), len);
  ast_expr_t *ts = ast_call (&ast, "toStr", args (&ast, 1, add));
  ast_expr_t *pr = ast_call (&ast, "print", args (&ast, 1, ts));
  CHECK (pr != NULL);
  const ast_expr_t *p1 = pr->as.call.arglists->args.first;
  EXPECT_STR (p1->as.call.name, "toStr");
  const ast_expr_t *sl = p1->as.call.arglists->args.first->as.binary.rhs;
  EXPECT_STR (sl->as.call.name, "strLength");
  const ast_expr_t *ss = sl->as.call.arglists->args.first;
  EXPECT_STR (ss->as.call.name, "subStr");
  EXPECT_INT (ss->as.call.arglists->args.cnt, 3);
  EXPECT_STR (ss->as.call.arglists->args.first->as.str_val, "abcd");
  TEARDOWN;
}

static void
test_s8_shape_paramlists_calls (void)
{
  SETUP;

  t_begin ("val x = answer   (no parentheses)");
  ast_stmt_t *x = ast_var_decl (&ast, "x", false, UNKNOWN, ast_call (&ast, "answer", NULL));
  CHECK (x != NULL);
  EXPECT (x->as.decl.init->as.call.arglists == NULL);

  t_begin ("val y = answerWithParens()");
  ast_stmt_t *y = ast_var_decl (&ast, "y", false, UNKNOWN, ast_call (&ast, "answerWithParens", ast_arglist_new (&ast)));
  CHECK (y != NULL);
  CHECK (y->as.decl.init->as.call.arglists != NULL);

  t_begin ("val sum = add(x)(y)(1)");
  ast_arglist_t *chain = NULL;
  ast_arglists_append (&chain, args (&ast, 1, id (&ast, "x")));
  ast_arglists_append (&chain, args (&ast, 1, id (&ast, "y")));
  ast_arglists_append (&chain, args (&ast, 1, num (&ast, 1)));
  ast_stmt_t *sum = ast_var_decl (&ast, "sum", false, UNKNOWN, ast_call (&ast, "add", chain));
  CHECK (sum != NULL);
  const ast_arglist_t *l = sum->as.decl.init->as.call.arglists;
  CHECK (n_arglists (l) == 3);
  EXPECT_STR (l->args.first->as.var.name, "x");
  EXPECT_STR (l->next->args.first->as.var.name, "y");
  EXPECT_INT (l->next->next->args.first->as.int_val, 1);

  t_begin ("val result = offset()(sum)");
  ast_arglist_t *oc = NULL;
  ast_arglists_append (&oc, ast_arglist_new (&ast));
  ast_arglists_append (&oc, args (&ast, 1, id (&ast, "sum")));
  ast_stmt_t *r = ast_var_decl (&ast, "result", false, UNKNOWN, ast_call (&ast, "offset", oc));
  CHECK (r != NULL);
  EXPECT_INT (r->as.decl.init->as.call.arglists->args.cnt, 0);
  EXPECT_INT (r->as.decl.init->as.call.arglists->next->args.cnt, 1);

  t_begin ("function without a list used inside an expression");
  ast_expr_t *e = ast_binary (&ast, AST_BIN_ADD, ast_call (&ast, "answer", NULL), num (&ast, 1));
  CHECK (e != NULL);
  EXPECT_INT (e->as.binary.lhs->kind, AST_EXPR_CALL);
  EXPECT (e->as.binary.lhs->as.call.arglists == NULL);
  TEARDOWN;
}

static void
test_s8_shape_for_guards (void)
{
  SETUP;

  t_begin ("for i <- 0 until limit if i != 3 if i < 8 do print(i)");
  ast_stmt_t *f = ast_for (&ast, "i", num (&ast, 0), id (&ast, "limit"), false, NULL,
                           blk_expr (&ast, ast_call (&ast, "print", args (&ast, 1, id (&ast, "i")))));
  CHECK (f != NULL);
  ast_expr_list_append (&f->as.for_loop.guards, ast_binary (&ast, AST_BIN_NEQ, id (&ast, "i"), num (&ast, 3)));
  ast_expr_list_append (&f->as.for_loop.guards, ast_binary (&ast, AST_BIN_LT, id (&ast, "i"), num (&ast, 8)));
  EXPECT_INT (f->as.for_loop.guards.cnt, 2);
  EXPECT_INT (f->as.for_loop.guards.first->as.binary.op, AST_BIN_NEQ);
  EXPECT_INT (f->as.for_loop.guards.last->as.binary.op, AST_BIN_LT);
  EXPECT (!f->as.for_loop.inclusive);
  EXPECT_INT (n_stmts (f->as.for_loop.body), 1);

  t_begin ("guard using BOOLTHEN operators: if i > 0 && i < 5");
  ast_stmt_t *g = ast_for (&ast, "i", num (&ast, 0), num (&ast, 9), true, NULL, blk_expr (&ast, num (&ast, 0)));
  CHECK (g != NULL);
  ast_expr_t *both = ast_binary (&ast, AST_BIN_AND,
                                 ast_binary (&ast, AST_BIN_GT, id (&ast, "i"), num (&ast, 0)),
                                 ast_binary (&ast, AST_BIN_LT, id (&ast, "i"), num (&ast, 5)));
  ast_expr_list_append (&g->as.for_loop.guards, both);
  EXPECT_INT (g->as.for_loop.guards.first->as.binary.op, AST_BIN_AND);

  t_begin ("for inside a while inside a function");
  ast_func_t *fn = mkfunc (&ast, "run");
  CHECK (fn != NULL);
  fn->body = blk1 (&ast, ast_while (&ast, id (&ast, "go"), blk1 (&ast, f)));
  EXPECT_INT (fn->body->first->as.while_loop.body->first->kind, AST_STMT_FOR);
  TEARDOWN;
}

static void
test_s8_shape_extension_and_valmem (void)
{
  SETUP;

  t_begin ("extension (value: Int) def twice: Int = value * 2");
  ast_func_t *tw = mkfunc (&ast, "twice");
  CHECK (tw != NULL);
  tw->receiver = ast_param_new (&ast, "value", VAL_INT);
  tw->ret_type = VAL_INT;
  tw->body = blk_expr (&ast, ast_binary (&ast, AST_BIN_MUL, id (&ast, "value"), num (&ast, 2)));
  EXPECT (tw->param_lists == NULL);
  EXPECT_INT (n_stmts (tw->body), 1);

  t_begin ("def foo(): String = \"foo\" + value.toString");
  ast_func_t *foo = mkfunc (&ast, "foo");
  CHECK (foo != NULL);
  foo->receiver = ast_param_new (&ast, "value", VAL_INT);
  ast_paramlists_append (&foo->param_lists, ast_paramlist_new (&ast));
  foo->body = blk_expr (&ast, ast_binary (&ast, AST_BIN_ADD, ast_string_lit (&ast, "foo"), ast_member (&ast, id (&ast, "value"), "toString", NULL)));
  EXPECT (foo->param_lists != NULL);
  EXPECT_INT (foo->body->first->as.expr->as.binary.rhs->kind, AST_EXPR_MEMBER);

  t_begin ("val x = 6; x.twice, x.foo(), x.plus(12) - call forms differ");
  ast_expr_t *a = ast_member (&ast, id (&ast, "x"), "twice", NULL);
  ast_expr_t *b = ast_member (&ast, id (&ast, "x"), "foo", ast_arglist_new (&ast));
  ast_expr_t *c = ast_member (&ast, id (&ast, "x"), "plus", args (&ast, 1, num (&ast, 12)));
  CHECK (a != NULL && b != NULL && c != NULL);
  EXPECT (a->as.member.arglists == NULL);
  EXPECT (b->as.member.arglists != NULL);
  EXPECT_INT (b->as.member.arglists->args.cnt, 0);
  EXPECT_INT (c->as.member.arglists->args.cnt, 1);

  t_begin ("(1.2345).toString");
  ast_expr_t *ts = ast_member (&ast, ast_double_lit (&ast, 1.2345), "toString", NULL);
  CHECK (ts != NULL);
  EXPECT_INT (ts->as.member.receiver->kind, AST_EXPR_DOUBLE);
  EXPECT_DBL (ts->as.member.receiver->as.double_val, 1.2345);

  t_begin ("number.floor.toInt in a declaration");
  ast_expr_t *fl = ast_member (&ast, id (&ast, "number"), "floor", NULL);
  ast_expr_t *ti = ast_member (&ast, fl, "toInt", NULL);
  ast_stmt_t *d = ast_var_decl (&ast, "n", false, UNKNOWN, ti);
  CHECK (d != NULL);
  EXPECT_STR (d->as.decl.init->as.member.name, "toInt");
  EXPECT_STR (d->as.decl.init->as.member.receiver->as.member.name, "floor");
  TEARDOWN;
}

static void
test_s8_shape_return_in_nested_blocks (void)
{
  SETUP;

  t_begin ("return inside if inside while");
  ast_block_t *ib = blk1 (&ast, ast_return (&ast, id (&ast, "i")));
  ast_expr_t *ife = ast_if_expr (&ast, ast_binary (&ast, AST_BIN_EQ, id (&ast, "i"), num (&ast, 5)), ib, NULL);
  ast_stmt_t *w = ast_while (&ast, ast_bool_lit (&ast, true), blk_expr (&ast, ife));
  CHECK (w != NULL);
  const ast_stmt_t *r = w->as.while_loop.body->first->as.expr->as.if_expr.then_blk->first;
  EXPECT_INT (r->kind, AST_STMT_RETURN);
  EXPECT_STR (r->as.expr->as.var.name, "i");

  t_begin ("bare return in a Unit function");
  ast_func_t *f = mkfunc (&ast, "u");
  CHECK (f != NULL);
  f->ret_type = VAL_UNIT;
  f->body = blk1 (&ast, ast_return (&ast, NULL));
  EXPECT (f->body->first->as.expr == NULL);
  TEARDOWN;
}

static void
test_s8_shape_big_program (void)
{
  SETUP;

  t_begin ("2000 functions with 20-statement bodies, one destroy");
  int ok = 1;
  for (int i = 0; i < 2000; i++)
    {
      char nm[16];
      snprintf (nm, sizeof nm, "fn%d", i);
      ast_func_t *f = mkfunc (&ast, nm);
      if (f == NULL)
        {
          ok = 0;
          break;
        }
      f->body = ast_block_new (&ast);
      for (int k = 0; k < 20; k++)
        ast_block_append (f->body, ast_assign (&ast, "x", ast_binary (&ast, AST_BIN_ADD, id (&ast, "x"), num (&ast, k))));
    }
  CHECK (ok);
  EXPECT_INT (n_funcs (&ast), 2000);
  EXPECT_INT (n_stmts (ast.first_func->body), 20);
  EXPECT_INT (n_stmts (ast.last_func->body), 20);

  t_begin ("deep right-nested expression of 10000 nodes");
  ast_expr_t *e = num (&ast, 0);
  for (int i = 1; i <= 10000; i++)
    e = ast_unary (&ast, AST_UN_NEG, e);
  CHECK (e != NULL);
  int depth = 0;
  for (const ast_expr_t *c = e; c->kind == AST_EXPR_UNARY; c = c->as.unary.operand)
    depth++;
  EXPECT_INT (depth, 10000);
  TEARDOWN;
}
#endif /* AST_STAGE >= 8 */

/* ------------------------------------------------------------ */
/* ===== STAGE 9: freeing (ast_destroy, ast_*_free) ===== */
#if AST_STAGE >= 9

/* live allocations since `base` */
#define LIVE_SINCE(base) ((long long)live_allocs () - (long long)(base))

/* expression with every kind of node (27 allocations) */
static ast_expr_t *
every_expr (ast_t *a)
{
  ast_expr_t *sum = ast_binary (a, AST_BIN_ADD, num (a, 1),
                                ast_double_lit (a, 2.5));
  ast_expr_t *neg = ast_unary (a, AST_UN_NEG, sum);
  ast_expr_t *call = ast_call (a, "f",
                               args (a, 3, neg, ast_string_lit (a, "s"),
                                     ast_bool_lit (a, true)));
  ast_arglists_append (&call->as.call.arglists, args (a, 1, ast_unit_lit (a)));
  ast_expr_t *mem = ast_member (a, id (a, "x"), "plus", args (a, 1, call));
  ast_block_t *then_blk = blk1 (a, ast_expr_stmt (a, mem));
  ast_block_t *else_blk = blk1 (a, ast_expr_stmt (a, id (a, "y")));
  return ast_if_expr (a, ast_unary (a, AST_UN_NOT, id (a, "c")), then_blk,
                      else_blk);
}

/* function with receiver, two parameter lists and every statement kind */
static ast_func_t *
every_func (ast_t *a, const char *name)
{
  ast_func_t *f = ast_func_new (a, name);
  f->receiver = ast_param_new (a, "self", VAL_INT);
  ast_paramlist_t *l1 = ast_paramlist_new (a);
  ast_paramlist_append (l1, ast_param_new (a, "p", VAL_INT));
  ast_paramlist_append (l1, ast_param_new (a, "q", VAL_STRING));
  ast_paramlist_t *l2 = ast_paramlist_new (a);
  ast_paramlists_append (&f->param_lists, l1);
  ast_paramlists_append (&f->param_lists, l2);

  ast_block_t *body = ast_block_new (a);
  ast_block_append (body, ast_var_decl (a, "v", true, VAL_INT, num (a, 0)));
  ast_block_append (body, ast_assign (a, "v", every_expr (a)));
  ast_block_append (body,
                    ast_while (a, ast_bool_lit (a, false),
                               blk1 (a, ast_expr_stmt (a, id (a, "v")))));
  ast_stmt_t *loop = ast_for (a, "i", num (a, 0), id (a, "n"), true,
                              num (a, 2), blk1 (a, ast_return (a, NULL)));
  ast_expr_list_append (&loop->as.for_loop.guards,
                        ast_binary (a, AST_BIN_NEQ, id (a, "i"), num (a, 3)));
  ast_expr_list_append (&loop->as.for_loop.guards, ast_bool_lit (a, true));
  ast_block_append (body, loop);
  ast_block_append (body, ast_return (a, every_expr (a)));
  ast_block_append (body, ast_expr_stmt (a, every_expr (a)));
  f->body = body;
  return f;
}

static void
test_s9_destroy_frees_everything (void)
{
  SETUP;
  size_t base = live_allocs ();

  t_begin ("one function with every node kind");
  ast_add_func (&ast, every_func (&ast, "f"));
  CHECK (LIVE_SINCE (base) > 0);
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);
  EXPECT (ast.first_func == NULL && ast.last_func == NULL);

  t_begin ("100 functions");
  ast_init (&ast);
  for (int i = 0; i < 100; i++)
    {
      char name[16];
      snprintf (name, sizeof name, "f%d", i);
      ast_add_func (&ast, every_func (&ast, name));
    }
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("function without body, lists and receiver");
  ast_init (&ast);
  ast_add_func (&ast, ast_func_new (&ast, "empty"));
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("reuse after destroy, then destroy again");
  ast_init (&ast);
  ast_add_func (&ast, every_func (&ast, "again"));
  ast_destroy (&ast);
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);
}

static void
test_s9_free_null (void)
{
  SETUP;
  size_t base = live_allocs ();
  t_begin ("every ast_*_free accepts NULL");
  ast_expr_free (NULL);
  ast_stmt_free (NULL);
  ast_block_free (NULL);
  ast_arglist_free (NULL);
  ast_param_free (NULL);
  ast_paramlist_free (NULL);
  ast_func_free (NULL);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("after the NULL calls a real node is still freed");
  ast_expr_t *e = id (&ast, "x");
  CHECK (e != NULL);
  ast_expr_free (e);
  EXPECT_INT (LIVE_SINCE (base), 0);
  TEARDOWN;
}

/* builds an expression, checks its allocation count, frees it */
#define EXPECT_FREED(label, expr, n)                                          \
  do                                                                          \
    {                                                                         \
      size_t b_ = live_allocs ();                                             \
      t_begin (label);                                                        \
      ast_expr_t *e_ = (expr);                                                \
      CHECK (e_ != NULL);                                                     \
      EXPECT_INT (LIVE_SINCE (b_), n);                                        \
      ast_expr_free (e_);                                                     \
      EXPECT_INT (LIVE_SINCE (b_), 0);                                        \
    }                                                                         \
  while (0)

static void
test_s9_expr_free_each_kind (void)
{
  SETUP;
  EXPECT_FREED ("int", num (&ast, 7), 1);
  EXPECT_FREED ("double", ast_double_lit (&ast, 1.5), 1);
  EXPECT_FREED ("bool", ast_bool_lit (&ast, false), 1);
  EXPECT_FREED ("unit", ast_unit_lit (&ast), 1);
  EXPECT_FREED ("string frees its copy", ast_string_lit (&ast, "abc"), 2);
  EXPECT_FREED ("empty string", ast_string_lit (&ast, ""), 2);
  EXPECT_FREED ("var frees its name", id (&ast, "x"), 2);
  EXPECT_FREED ("unary frees its operand",
                ast_unary (&ast, AST_UN_NOT, id (&ast, "b")), 3);
  EXPECT_FREED ("binary frees both sides",
                ast_binary (&ast, AST_BIN_MUL, num (&ast, 2), id (&ast, "x")),
                4);
  EXPECT_FREED ("call without parentheses", ast_call (&ast, "f", NULL), 2);
  EXPECT_FREED ("call f()", ast_call (&ast, "f", ast_arglist_new (&ast)), 3);
  EXPECT_FREED ("call f(1, x)",
                ast_call (&ast, "f", args (&ast, 2, num (&ast, 1),
                                           id (&ast, "x"))),
                6);
  EXPECT_FREED ("member x.length",
                ast_member (&ast, id (&ast, "x"), "length", NULL), 4);
  EXPECT_FREED ("member x.plus(1)",
                ast_member (&ast, id (&ast, "x"), "plus",
                            args (&ast, 1, num (&ast, 1))),
                6);
  EXPECT_FREED ("if without else",
                ast_if_expr (&ast, ast_bool_lit (&ast, true),
                             blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 1))),
                             NULL),
                5);
  EXPECT_FREED ("if with else",
                ast_if_expr (&ast, id (&ast, "c"),
                             blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 1))),
                             blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 2)))),
                9);
  EXPECT_FREED ("if with empty blocks",
                ast_if_expr (&ast, id (&ast, "c"), ast_block_new (&ast),
                             ast_block_new (&ast)),
                5);
  EXPECT_FREED ("expression with every kind", every_expr (&ast), 27);
  TEARDOWN;
}

static void
test_s9_expr_free_one_node (void)
{
  SETUP;
  size_t base = live_allocs ();

  t_begin ("ast_expr_free does not follow ->next");
  ast_expr_list_t list = { 0 };
  ast_expr_t *a = num (&ast, 1);
  ast_expr_t *b = id (&ast, "b");
  ast_expr_list_append (&list, a);
  ast_expr_list_append (&list, b);
  ast_expr_free (a);
  EXPECT_INT (LIVE_SINCE (base), 2);
  EXPECT_STR (b->as.var.name, "b");
  ast_expr_free (b);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("freeing a subtree leaves the sibling subtree alone");
  ast_expr_t *l = ast_binary (&ast, AST_BIN_ADD, id (&ast, "l"), num (&ast, 1));
  ast_expr_t *r = ast_unary (&ast, AST_UN_NEG, id (&ast, "r"));
  ast_expr_t *top = ast_binary (&ast, AST_BIN_SUB, l, r);
  ast_expr_free (top->as.binary.lhs);
  top->as.binary.lhs = num (&ast, 0);
  EXPECT_STR (top->as.binary.rhs->as.unary.operand->as.var.name, "r");
  ast_expr_free (top);
  EXPECT_INT (LIVE_SINCE (base), 0);
  TEARDOWN;
}

static void
test_s9_stmt_free_each_kind (void)
{
  SETUP;
  struct
  {
    const char *label;
    long long n;
  } c[] = {
    { "decl frees name and init", 3 },
    { "decl without init", 2 },
    { "assign frees name and value", 4 },
    { "while frees cond and body", 5 },
    { "for frees var, bounds, step, guards, body", 10 },
    { "for without step and guards", 5 },
    { "return with value", 2 },
    { "bare return", 1 },
    { "expression statement", 4 },
  };
  for (size_t i = 0; i < sizeof c / sizeof c[0]; i++)
    {
      size_t b = live_allocs ();
      t_begin (c[i].label);
      ast_stmt_t *s = NULL;
      switch (i)
        {
        case 0: s = ast_var_decl (&ast, "x", false, VAL_INT, num (&ast, 1)); break;
        case 1: s = ast_var_decl (&ast, "x", true, VAL_INT, NULL); break;
        case 2: s = ast_assign (&ast, "x", id (&ast, "y")); break;
        case 3:
          s = ast_while (&ast, ast_bool_lit (&ast, true),
                         blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 1))));
          break;
        case 4:
          s = ast_for (&ast, "i", num (&ast, 0), num (&ast, 9), false,
                       num (&ast, 3),
                       blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 1))));
          ast_expr_list_append (&s->as.for_loop.guards, ast_bool_lit (&ast, true));
          ast_expr_list_append (&s->as.for_loop.guards, ast_bool_lit (&ast, false));
          break;
        case 5:
          s = ast_for (&ast, "i", num (&ast, 0), num (&ast, 9), true, NULL,
                       ast_block_new (&ast));
          break;
        case 6: s = ast_return (&ast, num (&ast, 1)); break;
        case 7: s = ast_return (&ast, NULL); break;
        case 8: s = ast_expr_stmt (&ast, ast_call (&ast, "g", ast_arglist_new (&ast))); break;
        }
      CHECK (s != NULL);
      EXPECT_INT (LIVE_SINCE (b), c[i].n);
      ast_stmt_free (s);
      EXPECT_INT (LIVE_SINCE (b), 0);
    }
  TEARDOWN;
}

static void
test_s9_block_free (void)
{
  SETUP;
  size_t base = live_allocs ();

  t_begin ("empty block");
  ast_block_free (ast_block_new (&ast));
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("block frees all 1000 statements");
  ast_block_t *b = ast_block_new (&ast);
  for (int i = 0; i < 1000; i++)
    ast_block_append (b, ast_assign (&ast, "x", num (&ast, i)));
  EXPECT_INT (LIVE_SINCE (base), 1 + 1000 * 3);
  ast_block_free (b);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("nested blocks 200 deep (while in while ...)");
  ast_block_t *inner = blk1 (&ast, ast_return (&ast, NULL));
  for (int i = 0; i < 200; i++)
    inner = blk1 (&ast, ast_while (&ast, ast_bool_lit (&ast, true), inner));
  ast_block_free (inner);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("ast_stmt_free does not follow ->next");
  ast_block_t *two = ast_block_new (&ast);
  ast_stmt_t *s1 = ast_return (&ast, NULL);
  ast_stmt_t *s2 = ast_assign (&ast, "keep", num (&ast, 1));
  ast_block_append (two, s1);
  ast_block_append (two, s2);
  two->first = s2;
  ast_stmt_free (s1);
  EXPECT_STR (s2->as.assign.name, "keep");
  ast_block_free (two);
  EXPECT_INT (LIVE_SINCE (base), 0);
  TEARDOWN;
}

static void
test_s9_list_chains (void)
{
  SETUP;
  size_t base = live_allocs ();

  t_begin ("ast_arglist_free frees the whole chain f(a)(b, c)()");
  ast_arglist_t *chain = NULL;
  ast_arglists_append (&chain, args (&ast, 1, id (&ast, "a")));
  ast_arglists_append (&chain, args (&ast, 2, num (&ast, 1), num (&ast, 2)));
  ast_arglists_append (&chain, ast_arglist_new (&ast));
  EXPECT_INT (LIVE_SINCE (base), 3 + 2 + 2);
  ast_arglist_free (chain);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("ast_arglist_free from the middle frees only the rest");
  chain = NULL;
  ast_arglist_t *first = args (&ast, 1, num (&ast, 1));
  ast_arglist_t *second = args (&ast, 1, num (&ast, 2));
  ast_arglists_append (&chain, first);
  ast_arglists_append (&chain, second);
  first->next = NULL;
  ast_arglist_free (second);
  EXPECT_INT (LIVE_SINCE (base), 2);
  ast_arglist_free (first);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("ast_paramlist_free frees lists and parameters");
  ast_paramlist_t *pl = NULL;
  for (int i = 0; i < 4; i++)
    {
      ast_paramlist_t *l = ast_paramlist_new (&ast);
      for (int j = 0; j < i; j++)
        ast_paramlist_append (l, ast_param_new (&ast, "p", VAL_DOUBLE));
      ast_paramlists_append (&pl, l);
    }
  EXPECT_INT (LIVE_SINCE (base), 4 + (0 + 1 + 2 + 3) * 2);
  ast_paramlist_free (pl);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("ast_param_free frees the name");
  ast_param_free (ast_param_new (&ast, "solo", VAL_INT));
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("guard list of 500 expressions");
  ast_stmt_t *f = ast_for (&ast, "i", num (&ast, 0), num (&ast, 1), true, NULL,
                           ast_block_new (&ast));
  for (int i = 0; i < 500; i++)
    ast_expr_list_append (&f->as.for_loop.guards, id (&ast, "g"));
  ast_stmt_free (f);
  EXPECT_INT (LIVE_SINCE (base), 0);
  TEARDOWN;
}

static void
test_s9_func_free (void)
{
  SETUP;
  size_t base = live_allocs ();

  t_begin ("function not added to the tree");
  ast_func_free (every_func (&ast, "loose"));
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("name, receiver, lists and body are freed");
  ast_func_t *f = ast_func_new (&ast, "m");
  f->receiver = ast_param_new (&ast, "v", VAL_STRING);
  f->body = blk1 (&ast, ast_expr_stmt (&ast, id (&ast, "v")));
  EXPECT_INT (LIVE_SINCE (base), 2 + 2 + 1 + 1 + 2);
  ast_func_free (f);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("ast_func_free does not follow ->next");
  ast_func_t *g = mkfunc (&ast, "g");
  ast_func_t *h = mkfunc (&ast, "h");
  ast.first_func = h;
  ast_func_free (g);
  EXPECT_STR (h->name, "h");
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);
}

static void
test_s9_deep_trees (void)
{
  SETUP;
  size_t base = live_allocs ();
  enum { DEPTH = 10000 };

  t_begin ("unary chain 10000 deep");
  ast_expr_t *e = num (&ast, 1);
  for (int i = 0; i < DEPTH; i++)
    e = ast_unary (&ast, i % 2 ? AST_UN_NEG : AST_UN_NOT, e);
  ast_expr_free (e);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("left-deep sum 1 + 2 + ... (10000 operators)");
  e = num (&ast, 0);
  for (int i = 1; i <= DEPTH; i++)
    e = ast_binary (&ast, AST_BIN_ADD, e, num (&ast, i));
  EXPECT_INT (LIVE_SINCE (base), 2 * DEPTH + 1);
  ast_expr_free (e);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("if inside if 300 deep, attached to the tree");
  ast_expr_t *cur = num (&ast, 0);
  for (int i = 0; i < 300; i++)
    cur = ast_if_expr (&ast, id (&ast, "c"),
                       blk1 (&ast, ast_expr_stmt (&ast, cur)),
                       blk1 (&ast, ast_expr_stmt (&ast, num (&ast, i))));
  ast_func_t *f = mkfunc (&ast, "deep");
  f->body = blk1 (&ast, ast_return (&ast, cur));
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);

  t_begin ("call nested in call 2000 deep: f(f(f(...)))");
  e = num (&ast, 1);
  for (int i = 0; i < 2000; i++)
    e = ast_call (&ast, "f", args (&ast, 1, e));
  ast_expr_free (e);
  EXPECT_INT (LIVE_SINCE (base), 0);
}

static void
test_s9_detached_while_tree_lives (void)
{
  SETUP;
  t_begin ("freeing a node outside the tree does not touch the tree");
  ast_func_t *f = mkfunc (&ast, "main");
  f->is_main = true;
  f->body = blk1 (&ast, ast_expr_stmt (&ast, ast_string_lit (&ast, "stay")));
  size_t with_tree = live_allocs ();
  ast_expr_t *loose = every_expr (&ast);
  ast_expr_free (loose);
  EXPECT_INT (live_allocs (), with_tree);
  EXPECT_STR (f->name, "main");
  EXPECT_STR (f->body->first->as.expr->as.str_val, "stay");

  t_begin ("strings of nodes are copies, the source can go away");
  char buf[] = "temporary";
  ast_expr_t *v = id (&ast, buf);
  memset (buf, 'X', sizeof buf - 1);
  EXPECT_STR (v->as.var.name, "temporary");
  ast_expr_free (v);
  TEARDOWN;
  EXPECT_INT (live_allocs (), with_tree - (2 + 1 + 1 + 2));
}

static void
test_s9_replace_subtree (void)
{
  SETUP;
  size_t base = live_allocs ();
  t_begin ("a pass replaces an init: free the old one, attach the new");
  ast_func_t *f = mkfunc (&ast, "f");
  ast_stmt_t *d = ast_var_decl (&ast, "x", false, VAL_DOUBLE,
                                ast_binary (&ast, AST_BIN_ADD, num (&ast, 1),
                                            num (&ast, 2)));
  f->body = blk1 (&ast, d);
  ast_expr_free (d->as.decl.init);
  d->as.decl.init = ast_double_lit (&ast, 3.0);
  EXPECT_DBL (d->as.decl.init->as.double_val, 3.0);

  t_begin ("an else block added later is freed with the if");
  ast_expr_t *i = ast_if_expr (&ast, id (&ast, "c"),
                               blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 1))),
                               NULL);
  ast_block_append (f->body, ast_expr_stmt (&ast, i));
  i->as.if_expr.else_blk = blk1 (&ast, ast_expr_stmt (&ast, num (&ast, 2)));
  ast_destroy (&ast);
  EXPECT_INT (LIVE_SINCE (base), 0);
}
#endif /* AST_STAGE >= 9 */

/* ------------------------------------------------------ test isolation --- */

/*
 * TDD: the suite has to RUN (and fail) even against an empty implementation.
 * An empty or half-written ast.c makes tests dereference NULL or loop
 * forever, so every group runs in its own child process: a crash or a
 * timeout is reported as a failed group and the remaining groups still run.
 * AST_TEST_NOFORK=1 runs everything in one process (valgrind, debugger).
 */
#undef RUN
#define RUN(fn) run_isolated (#fn, fn)

#define GROUP_TIMEOUT_SECONDS 10

static void
run_isolated (const char *name, void (*fn) (void))
{
  if (t_filter && !strstr (name, t_filter))
    return;
  int fd[2];
  if (getenv ("AST_TEST_NOFORK") != NULL || pipe (fd) != 0)
    {
      t_run_group (name, fn);
      track_sweep ();
      return;
    }
  fflush (stdout);
  pid_t pid = fork ();
  if (pid < 0)
    {
      close (fd[0]);
      close (fd[1]);
      t_run_group (name, fn);
      track_sweep ();
      return;
    }
  if (pid == 0)
    {
      close (fd[0]);
      alarm (GROUP_TIMEOUT_SECONDS);
      int c0 = t_cases, f0 = t_cases_failed;
      t_run_group (name, fn);
      int res[2] = { t_cases - c0, t_cases_failed - f0 };
      if (write (fd[1], res, sizeof res) != (ssize_t)sizeof res)
        _exit (2);
      _exit (0);
    }
  close (fd[1]);
  int res[2] = { 0, 0 };
  ssize_t n = read (fd[0], res, sizeof res);
  close (fd[0]);
  int status = 0;
  waitpid (pid, &status, 0);
  t_groups++;
  if (n == (ssize_t)sizeof res)
    {
      t_cases += res[0];
      t_cases_failed += res[1];
      if (res[1])
        t_groups_failed++;
      return;
    }
  t_cases++;
  t_cases_failed++;
  t_groups_failed++;
  if (WIFSIGNALED (status) && WTERMSIG (status) == SIGALRM)
    printf ("[ FAIL ] %s (timeout after %d s - endless loop?)\n", name,
            GROUP_TIMEOUT_SECONDS);
  else if (WIFSIGNALED (status))
    printf ("[ FAIL ] %s (crashed: signal %d)\n", name, WTERMSIG (status));
  else
    printf ("[ FAIL ] %s (child exited with status %d)\n", name,
            WEXITSTATUS (status));
  fflush (stdout);
}

int
main (int argc, char **argv)
{
  t_init (argc, argv);
#if AST_STAGE >= 1
  RUN (test_s1_init_destroy);
  RUN (test_s1_ownership_tracking);
  RUN (test_s1_strdup);
#endif
#if AST_STAGE >= 2
  RUN (test_s2_ownership_tracking);
  RUN (test_s2_node_memory);
  RUN (test_s2_many_nodes);
  RUN (test_s2_literal_int);
  RUN (test_s2_literal_double);
  RUN (test_s2_literal_string);
  RUN (test_s2_literal_unit_and_bool);
#endif
#if AST_STAGE >= 3
  RUN (test_s3_ownership_tracking);
  RUN (test_s3_semantic_slots);
  RUN (test_s3_var_expr);
  RUN (test_s3_unary_expr);
  RUN (test_s3_binary_expr);
  RUN (test_s3_expr_list);
#endif
#if AST_STAGE >= 4
  RUN (test_s4_ownership_tracking);
  RUN (test_s4_arglist_new);
  RUN (test_s4_semantic_slots);
  RUN (test_s4_arglists_chain);
  RUN (test_s4_call_expr);
  RUN (test_s4_member_expr);
#endif
#if AST_STAGE >= 5
  RUN (test_s5_ownership_tracking);
  RUN (test_s5_new_nodes);
  RUN (test_s5_semantic_slots);
  RUN (test_s5_block);
  RUN (test_s5_stmt_decl);
  RUN (test_s5_stmt_assign);
  RUN (test_s5_stmt_while);
  RUN (test_s5_stmt_for);
  RUN (test_s5_stmt_return_and_expr);
#endif
#if AST_STAGE >= 6
  RUN (test_s6_if_extras);
  RUN (test_s6_if_expr);
#endif
#if AST_STAGE >= 7
  RUN (test_s7_ownership_tracking);
  RUN (test_s7_new_objects_zeroed);
  RUN (test_s7_destroy_with_functions);
  RUN (test_s7_semantic_slots);
  RUN (test_s7_params);
  RUN (test_s7_paramlists_chain);
  RUN (test_s7_func_basic);
  RUN (test_s7_func_registration);
  RUN (test_s7_func_param_shapes);
#endif
#if AST_STAGE >= 8
  RUN (test_s8_shape_factorial);
  RUN (test_s8_shape_funexp);
  RUN (test_s8_shape_paramlists_calls);
  RUN (test_s8_shape_for_guards);
  RUN (test_s8_shape_extension_and_valmem);
  RUN (test_s8_shape_return_in_nested_blocks);
  RUN (test_s8_shape_big_program);
#endif
#if AST_STAGE >= 9
  RUN (test_s9_destroy_frees_everything);
  RUN (test_s9_free_null);
  RUN (test_s9_expr_free_each_kind);
  RUN (test_s9_expr_free_one_node);
  RUN (test_s9_stmt_free_each_kind);
  RUN (test_s9_block_free);
  RUN (test_s9_list_chains);
  RUN (test_s9_func_free);
  RUN (test_s9_deep_trees);
  RUN (test_s9_detached_while_tree_lives);
  RUN (test_s9_replace_subtree);
#endif
  return t_summary ("ast");
}

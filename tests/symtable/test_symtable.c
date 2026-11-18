/**
 * @file tests/symtable/test_symtable.c
 * @brief Unit tests for src/symtable (symtable.c / symtable.h), single file.
 *
 * Layout (search for the "====" banners):
 *   1. harness      - fork-per-test runner, ASSERT_* macros (TEST / FINDING)
 *   2. alloc hooks  - live-allocation counter + OOM injection (ld --wrap)
 *   3. helpers      - builtin spec table, fixtures, scope-stack snapshots, PRNG
 *   4. tests        - init, builtins, scopes, insert, find, buffers, memory,
 *                     parser-like scenarios, randomized model test
 *
 * No third-party dependency. See Makefile / README.md for how to run it.
 */
#define _GNU_SOURCE

/* <sys/wait.h> pulls in <signal.h>, whose POSIX stack_t clashes with the
 * project's stack_t (stack.h). We never use the POSIX one, so rename it while
 * the system headers are read. */
#define stack_t posix_stack_t_unused

/* ==========================================================================
 * 1. HARNESS (was symtest.h / symtest.c)
 * ========================================================================== */

/**
 * @file tests/symtable/symtest.h
 * @brief Tiny dependency-free unit-test harness for the symtable tests.
 *
 * Every TEST() runs in its own forked process, so a crash, an exit() inside
 * the code under test or an infinite loop (alarm) only fails that one test.
 * Code that is supposed to call exit() is checked with ASSERT_EXITS(code, {..}).
 *
 * FINDING() registers a test that asserts the *correct* behaviour of
 * something that is currently known to be broken in the implementation. A
 * failing FINDING is reported separately and does not make `make test` fail
 * (run with STRICT=1 to count them as failures). When the bug gets fixed the
 * test is reported as "FIXED" and can be turned into a plain TEST().
 */
#ifndef SYMTEST_H
#define SYMTEST_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

#define ST_FAIL_CODE 77  /* exit code of a process whose assertion failed   */
#define ST_RETURNS 200   /* exit code of ASSERT_EXITS block that returned   */

typedef void (*st_fn)(void);

void st_register(const char *group, const char *name, st_fn fn, int finding);
void st_count(void);
void st_fail(const char *file, int line, const char *fmt, ...)
    __attribute__((noreturn, format(printf, 3, 4)));
void st_fail_exit(const char *file, int line, const char *what, int expected,
                  int got) __attribute__((noreturn));
void st_child_setup(void);
/** _exit() that first flushes gcov data (when built with -DST_COVERAGE). */
void st_exit(int code) __attribute__((noreturn));
int st_wait(pid_t pid);

#define ST_DEFINE(g, n, f)                                                     \
  static void st_##g##_##n(void);                                              \
  __attribute__((constructor)) static void st_reg_##g##_##n(void) {            \
    st_register(#g, #n, st_##g##_##n, f);                                      \
  }                                                                            \
  static void st_##g##_##n(void)

#define TEST(g, n) ST_DEFINE(g, n, 0)
#define FINDING(g, n) ST_DEFINE(g, n, 1)

#define ASSERT(c)                                                              \
  do {                                                                         \
    st_count();                                                                \
    if (!(c))                                                                  \
      st_fail(__FILE__, __LINE__, "assertion failed: %s", #c);                 \
  } while (0)

#define ASSERT_EQ(a, b)                                                        \
  do {                                                                         \
    long long a_ = (long long)(a), b_ = (long long)(b);                        \
    st_count();                                                                \
    if (a_ != b_)                                                              \
      st_fail(__FILE__, __LINE__, "%s == %s  (got %lld, expected %lld)", #a,   \
              #b, a_, b_);                                                     \
  } while (0)

#define ASSERT_NULL(p)                                                         \
  do {                                                                         \
    const void *p_ = (const void *)(p);                                        \
    st_count();                                                                \
    if (p_ != NULL)                                                            \
      st_fail(__FILE__, __LINE__, "%s should be NULL (got %p)", #p, p_);       \
  } while (0)

#define ASSERT_NOT_NULL(p)                                                     \
  do {                                                                         \
    st_count();                                                                \
    if ((const void *)(p) == NULL)                                             \
      st_fail(__FILE__, __LINE__, "%s should not be NULL", #p);                \
  } while (0)

#define ASSERT_PTR_EQ(a, b)                                                    \
  do {                                                                         \
    const void *a_ = (const void *)(a), *b_ = (const void *)(b);               \
    st_count();                                                                \
    if (a_ != b_)                                                              \
      st_fail(__FILE__, __LINE__, "%s == %s  (got %p vs %p)", #a, #b, a_, b_); \
  } while (0)

#define ASSERT_PTR_NE(a, b)                                                    \
  do {                                                                         \
    const void *a_ = (const void *)(a), *b_ = (const void *)(b);               \
    st_count();                                                                \
    if (a_ == b_)                                                              \
      st_fail(__FILE__, __LINE__, "%s != %s  (both %p)", #a, #b, a_);          \
  } while (0)

#define ASSERT_STR_EQ(a, b)                                                    \
  do {                                                                         \
    const char *a_ = (a), *b_ = (b);                                           \
    st_count();                                                                \
    if (a_ == NULL || b_ == NULL || strcmp(a_, b_) != 0)                       \
      st_fail(__FILE__, __LINE__, "%s == %s  (got \"%s\", expected \"%s\")",   \
              #a, #b, a_ ? a_ : "(null)", b_ ? b_ : "(null)");                 \
  } while (0)

/* Run a block in a forked child; evaluates to its exit code (the code passed
 * to exit(), ST_RETURNS if the block finished normally, 1000+sig if killed). */
#define ST_RUN(...)                                                            \
  ({                                                                           \
    fflush(NULL);                                                              \
    pid_t st_p_ = fork();                                                      \
    if (st_p_ == 0) {                                                          \
      st_child_setup();                                                        \
      __VA_ARGS__;                                                             \
      st_exit(ST_RETURNS);                                                     \
    }                                                                          \
    st_wait(st_p_);                                                            \
  })

#define ASSERT_EXITS(expect, ...)                                              \
  do {                                                                         \
    int rc_ = ST_RUN(__VA_ARGS__);                                             \
    st_count();                                                                \
    if (rc_ != (expect))                                                       \
      st_fail_exit(__FILE__, __LINE__, #expect, (expect), rc_);                \
  } while (0)

#define ASSERT_RETURNS(...) ASSERT_EXITS(ST_RETURNS, __VA_ARGS__)

#endif

/* --- runner implementation --- */
/**
 * @file tests/symtable/symtest.c
 * @brief Test runner + helpers for symtest.h
 */
#include <fcntl.h>
#include <stdarg.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>

typedef struct {
  const char *group, *name;
  st_fn fn;
  int finding;
} st_case_t;

static st_case_t *cases;
static size_t ncases, capcases;
static struct {
  long asserts;
} *shared;

#ifdef ST_COVERAGE
extern void __gcov_dump(void);
#endif

void st_exit(int code) {
  fflush(NULL);
#ifdef ST_COVERAGE
  __gcov_dump();
#endif
  _exit(code);
}

void st_register(const char *group, const char *name, st_fn fn, int finding) {
  if (ncases == capcases) {
    capcases = capcases ? capcases * 2 : 256;
    cases = realloc(cases, capcases * sizeof *cases);
    if (!cases) {
      perror("realloc");
      exit(2);
    }
  }
  cases[ncases++] = (st_case_t){group, name, fn, finding};
}

void st_count(void) {
  if (shared)
    shared->asserts++;
}

void st_fail(const char *file, int line, const char *fmt, ...) {
  va_list ap;
  fprintf(stdout, "      %s:%d: ", file, line);
  va_start(ap, fmt);
  vfprintf(stdout, fmt, ap);
  va_end(ap);
  fprintf(stdout, "\n");
  st_exit(ST_FAIL_CODE);
}

static void describe(int rc, char *buf, size_t n) {
  if (rc >= 1000)
    snprintf(buf, n, "killed by signal %d (%s)", rc - 1000,
             strsignal(rc - 1000));
  else if (rc == ST_RETURNS)
    snprintf(buf, n, "returned normally (no exit() call)");
  else if (rc == ST_FAIL_CODE)
    snprintf(buf, n, "an assertion inside the block failed (see above)");
  else
    snprintf(buf, n, "exit code %d", rc);
}

void st_fail_exit(const char *file, int line, const char *what, int expected,
                  int got) {
  char a[96], b[96];
  describe(expected, a, sizeof a);
  describe(got, b, sizeof b);
  st_fail(file, line, "expected %s [%s], got %s", a, what, b);
}

void st_child_setup(void) {
  int fd = open("/dev/null", O_WRONLY);
  if (fd >= 0) {
    dup2(fd, 2);
    close(fd);
  }
  alarm(20);
}

int st_wait(pid_t pid) {
  int status = 0;
  if (waitpid(pid, &status, 0) < 0)
    return 1000;
  if (WIFEXITED(status))
    return WEXITSTATUS(status);
  if (WIFSIGNALED(status))
    return 1000 + WTERMSIG(status);
  return 1000;
}

static int matches(const st_case_t *c, int nf, char **filters) {
  if (nf == 0)
    return 1;
  char full[256];
  snprintf(full, sizeof full, "%s.%s", c->group, c->name);
  for (int i = 0; i < nf; i++)
    if (strstr(full, filters[i]))
      return 1;
  return 0;
}

int main(int argc, char **argv) {
  int verbose = 0, list = 0, nf = 0;
  char **filters = calloc((size_t)argc, sizeof *filters);
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-v"))
      verbose = 1;
    else if (!strcmp(argv[i], "-l"))
      list = 1;
    else
      filters[nf++] = argv[i];
  }
  const char *strict_env = getenv("STRICT");
  int strict = strict_env && *strict_env && *strict_env != '0';

  shared = mmap(NULL, sizeof *shared, PROT_READ | PROT_WRITE,
                MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (shared == MAP_FAILED) {
    perror("mmap");
    return 2;
  }

  size_t pass = 0, fail = 0, selected = 0, f_open = 0, f_fixed = 0;
  struct timespec t0, t1;
  clock_gettime(CLOCK_MONOTONIC, &t0);

  for (size_t i = 0; i < ncases; i++) {
    const st_case_t *c = &cases[i];
    if (!matches(c, nf, filters))
      continue;
    if (list) {
      printf("%s.%s%s\n", c->group, c->name, c->finding ? "  [FINDING]" : "");
      continue;
    }
    selected++;
    fflush(NULL);
    pid_t pid = fork();
    if (pid == 0) {
      alarm(60);
      c->fn();
      st_exit(0);
    }
    int rc = st_wait(pid);
    int ok = (rc == 0);
    char why[128] = "";
    if (!ok && rc != ST_FAIL_CODE)
      describe(rc, why, sizeof why);

    if (c->finding) {
      if (ok) {
        f_fixed++;
        printf("[FIXED ] %s.%s  (finding no longer reproduces)\n", c->group,
               c->name);
      } else {
        f_open++;
        printf("[FINDNG] %s.%s%s%s\n", c->group, c->name, *why ? "  -> " : "",
               why);
      }
    } else if (ok) {
      pass++;
      if (verbose)
        printf("[ ok   ] %s.%s\n", c->group, c->name);
    } else {
      fail++;
      printf("[FAIL  ] %s.%s%s%s\n", c->group, c->name, *why ? "  -> " : "",
             why);
    }
  }
  if (list)
    return 0;

  clock_gettime(CLOCK_MONOTONIC, &t1);
  double secs = (double)(t1.tv_sec - t0.tv_sec) +
                (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;
  printf("\n== %zu tests, %ld assertions, %.2fs: %zu passed, %zu failed",
         selected, shared->asserts, secs, pass, fail);
  printf("; findings: %zu open, %zu fixed ==\n", f_open, f_fixed);
  return (fail || (strict && f_open)) ? 1 : 0;
}

/* ==========================================================================
 * 2. ALLOCATION HOOKS (was alloc_hooks.h / alloc_hooks.c)
 * ========================================================================== */

/**
 * @file tests/symtable/alloc_hooks.h
 * @brief malloc/calloc/realloc/free/strdup wrappers (linked with ld --wrap):
 *        live-allocation counter for leak checks and one-shot OOM injection.
 */
#ifndef ALLOC_HOOKS_H
#define ALLOC_HOOKS_H

/** Number of allocations made through the wrappers and not freed yet. */
long ah_live(void);

/** Make the (n+1)-th allocation from now fail once (0 = the very next one).
 *  Pass -1 to disable. */
void ah_fail_after(long n);

/** Total number of allocation calls so far (to learn how many a scenario
 *  needs, e.g. for "fail at every single allocation" loops). */
long ah_total(void);

#endif

/**
 * @file tests/symtable/alloc_hooks.c
 * @brief See alloc_hooks.h. Needs -Wl,--wrap=malloc,calloc,realloc,free,strdup
 */
#include <stdlib.h>
#include <string.h>

void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t s);
void *__real_realloc(void *p, size_t n);
void __real_free(void *p);
char *__real_strdup(const char *s);

static long g_live, g_total, g_fail_after = -1;

static int should_fail(void) {
  g_total++;
  if (g_fail_after < 0)
    return 0;
  if (g_fail_after == 0) {
    g_fail_after = -1;
    return 1;
  }
  g_fail_after--;
  return 0;
}

long ah_live(void) { return g_live; }
long ah_total(void) { return g_total; }
void ah_fail_after(long n) { g_fail_after = n; }

void *__wrap_malloc(size_t n) {
  if (should_fail())
    return NULL;
  void *p = __real_malloc(n);
  if (p)
    g_live++;
  return p;
}

void *__wrap_calloc(size_t n, size_t s) {
  if (should_fail())
    return NULL;
  void *p = __real_calloc(n, s);
  if (p)
    g_live++;
  return p;
}

void *__wrap_realloc(void *p, size_t n) {
  if (should_fail())
    return NULL;
  if (p && n == 0) { /* glibc: behaves like free() */
    g_live--;
    return __real_realloc(p, n);
  }
  void *q = __real_realloc(p, n);
  if (q && !p)
    g_live++;
  return q;
}

void __wrap_free(void *p) {
  if (p)
    g_live--;
  __real_free(p);
}

char *__wrap_strdup(const char *s) {
  if (should_fail())
    return NULL;
  char *p = __real_strdup(s);
  if (p)
    g_live++;
  return p;
}

/* ==========================================================================
 * 3. HELPERS (was common.h / common.c / t_main.c)
 * ========================================================================== */

/**
 * @file tests/symtable/common.h
 * @brief Shared helpers for the symtable test files.
 */
#ifndef COMMON_H
#define COMMON_H

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef stack_t
#include "symtable/symtable.h"
/* Globals the production code expects from parser.c (see ENTERSCOPE() etc.) */
extern symtable_t *symtable;
extern int main_count;

typedef struct {
  const char *name;
  val_type_t ret;
  int pc;
  val_type_t pt[3];
  const char *pn[3];
} builtin_spec_t;

#define N_BUILTINS 11
extern const builtin_spec_t BUILTINS[N_BUILTINS];

#define N_VAL_TYPES 7
extern const val_type_t ALL_VAL_TYPES[N_VAL_TYPES];

/** Stable, distinct identifiers "id0", "id1", ... (valid until process exit). */
const char *nm(int i);
#define NM_POOL 8192

/** symtable_init() that fails the test when it returns NULL. */
symtable_t *fresh(void);

sym_data_t var_data(val_type_t type, bool modifiable, int id);
sym_data_t func_data(val_type_t ret, int param_count);

/** insert_symbol() of a variable; fails the test if the insert is refused. */
void ins_var(symtable_t *st, const char *key, val_type_t type, bool modifiable,
             int id);

size_t depth(symtable_t *st);

/** Opens n nested scopes (fails the test on error). */
void push_scopes(symtable_t *st, int n);

/** Copy of the scope stack (bottom..top) to compare before/after an operation.
 *  Returns number of scopes; out must have room for max entries. */
size_t stack_snapshot(symtable_t *st, void **out, size_t max);
bool stack_matches(symtable_t *st, void *const *snap, size_t n);

/** Small deterministic PRNG for the model-based tests. */
unsigned long long rng_next(unsigned long long *state);

#endif

const builtin_spec_t BUILTINS[N_BUILTINS] = {
    {"readLine", VAL_STRING, 0, {0, 0, 0}, {NULL, NULL, NULL}},
    {"readInt", VAL_INT, 0, {0, 0, 0}, {NULL, NULL, NULL}},
    {"readDouble", VAL_DOUBLE, 0, {0, 0, 0}, {NULL, NULL, NULL}},
    {"print", VAL_UNIT, 1, {VAL_ANY, 0, 0}, {"value", NULL, NULL}},
    {"toStr", VAL_STRING, 1, {VAL_ANY, 0, 0}, {"value", NULL, NULL}},
    {"toInt", VAL_INT, 1, {VAL_DOUBLE, 0, 0}, {"value", NULL, NULL}},
    {"strLength", VAL_INT, 1, {VAL_STRING, 0, 0}, {"value", NULL, NULL}},
    {"subStr",
     VAL_STRING,
     3,
     {VAL_STRING, VAL_INT, VAL_INT},
     {"value", "start", "end"}},
    {"ord", VAL_INT, 2, {VAL_STRING, VAL_INT, 0}, {"value", "index", NULL}},
    {"chr", VAL_STRING, 1, {VAL_INT, 0, 0}, {"code", NULL, NULL}},
    {"readBoolean", VAL_BOOLEAN, 0, {0, 0, 0}, {NULL, NULL, NULL}}, // BOOLTHEN
};

const val_type_t ALL_VAL_TYPES[N_VAL_TYPES] = {
    VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN,
    VAL_UNIT, VAL_UNKNOWN, VAL_ANY};

const char *nm(int i) {
  static char pool[NM_POOL][12];
  static int ready;
  if (!ready) {
    for (int k = 0; k < NM_POOL; k++)
      snprintf(pool[k], sizeof pool[k], "id%d", k);
    ready = 1;
  }
  return pool[i];
}

symtable_t *fresh(void) {
  symtable_t *st = symtable_init();
  ASSERT_NOT_NULL(st);
  return st;
}

sym_data_t var_data(val_type_t type, bool modifiable, int id) {
  sym_data_t d;
  memset(&d, 0, sizeof d);
  d.kind = SYM_VAR;
  d.details.var.type = type;
  d.details.var.is_modifiable = modifiable;
  d.details.var.is_param = false;
  d.details.var.unique_id = id;
  return d;
}

sym_data_t func_data(val_type_t ret, int param_count) {
  sym_data_t d;
  memset(&d, 0, sizeof d);
  d.kind = SYM_FUNC;
  d.details.func.ret_type = ret;
  d.details.func.ret_valid = true;
  d.details.func.explicit_ret = true;
  d.details.func.param_count = param_count;
  d.details.func.is_defined = true;
  return d;
}

void ins_var(symtable_t *st, const char *key, val_type_t type, bool modifiable,
             int id) {
  sym_data_t d = var_data(type, modifiable, id);
  ASSERT_PTR_EQ(insert_symbol(st, key, &d), st);
}

size_t depth(symtable_t *st) { return stack_stored_cnt(st->stack_ptr); }

void push_scopes(symtable_t *st, int n) {
  for (int i = 0; i < n; i++)
    ASSERT_PTR_EQ(enter_scope(st), st);
}

size_t stack_snapshot(symtable_t *st, void **out, size_t max) {
  size_t n = st->stack_ptr->top;
  for (size_t i = 0; i < n && i < max; i++)
    out[i] = st->stack_ptr->val_ptr[i];
  return n;
}

bool stack_matches(symtable_t *st, void *const *snap, size_t n) {
  if (st->stack_ptr->top != n)
    return false;
  for (size_t i = 0; i < n; i++)
    if (st->stack_ptr->val_ptr[i] != snap[i])
      return false;
  return true;
}

unsigned long long rng_next(unsigned long long *s) {
  /* xorshift64* */
  unsigned long long x = *s ? *s : 0x9E3779B97F4A7C15ull;
  x ^= x >> 12;
  x ^= x << 25;
  x ^= x >> 27;
  *s = x;
  return x * 0x2545F4914F6CDD1Dull;
}

/* Definitions the production code expects from parser.c. */
symtable_t *symtable;
int main_count;

/* ==========================================================================
 * TESTS 4a. symtable_init / destroy_symtable / get_global_scope
 * ========================================================================== */

/* symtable_init, destroy_symtable, get_global_scope */
TEST(init, returns_non_null) { ASSERT_NOT_NULL(symtable_init()); }

TEST(init, has_stack_and_global_scope) {
  symtable_t *st = fresh();
  ASSERT_NOT_NULL(st->stack_ptr);
  ASSERT_NOT_NULL(st->global_scope);
}

TEST(init, starts_with_exactly_one_scope) {
  symtable_t *st = fresh();
  ASSERT_EQ(depth(st), 1);
}

TEST(init, global_scope_is_stack_top) {
  symtable_t *st = fresh();
  ASSERT_PTR_EQ(stack_get_top(st->stack_ptr), st->global_scope);
}

TEST(init, global_scope_is_bottom_of_stack) {
  symtable_t *st = fresh();
  ASSERT_PTR_EQ(st->stack_ptr->val_ptr[0], st->global_scope);
}

TEST(init, global_scope_holds_exactly_the_builtins) {
  symtable_t *st = fresh();
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(init, two_symtables_are_independent) {
  symtable_t *a = fresh(), *b = fresh();
  ASSERT_PTR_NE(a, b);
  ASSERT_PTR_NE(a->global_scope, b->global_scope);
  ASSERT_PTR_NE(a->stack_ptr, b->stack_ptr);
  ins_var(a, "only_in_a", VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_symbol(a, "only_in_a"));
  ASSERT_NULL(find_symbol(b, "only_in_a"));
  push_scopes(b, 3);
  ASSERT_EQ(depth(a), 1);
  ASSERT_EQ(depth(b), 4);
}

TEST(init, builtins_of_two_symtables_are_separate_objects) {
  symtable_t *a = fresh(), *b = fresh();
  sym_data_t *pa = find_function(a, "print"), *pb = find_function(b, "print");
  ASSERT_NOT_NULL(pa);
  ASSERT_NOT_NULL(pb);
  ASSERT_PTR_NE(pa, pb);
  pa->details.func.ret_type = VAL_INT; /* must not leak into the other table */
  ASSERT_EQ(pb->details.func.ret_type, VAL_UNIT);
}

TEST(init, repeated_init_destroy_1000_times) {
  for (int i = 0; i < 1000; i++) {
    symtable_t *st = fresh();
    ASSERT_EQ(depth(st), 1);
    destroy_symtable(st);
  }
}

TEST(init, init_destroy_with_activity_100_times) {
  for (int i = 0; i < 100; i++) {
    symtable_t *st = fresh();
    push_scopes(st, 5);
    for (int k = 0; k < 20; k++)
      ins_var(st, nm(k), VAL_INT, true, k);
    ASSERT_NOT_NULL(find_symbol(st, "id7"));
    destroy_symtable(st);
  }
}

TEST(init, survives_oom_at_every_allocation) {
  /* learn how many allocations a normal init needs, then fail each of them */
  long before = ah_total();
  symtable_t *probe = fresh();
  long needed = ah_total() - before;
  destroy_symtable(probe);
  ASSERT(needed > 10);
  for (long n = 0; n < needed + 3; n++) {
    int rc = ST_RUN({
      ah_fail_after(n);
      symtable_t *s = symtable_init();
      /* either a clean NULL, or (fault was beyond the last alloc) a table */
      if (s != NULL && find_function(s, "print") == NULL)
        st_exit(ST_FAIL_CODE);
    });
    /* clean failure = NULL return or exit(INTERN_ERR); never a crash */
    if (rc != ST_RETURNS && rc != INTERN_ERR)
      st_fail(__FILE__, __LINE__, "OOM at allocation #%ld -> rc=%d", n, rc);
  }
}

/* ---------------------------------------------------------------- destroy */

TEST(destroy, null_is_safe) { ASSERT_RETURNS({ destroy_symtable(NULL); }); }

TEST(destroy, fresh_table) { destroy_symtable(fresh()); }

TEST(destroy, with_open_scopes) {
  symtable_t *st = fresh();
  push_scopes(st, 10);
  ins_var(st, "x", VAL_INT, true, 1);
  destroy_symtable(st);
}

TEST(destroy, with_open_scopes_beyond_stack_capacity) {
  symtable_t *st = fresh();
  push_scopes(st, INITIALCAPACITY + 50);
  destroy_symtable(st);
}

TEST(destroy, after_leaving_every_scope) {
  symtable_t *st = fresh();
  push_scopes(st, 4);
  for (int i = 0; i < 4; i++)
    ASSERT_NOT_NULL(leave_scope(st));
  destroy_symtable(st);
}

TEST(destroy, frees_all_scopes_and_symbols) {
  /* Compares against an empty table, so the builtin param arrays (see
   * destroy.frees_builtin_parameter_arrays) do not matter here. */
  long b0 = ah_live();
  destroy_symtable(fresh());
  long empty_leak = ah_live() - b0;

  b0 = ah_live();
  symtable_t *st = fresh();
  push_scopes(st, 30);
  for (int i = 0; i < 200; i++)
    ins_var(st, nm(i), VAL_INT, true, i);
  destroy_symtable(st);
  ASSERT_EQ(ah_live() - b0, empty_leak);
}

TEST(destroy, leak_is_limited_to_the_known_builtin_parameter_arrays) {
  /* regression guard for the open finding below: nothing *else* may leak
   * (scope stack, scope tables, symbol blocks). 24 = param_names[] + names +
   * param_types[] of the 7 builtins that take parameters. */
  long b0 = ah_live();
  destroy_symtable(fresh());
  ASSERT(ah_live() - b0 <= 24);
  b0 = ah_live();
  symtable_t *st = fresh();
  push_scopes(st, 12);
  for (int i = 0; i < 100; i++)
    ins_var(st, nm(i), VAL_INT, true, i);
  destroy_symtable(st);
  ASSERT(ah_live() - b0 <= 24);
}

FINDING(destroy, frees_builtin_parameter_arrays) {
  /* symtable_init() mallocs param_names[] (+ every name) and param_types[]
   * for the 7 builtins with parameters; destroy_symtable() only frees the
   * sym_data_t blocks, so 24 allocations stay behind per symtable. */
  long b0 = ah_live();
  destroy_symtable(fresh());
  ASSERT_EQ(ah_live() - b0, 0);
}

/* ------------------------------------------------------ get_global_scope */

TEST(global_scope, null_symtable) { ASSERT_NULL(get_global_scope(NULL)); }

TEST(global_scope, returns_the_global_scope) {
  symtable_t *st = fresh();
  ASSERT_PTR_EQ(get_global_scope(st), st->global_scope);
  ASSERT_PTR_EQ(get_global_scope(st), st->stack_ptr->val_ptr[0]);
}

TEST(global_scope, unchanged_by_enter_and_leave) {
  symtable_t *st = fresh();
  htab_t *g = get_global_scope(st);
  push_scopes(st, 5);
  ASSERT_PTR_EQ(get_global_scope(st), g);
  ASSERT_PTR_NE(stack_get_top(st->stack_ptr), g);
  for (int i = 0; i < 5; i++)
    leave_scope(st);
  ASSERT_PTR_EQ(get_global_scope(st), g);
  ASSERT_PTR_EQ(stack_get_top(st->stack_ptr), g);
}

/* ==========================================================================
 * TESTS 4b. builtin functions
 * ========================================================================== */

/* Builtin functions (spec section 4) */
static void check_builtin(const builtin_spec_t *b) {
  symtable_t *st = fresh();
  sym_data_t *d = find_function(st, (char *)b->name);
  ASSERT_NOT_NULL(d);
  ASSERT_EQ(d->kind, SYM_FUNC);
  const func_info_t *f = &d->details.func;
  ASSERT_EQ(f->ret_type, b->ret);
  ASSERT_EQ(f->param_count, b->pc);
  ASSERT(f->is_builtin);
  ASSERT(f->is_defined);
  ASSERT(!f->is_main);
  ASSERT(f->explicit_ret);
  ASSERT(f->ret_valid);
  for (int i = 0; i < b->pc; i++) {
    ASSERT_NOT_NULL(f->param_types);
    ASSERT_NOT_NULL(f->param_names);
    ASSERT_EQ(f->param_types[i], b->pt[i]);
    ASSERT_NOT_NULL(f->param_names[i]);
    ASSERT_STR_EQ(f->param_names[i], b->pn[i]);
  }
  /* all three lookup paths agree */
  ASSERT_PTR_EQ(find_local(st, b->name), d);
  ASSERT_PTR_EQ(find_symbol(st, b->name), d);
}

#define BUILTIN_TEST(idx, id)                                                  \
  TEST(builtin, id) { check_builtin(&BUILTINS[idx]); }

BUILTIN_TEST(0, readLine)
BUILTIN_TEST(1, readInt)
BUILTIN_TEST(2, readDouble)
BUILTIN_TEST(3, print)
BUILTIN_TEST(4, toStr)
BUILTIN_TEST(5, toInt)
BUILTIN_TEST(6, strLength)
BUILTIN_TEST(7, subStr)
BUILTIN_TEST(8, ord)
BUILTIN_TEST(9, chr)
BUILTIN_TEST(10, readBoolean)

TEST(builtin, table_in_test_matches_spec_names) {
  /* guards the test data itself against typos */
  const char *spec[] = {"readLine", "readInt",   "readDouble", "print", "toStr",
                        "toInt",    "strLength", "subStr",     "ord",   "chr",
                        "readBoolean"};
  for (int i = 0; i < N_BUILTINS; i++)
    ASSERT_STR_EQ(BUILTINS[i].name, spec[i]);
}

TEST(builtin, parameter_names_are_unique_per_function) {
  symtable_t *st = fresh();
  for (int i = 0; i < N_BUILTINS; i++) {
    func_info_t *f = &find_function(st, (char *)BUILTINS[i].name)->details.func;
    for (int a = 0; a < f->param_count; a++)
      for (int b = a + 1; b < f->param_count; b++)
        ASSERT(strcmp(f->param_names[a], f->param_names[b]) != 0);
  }
}

TEST(builtin, names_are_case_sensitive) {
  symtable_t *st = fresh();
  const char *wrong[] = {"Print",     "PRINT",     "readint",  "READINT",
                         "ReadInt",   "readline",  "readLINE", "strlength",
                         "StrLength", "substr",    "SubStr",   "ORD",
                         "Chr",       "tostr",     "toint",    "readdouble",
                         "ToStr",     "ToInt"};
  for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
    ASSERT_NULL(find_symbol(st, wrong[i]));
    ASSERT_NULL(find_function(st, (char *)wrong[i]));
  }
}

TEST(builtin, similar_non_builtin_names_not_found) {
  symtable_t *st = fresh();
  const char *no[] = {"main",   "println",  "length", "substring", "readln",
                      "toString", "Ifj",    "ifj26",  "pri",       "printt",
                      "read",   "readIn",   "str",    "ord1",      "chr_",
                      "",       " print",   "print "};
  for (size_t i = 0; i < sizeof no / sizeof *no; i++)
    ASSERT_NULL(find_symbol(st, no[i]));
}

TEST(builtin, present_in_global_scope_only) {
  symtable_t *st = fresh();
  push_scopes(st, 2);
  for (int i = 0; i < N_BUILTINS; i++) {
    ASSERT_NULL(find_local(st, BUILTINS[i].name));
    ASSERT_NOT_NULL(find_symbol(st, BUILTINS[i].name));
    ASSERT_NOT_NULL(find_function(st, (char *)BUILTINS[i].name));
  }
}

TEST(builtin, cannot_be_redefined_in_global_scope) {
  symtable_t *st = fresh();
  for (int i = 0; i < N_BUILTINS; i++) {
    sym_data_t before = *find_function(st, (char *)BUILTINS[i].name);
    sym_data_t user = func_data(VAL_INT, 0);
    ASSERT_NULL(insert_symbol(st, BUILTINS[i].name, &user)); /* -> error 4 */
    sym_data_t *after = find_function(st, (char *)BUILTINS[i].name);
    ASSERT(memcmp(&before, after, sizeof before) == 0);
  }
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(builtin, cannot_be_redefined_by_a_global_variable) {
  symtable_t *st = fresh();
  sym_data_t v = var_data(VAL_INT, true, 1);
  ASSERT_NULL(insert_symbol(st, "print", &v));
  ASSERT_EQ(find_function(st, "print")->kind, SYM_FUNC);
}

TEST(builtin, can_be_shadowed_by_local_variable) {
  symtable_t *st = fresh();
  push_scopes(st, 1);
  ins_var(st, "print", VAL_INT, false, 42);
  sym_data_t *s = find_symbol(st, "print");
  ASSERT_NOT_NULL(s);
  ASSERT_EQ(s->kind, SYM_VAR);
  ASSERT_EQ(s->details.var.unique_id, 42);
  /* find_function looks in the global scope only: still the builtin */
  sym_data_t *f = find_function(st, "print");
  ASSERT_NOT_NULL(f);
  ASSERT(f->details.func.is_builtin);
  leave_scope(st);
  ASSERT_EQ(find_symbol(st, "print")->kind, SYM_FUNC);
}

TEST(builtin, pointers_stay_valid_while_table_grows) {
  symtable_t *st = fresh();
  sym_data_t *p = find_function(st, "subStr");
  for (int i = 0; i < 500; i++)
    ins_var(st, nm(i), VAL_INT, true, i);
  ASSERT_PTR_EQ(find_function(st, "subStr"), p);
  ASSERT_STR_EQ(p->details.func.param_names[2], "end");
}

TEST(builtin, modification_through_pointer_persists) {
  symtable_t *st = fresh();
  find_function(st, "print")->details.func.is_defined = false;
  ASSERT(!find_function(st, "print")->details.func.is_defined);
  ASSERT(!find_symbol(st, "print")->details.func.is_defined);
}

TEST(builtin, reinserting_builtins_does_not_change_table) {
  symtable_t *st = fresh();
  insert_builtin_functions(st);
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
  for (int i = 0; i < N_BUILTINS; i++) {
    sym_data_t *d = find_function(st, (char *)BUILTINS[i].name);
    ASSERT_NOT_NULL(d);
    ASSERT_EQ(d->details.func.param_count, BUILTINS[i].pc);
    ASSERT_EQ(d->details.func.ret_type, BUILTINS[i].ret);
  }
}

FINDING(builtin, reinserting_builtins_does_not_leak) {
  /* insert_builtin_function() mallocs the parameter arrays *before* it knows
   * whether insert_symbol() accepts the symbol; on a duplicate they leak. */
  symtable_t *st = fresh();
  long b0 = ah_live();
  insert_builtin_functions(st);
  ASSERT_EQ(ah_live() - b0, 0);
}


/* ==========================================================================
 * TESTS 4c. enter_scope / leave_scope / macros
 * ========================================================================== */

/* enter_scope / leave_scope and the ENTERSCOPE/LEAVESCOPE/MAINCNTAFTERPARSE macros */
/* ------------------------------------------------------------ enter_scope */

TEST(enter, null_symtable) { ASSERT_NULL(enter_scope(NULL)); }

TEST(enter, returns_same_symtable) {
  symtable_t *st = fresh();
  ASSERT_PTR_EQ(enter_scope(st), st);
}

TEST(enter, increases_depth_by_one) {
  symtable_t *st = fresh();
  for (size_t i = 2; i < 12; i++) {
    enter_scope(st);
    ASSERT_EQ(depth(st), i);
  }
}

TEST(enter, new_scope_is_empty_and_distinct_from_global) {
  symtable_t *st = fresh();
  enter_scope(st);
  htab_t *top = stack_get_top(st->stack_ptr);
  ASSERT_NOT_NULL(top);
  ASSERT_PTR_NE(top, st->global_scope);
  ASSERT_EQ(top->stored_cnt, 0);
}

TEST(enter, keeps_global_scope_pointer_and_content) {
  symtable_t *st = fresh();
  htab_t *g = st->global_scope;
  push_scopes(st, 3);
  ASSERT_PTR_EQ(st->global_scope, g);
  ASSERT_EQ(g->stored_cnt, N_BUILTINS);
}

TEST(enter, every_scope_is_a_separate_table) {
  symtable_t *st = fresh();
  push_scopes(st, 50);
  for (size_t i = 0; i < depth(st); i++)
    for (size_t j = i + 1; j < depth(st); j++)
      ASSERT_PTR_NE(st->stack_ptr->val_ptr[i], st->stack_ptr->val_ptr[j]);
}

TEST(enter, new_scope_does_not_see_outer_symbols_locally) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 1);
  enter_scope(st);
  ASSERT_NULL(find_local(st, "x"));
  ASSERT_NOT_NULL(find_symbol(st, "x"));
}

#define DEPTH_TEST(n)                                                          \
  TEST(enter, depth_##n) {                                                     \
    symtable_t *st = fresh();                                                  \
    push_scopes(st, n);                                                        \
    ASSERT_EQ(depth(st), (n) + 1);                                             \
    ins_var(st, "deep", VAL_STRING, true, n);                                  \
    ASSERT_EQ(find_local(st, "deep")->details.var.unique_id, n);               \
    for (int i = 0; i < (n); i++)                                              \
      ASSERT_PTR_EQ(leave_scope(st), st);                                      \
    ASSERT_EQ(depth(st), 1);                                                   \
    ASSERT_NULL(find_symbol(st, "deep"));                                      \
    ASSERT_NULL(leave_scope(st));                                              \
  }

DEPTH_TEST(1)
DEPTH_TEST(2)
DEPTH_TEST(7)
DEPTH_TEST(100)
DEPTH_TEST(511) /* scope stack: initial capacity 512 -> exactly full */
DEPTH_TEST(512) /* one past the initial capacity: stack must grow */
DEPTH_TEST(513)
DEPTH_TEST(1100) /* grows twice */

TEST(enter, oom_is_reported_not_crashed) {
  for (long n = 0; n < 4; n++) {
    int rc = ST_RUN({
      symtable_t *s = fresh();
      ah_fail_after(n);
      symtable_t *r = enter_scope(s);
      if (r != NULL && r != s)
        st_exit(ST_FAIL_CODE);
    });
    if (rc != ST_RETURNS && rc != INTERN_ERR)
      st_fail(__FILE__, __LINE__, "OOM at alloc %ld -> rc=%d", n, rc);
  }
}

/* ------------------------------------------------------------ leave_scope */

TEST(leave, null_symtable) { ASSERT_NULL(leave_scope(NULL)); }

TEST(leave, global_scope_cannot_be_left) {
  symtable_t *st = fresh();
  ASSERT_NULL(leave_scope(st));
}

TEST(leave, global_scope_cannot_be_left_repeatedly) {
  symtable_t *st = fresh();
  for (int i = 0; i < 20; i++)
    ASSERT_NULL(leave_scope(st));
  ASSERT_EQ(depth(st), 1);
}

TEST(leave, failed_leave_keeps_global_scope_intact) {
  symtable_t *st = fresh();
  htab_t *g = st->global_scope;
  ASSERT_NULL(leave_scope(st));
  ASSERT_PTR_EQ(stack_get_top(st->stack_ptr), g);
  ASSERT_EQ(g->stored_cnt, N_BUILTINS);
  for (int i = 0; i < N_BUILTINS; i++)
    ASSERT_NOT_NULL(find_function(st, (char *)BUILTINS[i].name));
  /* and the table still works afterwards */
  ins_var(st, "after", VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_local(st, "after"));
}

TEST(leave, returns_same_symtable) {
  symtable_t *st = fresh();
  enter_scope(st);
  ASSERT_PTR_EQ(leave_scope(st), st);
}

TEST(leave, decreases_depth_by_one) {
  symtable_t *st = fresh();
  push_scopes(st, 8);
  for (size_t i = 8; i >= 1; i--) {
    ASSERT_EQ(depth(st), i + 1);
    leave_scope(st);
  }
  ASSERT_EQ(depth(st), 1);
}

TEST(leave, restores_previous_top) {
  symtable_t *st = fresh();
  htab_t *tops[6];
  for (int i = 0; i < 6; i++) {
    enter_scope(st);
    tops[i] = stack_get_top(st->stack_ptr);
  }
  for (int i = 4; i >= 0; i--) {
    leave_scope(st);
    ASSERT_PTR_EQ(stack_get_top(st->stack_ptr), tops[i]);
  }
  leave_scope(st);
  ASSERT_PTR_EQ(stack_get_top(st->stack_ptr), st->global_scope);
}

TEST(leave, removes_symbols_of_left_scope) {
  symtable_t *st = fresh();
  enter_scope(st);
  ins_var(st, "tmp", VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_symbol(st, "tmp"));
  leave_scope(st);
  ASSERT_NULL(find_symbol(st, "tmp"));
  ASSERT_NULL(find_local(st, "tmp"));
}

TEST(leave, outer_symbols_survive) {
  symtable_t *st = fresh();
  ins_var(st, "outer", VAL_INT, true, 1);
  enter_scope(st);
  ins_var(st, "inner", VAL_INT, true, 2);
  leave_scope(st);
  sym_data_t *o = find_local(st, "outer");
  ASSERT_NOT_NULL(o);
  ASSERT_EQ(o->details.var.unique_id, 1);
}

TEST(leave, reentering_gives_a_fresh_empty_scope) {
  symtable_t *st = fresh();
  for (int round = 0; round < 50; round++) {
    enter_scope(st);
    ASSERT_NULL(find_local(st, "x")); /* nothing from earlier rounds */
    ASSERT_EQ(((htab_t *)stack_get_top(st->stack_ptr))->stored_cnt, 0);
    ins_var(st, "x", VAL_INT, true, round);
    leave_scope(st);
  }
}

TEST(leave, one_more_than_entered_fails) {
  symtable_t *st = fresh();
  push_scopes(st, 3);
  for (int i = 0; i < 3; i++)
    ASSERT_NOT_NULL(leave_scope(st));
  ASSERT_NULL(leave_scope(st));
  ASSERT_EQ(depth(st), 1);
}

TEST(leave, enter_leave_balanced_10000_times) {
  symtable_t *st = fresh();
  for (int i = 0; i < 10000; i++) {
    ASSERT_NOT_NULL(enter_scope(st));
    ASSERT_NOT_NULL(leave_scope(st));
  }
  ASSERT_EQ(depth(st), 1);
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(leave, interleaved_enter_leave_pattern) {
  symtable_t *st = fresh();
  /* + + - + + - - + - - -  (last one would leave global) */
  const char *pat = "++-++--+---";
  size_t d = 1;
  for (const char *p = pat; *p; p++) {
    if (*p == '+') {
      ASSERT_NOT_NULL(enter_scope(st));
      d++;
    } else if (d > 1) {
      ASSERT_NOT_NULL(leave_scope(st));
      d--;
    } else {
      ASSERT_NULL(leave_scope(st));
    }
    ASSERT_EQ(depth(st), d);
  }
}

/* ---------------------------------------------------------------- macros */

TEST(macros, enterscope_pushes_a_scope) {
  symtable = fresh();
  ENTERSCOPE();
  ASSERT_EQ(depth(symtable), 2);
  ENTERSCOPE();
  ASSERT_EQ(depth(symtable), 3);
}

TEST(macros, leavescope_pops_a_scope) {
  symtable = fresh();
  ENTERSCOPE();
  ENTERSCOPE();
  LEAVESCOPE();
  ASSERT_EQ(depth(symtable), 2);
  LEAVESCOPE();
  ASSERT_EQ(depth(symtable), 1);
}

TEST(macros, leavescope_on_global_scope_exits_with_internal_error) {
  ASSERT_EXITS(INTERN_ERR, {
    symtable = fresh();
    LEAVESCOPE();
  });
}

TEST(macros, enterscope_with_null_symtable_exits_with_internal_error) {
  ASSERT_EXITS(INTERN_ERR, {
    symtable = NULL;
    ENTERSCOPE();
  });
}

TEST(macros, leavescope_with_null_symtable_exits_with_internal_error) {
  ASSERT_EXITS(INTERN_ERR, {
    symtable = NULL;
    LEAVESCOPE();
  });
}

TEST(macros, enterscope_is_a_single_statement) {
  /* do { } while (0): must be usable in an unbraced if/else */
  symtable = fresh();
  if (depth(symtable) == 1)
    ENTERSCOPE();
  else
    LEAVESCOPE();
  ASSERT_EQ(depth(symtable), 2);
}

TEST(macros, main_count_zero_is_undefined_function_error) {
  ASSERT_EXITS(SEM_ERR_UNDEF, {
    main_count = 0;
    MAINCNTAFTERPARSE();
  });
}

TEST(macros, main_count_one_is_fine) {
  ASSERT_RETURNS({
    main_count = 1;
    MAINCNTAFTERPARSE();
  });
}

TEST(macros, main_count_many_does_not_exit_here) {
  /* only "no main" is this macro's business (duplicates: parser's job) */
  ASSERT_RETURNS({
    main_count = 2;
    MAINCNTAFTERPARSE();
  });
}

/* ==========================================================================
 * TESTS 4d. insert_symbol
 * ========================================================================== */

/* insert_symbol */
/* ------------------------------------------------------- argument checks */

TEST(insert, null_symtable) {
  sym_data_t d = var_data(VAL_INT, true, 1);
  ASSERT_NULL(insert_symbol(NULL, "x", &d));
}

TEST(insert, null_key) {
  symtable_t *st = fresh();
  sym_data_t d = var_data(VAL_INT, true, 1);
  ASSERT_NULL(insert_symbol(st, NULL, &d));
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(insert, null_data) {
  symtable_t *st = fresh();
  ASSERT_NULL(insert_symbol(st, "x", NULL));
  ASSERT_NULL(find_local(st, "x"));
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(insert, all_null) { ASSERT_NULL(insert_symbol(NULL, NULL, NULL)); }

/* ---------------------------------------------------------- basic insert */

TEST(insert, returns_the_same_symtable) {
  symtable_t *st = fresh();
  sym_data_t d = var_data(VAL_INT, true, 1);
  ASSERT_PTR_EQ(insert_symbol(st, "x", &d), st);
}

TEST(insert, symbol_is_findable_afterwards) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_local(st, "x"));
  ASSERT_NOT_NULL(find_symbol(st, "x"));
}

TEST(insert, increments_stored_count_of_current_scope_only) {
  symtable_t *st = fresh();
  enter_scope(st);
  htab_t *top = stack_get_top(st->stack_ptr);
  ins_var(st, "x", VAL_INT, true, 1);
  ASSERT_EQ(top->stored_cnt, 1);
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(insert, goes_into_innermost_scope_only) {
  symtable_t *st = fresh();
  push_scopes(st, 3);
  ins_var(st, "x", VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_local(st, "x"));
  for (int i = 0; i < 3; i++) {
    leave_scope(st);
    ASSERT_NULL(find_local(st, "x"));
    ASSERT_NULL(find_symbol(st, "x"));
  }
}

TEST(insert, var_roundtrip_all_field_combinations) {
  int id = 0;
  for (int t = 0; t < N_VAL_TYPES; t++)
    for (int m = 0; m < 2; m++)
      for (int p = 0; p < 2; p++) {
        symtable_t *st = fresh();
        sym_data_t d = var_data(ALL_VAL_TYPES[t], m, ++id);
        d.details.var.is_param = p;
        ASSERT_NOT_NULL(insert_symbol(st, "v", &d));
        sym_data_t *r = find_local(st, "v");
        ASSERT_NOT_NULL(r);
        ASSERT_EQ(r->kind, SYM_VAR);
        ASSERT_EQ(r->details.var.type, ALL_VAL_TYPES[t]);
        ASSERT_EQ(r->details.var.is_modifiable, m);
        ASSERT_EQ(r->details.var.is_param, p);
        ASSERT_EQ(r->details.var.unique_id, id);
      }
}

TEST(insert, func_roundtrip_all_return_types) {
  for (int t = 0; t < N_VAL_TYPES; t++) {
    symtable_t *st = fresh();
    val_type_t pt[2] = {VAL_INT, VAL_STRING};
    char *pn[2] = {"a", "b"};
    sym_data_t d = func_data(ALL_VAL_TYPES[t], 2);
    d.details.func.param_types = pt;
    d.details.func.param_names = pn;
    d.details.func.is_main = (t % 2) == 0;
    d.details.func.explicit_ret = (t % 3) == 0;
    ASSERT_NOT_NULL(insert_symbol(st, "f", &d));
    sym_data_t *r = find_function(st, "f");
    ASSERT_NOT_NULL(r);
    ASSERT_EQ(r->kind, SYM_FUNC);
    ASSERT_EQ(r->details.func.ret_type, ALL_VAL_TYPES[t]);
    ASSERT_EQ(r->details.func.param_count, 2);
    ASSERT_PTR_EQ(r->details.func.param_types, pt); /* shallow copy */
    ASSERT_PTR_EQ(r->details.func.param_names, pn);
    ASSERT_EQ(r->details.func.is_main, (t % 2) == 0);
    ASSERT_EQ(r->details.func.explicit_ret, (t % 3) == 0);
    ASSERT(r->details.func.is_defined);
    ASSERT(!r->details.func.is_builtin);
  }
}

TEST(insert, extension_kind_roundtrip) {
  symtable_t *st = fresh();
  sym_data_t d;
  memset(&d, 0, sizeof d);
  d.kind = SYM_EXTW;
  ASSERT_NOT_NULL(insert_symbol(st, "ext", &d));
  ASSERT_EQ(find_local(st, "ext")->kind, SYM_EXTW);
  ASSERT_NULL(find_function(st, "ext")); /* not a plain function */
}

TEST(insert, stores_a_copy_not_the_callers_struct) {
  symtable_t *st = fresh();
  sym_data_t d = var_data(VAL_INT, true, 7);
  insert_symbol(st, "x", &d);
  sym_data_t *r = find_local(st, "x");
  ASSERT_PTR_NE(r, &d);
  d.details.var.unique_id = 99; /* caller changes its struct afterwards ... */
  d.details.var.type = VAL_STRING;
  ASSERT_EQ(r->details.var.unique_id, 7); /* ... table is unaffected */
  ASSERT_EQ(r->details.var.type, VAL_INT);
  r->details.var.unique_id = 5; /* and the other way round */
  ASSERT_EQ(d.details.var.unique_id, 99);
}

TEST(insert, one_struct_can_be_inserted_under_many_names) {
  symtable_t *st = fresh();
  sym_data_t d = var_data(VAL_INT, true, 1);
  for (int i = 0; i < 20; i++)
    ASSERT_NOT_NULL(insert_symbol(st, nm(i), &d));
  sym_data_t *a = find_local(st, "id0"), *b = find_local(st, "id1");
  ASSERT_PTR_NE(a, b); /* every insert owns its copy */
  a->details.var.type = VAL_DOUBLE;
  ASSERT_EQ(b->details.var.type, VAL_INT);
}

TEST(insert, returned_pointers_stay_valid_when_table_grows) {
  symtable_t *st = fresh();
  ins_var(st, "first", VAL_STRING, true, 123);
  sym_data_t *p = find_local(st, "first");
  for (int i = 0; i < 700; i++)
    ins_var(st, nm(i), VAL_INT, true, i);
  ASSERT_PTR_EQ(find_local(st, "first"), p);
  ASSERT_EQ(p->details.var.unique_id, 123);
  ASSERT_EQ(p->details.var.type, VAL_STRING);
}

/* ------------------------------------------------------------ duplicates */

TEST(insert, duplicate_in_same_scope_is_refused) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 1);
  sym_data_t d = var_data(VAL_STRING, false, 2);
  ASSERT_NULL(insert_symbol(st, "x", &d));
}

TEST(insert, duplicate_keeps_the_original_data) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 1);
  sym_data_t d = var_data(VAL_STRING, false, 2);
  insert_symbol(st, "x", &d);
  sym_data_t *r = find_local(st, "x");
  ASSERT_EQ(r->details.var.type, VAL_INT);
  ASSERT_EQ(r->details.var.unique_id, 1);
  ASSERT(r->details.var.is_modifiable);
}

TEST(insert, duplicate_keeps_the_stored_count) {
  symtable_t *st = fresh();
  enter_scope(st);
  ins_var(st, "x", VAL_INT, true, 1);
  sym_data_t d = var_data(VAL_INT, true, 2);
  for (int i = 0; i < 10; i++)
    ASSERT_NULL(insert_symbol(st, "x", &d));
  ASSERT_EQ(((htab_t *)stack_get_top(st->stack_ptr))->stored_cnt, 1);
}

TEST(insert, duplicate_of_a_different_kind_is_refused) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_INT, 0);
  ASSERT_NOT_NULL(insert_symbol(st, "same", &f));
  sym_data_t v = var_data(VAL_INT, true, 1);
  ASSERT_NULL(insert_symbol(st, "same", &v));
  ASSERT_EQ(find_local(st, "same")->kind, SYM_FUNC);
}

TEST(insert, duplicate_function_definitions_refused) {
  symtable_t *st = fresh();
  sym_data_t f1 = func_data(VAL_INT, 1), f2 = func_data(VAL_STRING, 2);
  ASSERT_NOT_NULL(insert_symbol(st, "foo", &f1));
  ASSERT_NULL(insert_symbol(st, "foo", &f2)); /* no overloading (spec 2.3) */
  ASSERT_EQ(find_function(st, "foo")->details.func.param_count, 1);
}

TEST(insert, refused_duplicate_does_not_disturb_other_symbols) {
  symtable_t *st = fresh();
  for (int i = 0; i < 50; i++)
    ins_var(st, nm(i), VAL_INT, true, i);
  sym_data_t d = var_data(VAL_INT, true, 999);
  for (int i = 0; i < 50; i++)
    ASSERT_NULL(insert_symbol(st, nm(i), &d));
  for (int i = 0; i < 50; i++)
    ASSERT_EQ(find_local(st, nm(i))->details.var.unique_id, i);
}

/* ------------------------------------------------------------- shadowing */

TEST(insert, same_name_in_nested_scope_is_allowed) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 1);
  enter_scope(st);
  sym_data_t d = var_data(VAL_STRING, false, 2);
  ASSERT_NOT_NULL(insert_symbol(st, "x", &d));
  ASSERT_EQ(find_local(st, "x")->details.var.unique_id, 2);
  ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, 2);
  leave_scope(st);
  ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, 1);
  ASSERT_EQ(find_symbol(st, "x")->details.var.type, VAL_INT);
}

TEST(insert, same_name_on_every_level_of_a_deep_stack) {
  symtable_t *st = fresh();
  for (int i = 0; i < 30; i++) {
    ins_var(st, "x", VAL_INT, true, i);
    enter_scope(st);
  }
  ins_var(st, "x", VAL_INT, true, 30);
  for (int i = 30; i >= 0; i--) {
    ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, i);
    if (i > 0)
      leave_scope(st);
  }
}

TEST(insert, sibling_scopes_do_not_see_each_other) {
  symtable_t *st = fresh();
  enter_scope(st); /* if-branch */
  ins_var(st, "a", VAL_INT, true, 1);
  leave_scope(st);
  enter_scope(st); /* else-branch */
  ASSERT_NULL(find_symbol(st, "a"));
  ins_var(st, "a", VAL_STRING, true, 2); /* same name again: fine */
  ASSERT_EQ(find_local(st, "a")->details.var.type, VAL_STRING);
  leave_scope(st);
}

TEST(insert, local_symbol_may_reuse_a_global_function_name) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_INT, 0);
  insert_symbol(st, "foo", &f);
  enter_scope(st);
  ins_var(st, "foo", VAL_INT, true, 1);
  ASSERT_EQ(find_symbol(st, "foo")->kind, SYM_VAR);
  ASSERT_EQ(find_function(st, "foo")->kind, SYM_FUNC);
}

/* ------------------------------------------------------------------ keys */

TEST(insert, empty_string_key) {
  symtable_t *st = fresh();
  ins_var(st, "", VAL_INT, true, 5);
  ASSERT_EQ(find_local(st, "")->details.var.unique_id, 5);
  ASSERT_NULL(find_local(st, "x"));
}

TEST(insert, very_long_key) {
  symtable_t *st = fresh();
  char *k = malloc(20001), *k2 = malloc(20001);
  memset(k, 'a', 20000);
  k[20000] = 0;
  memcpy(k2, k, 20001);
  k2[19999] = 'b'; /* differs only in the last character */
  ins_var(st, k, VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_local(st, k));
  ASSERT_NULL(find_local(st, k2));
  ins_var(st, k2, VAL_INT, true, 2);
  ASSERT_EQ(find_local(st, k)->details.var.unique_id, 1);
  ASSERT_EQ(find_local(st, k2)->details.var.unique_id, 2);
}

TEST(insert, keys_that_are_prefixes_of_each_other) {
  symtable_t *st = fresh();
  static char keys[60][64];
  for (int i = 1; i <= 50; i++) {
    memset(keys[i], 'a', (size_t)i);
    keys[i][i] = 0;
    ins_var(st, keys[i], VAL_INT, true, i);
  }
  for (int i = 1; i <= 50; i++)
    ASSERT_EQ(find_local(st, keys[i])->details.var.unique_id, i);
}

TEST(insert, keys_are_case_sensitive) {
  symtable_t *st = fresh();
  ins_var(st, "abc", VAL_INT, true, 1);
  ins_var(st, "Abc", VAL_INT, true, 2);
  ins_var(st, "ABC", VAL_INT, true, 3);
  ins_var(st, "aBc", VAL_INT, true, 4);
  ASSERT_EQ(find_local(st, "abc")->details.var.unique_id, 1);
  ASSERT_EQ(find_local(st, "Abc")->details.var.unique_id, 2);
  ASSERT_EQ(find_local(st, "ABC")->details.var.unique_id, 3);
  ASSERT_EQ(find_local(st, "aBc")->details.var.unique_id, 4);
  ASSERT_NULL(find_local(st, "abC"));
}

TEST(insert, utf8_and_unusual_keys) {
  symtable_t *st = fresh();
  const char *keys[] = {"příklad", "žilina", "日本語", "_", "__x", "x_1",
                        "a b",     "tab\t",  "$",      "é",  "e\xCC\x81"};
  int n = (int)(sizeof keys / sizeof *keys);
  for (int i = 0; i < n; i++)
    ins_var(st, keys[i], VAL_INT, true, i);
  for (int i = 0; i < n; i++)
    ASSERT_EQ(find_local(st, keys[i])->details.var.unique_id, i);
}

TEST(insert, keys_differing_in_one_character) {
  symtable_t *st = fresh();
  const char *keys[] = {"x1", "x2", "y1", "x11", "xx1", "1x", "x", "X1"};
  int n = (int)(sizeof keys / sizeof *keys);
  for (int i = 0; i < n; i++)
    ins_var(st, keys[i], VAL_INT, true, i);
  for (int i = 0; i < n; i++)
    ASSERT_EQ(find_local(st, keys[i])->details.var.unique_id, i);
}

TEST(insert, key_with_the_same_content_but_other_pointer_is_a_duplicate) {
  symtable_t *st = fresh();
  char *a = strdup("name"), *b = strdup("name");
  ASSERT_PTR_NE(a, b);
  ins_var(st, a, VAL_INT, true, 1);
  sym_data_t d = var_data(VAL_INT, true, 2);
  ASSERT_NULL(insert_symbol(st, b, &d));
  ASSERT_NOT_NULL(find_local(st, b));
}

/* ------------------------------------------------------- bulk / capacity */

TEST(insert, one_thousand_symbols_all_retrievable) {
  symtable_t *st = fresh();
  enter_scope(st);
  for (int i = 0; i < 1000; i++)
    ins_var(st, nm(i), ALL_VAL_TYPES[i % N_VAL_TYPES], i % 2, i);
  for (int i = 0; i < 1000; i++) {
    sym_data_t *r = find_local(st, nm(i));
    ASSERT_NOT_NULL(r);
    ASSERT_EQ(r->details.var.unique_id, i);
    ASSERT_EQ(r->details.var.type, ALL_VAL_TYPES[i % N_VAL_TYPES]);
    ASSERT_EQ(r->details.var.is_modifiable, i % 2);
  }
  ASSERT_NULL(find_local(st, "id1000"));
  ASSERT_NULL(find_local(st, "id"));
}

TEST(insert, heavily_colliding_keys) {
  symtable_t *st = fresh();
  enter_scope(st);
  htab_t *top = stack_get_top(st->stack_ptr);
  /* pick the bucket that the most names hash into */
  static int hist[4096];
  size_t nb = top->bucket_cnt;
  ASSERT(nb < 4096);
  memset(hist, 0, sizeof hist);
  size_t target = 0;
  for (int i = 0; i < NM_POOL; i++)
    hist[htab_hash_function(nm(i)) % nb]++;
  for (size_t b = 0; b < nb; b++)
    if (hist[b] > hist[target])
      target = b;
  int picked[64], np = 0;
  for (int i = 0; i < NM_POOL && np < 64; i++)
    if (htab_hash_function(nm(i)) % nb == target)
      picked[np++] = i;
  ASSERT(np >= 10); /* otherwise the test does not exercise collisions */
  for (int i = 0; i < np; i++)
    ins_var(st, nm(picked[i]), VAL_INT, true, picked[i]);
  for (int i = 0; i < np; i++)
    ASSERT_EQ(find_local(st, nm(picked[i]))->details.var.unique_id, picked[i]);
  /* a non-inserted name from the same bucket chain is still not found */
  for (int i = 0; i < NM_POOL; i++)
    if (htab_hash_function(nm(i)) % nb == target) {
      int in = 0;
      for (int k = 0; k < np; k++)
        in |= picked[k] == i;
      if (!in) {
        ASSERT_NULL(find_local(st, nm(i)));
        break;
      }
    }
}

TEST(insert, table_full_is_reported_not_crashed) {
  symtable_t *st = fresh();
  enter_scope(st);
  int ok = 0;
  while (ok < NM_POOL) {
    sym_data_t d = var_data(VAL_INT, true, ok);
    if (insert_symbol(st, nm(ok), &d) == NULL)
      break;
    ok++;
  }
  /* the scope must hold at least INITIALCAPACITY symbols and must refuse
   * (not crash / loop / overwrite) once it is full */
  ASSERT(ok >= INITIALCAPACITY);
  ASSERT(ok < NM_POOL);
  sym_data_t d = var_data(VAL_INT, true, -1);
  ASSERT_NULL(insert_symbol(st, nm(ok), &d));
  ASSERT_NULL(insert_symbol(st, "brand_new_key", &d));
  /* everything inserted before is intact, lookups of missing keys terminate */
  for (int i = 0; i < ok; i++)
    ASSERT_EQ(find_local(st, nm(i))->details.var.unique_id, i);
  ASSERT_NULL(find_local(st, "missing"));
  ASSERT_NULL(find_symbol(st, "missing"));
  /* an outer scope is unaffected by the full inner one */
  leave_scope(st);
  ins_var(st, "still_works", VAL_INT, true, 1);
}

TEST(insert, global_scope_has_room_for_over_500_functions) {
  /* a program with 500 user functions must fit next to the 10 builtins */
  symtable_t *st = fresh();
  for (int i = 0; i < 500; i++) {
    sym_data_t f = func_data(VAL_INT, 0);
    ASSERT_NOT_NULL(insert_symbol(st, nm(i), &f));
  }
  for (int i = 0; i < 500; i++)
    ASSERT_NOT_NULL(find_function(st, (char *)nm(i)));
  for (int i = 0; i < N_BUILTINS; i++)
    ASSERT_NOT_NULL(find_function(st, (char *)BUILTINS[i].name));
}

TEST(insert, oom_exits_with_internal_error_or_succeeds) {
  for (long n = 0; n < 4; n++) {
    int rc = ST_RUN({
      symtable_t *s = fresh();
      sym_data_t d = var_data(VAL_INT, true, 1);
      ah_fail_after(n);
      symtable_t *r = insert_symbol(s, "x", &d);
      if (r != NULL && find_local(s, "x") == NULL)
        st_exit(ST_FAIL_CODE);
    });
    if (rc != ST_RETURNS && rc != INTERN_ERR)
      st_fail(__FILE__, __LINE__, "OOM at alloc %ld -> rc=%d", n, rc);
  }
}

/* ==========================================================================
 * TESTS 4e. find_local / find_symbol / find_function
 * ========================================================================== */

/* find_local, find_symbol, find_function */
/* ------------------------------------------------------------ find_local */

TEST(find_local, null_symtable) { ASSERT_NULL(find_local(NULL, "x")); }

TEST(find_local, null_key) {
  symtable_t *st = fresh();
  ASSERT_NULL(find_local(st, NULL));
}

TEST(find_local, both_null) { ASSERT_NULL(find_local(NULL, NULL)); }

TEST(find_local, empty_scope_finds_nothing) {
  symtable_t *st = fresh();
  enter_scope(st);
  ASSERT_NULL(find_local(st, "x"));
  ASSERT_NULL(find_local(st, ""));
}

TEST(find_local, sees_only_the_innermost_scope) {
  symtable_t *st = fresh();
  ins_var(st, "g", VAL_INT, true, 1);
  push_scopes(st, 2);
  ins_var(st, "l", VAL_INT, true, 2);
  ASSERT_NULL(find_local(st, "g"));
  ASSERT_NOT_NULL(find_local(st, "l"));
  leave_scope(st);
  ASSERT_NULL(find_local(st, "l"));
  ASSERT_NULL(find_local(st, "g"));
  leave_scope(st);
  ASSERT_NOT_NULL(find_local(st, "g"));
}

TEST(find_local, key_equal_by_content_not_by_pointer) {
  symtable_t *st = fresh();
  ins_var(st, "abc", VAL_INT, true, 1);
  char buf[8];
  strcpy(buf, "abc");
  ASSERT_NOT_NULL(find_local(st, buf));
}

TEST(find_local, near_miss_keys) {
  symtable_t *st = fresh();
  ins_var(st, "abc", VAL_INT, true, 1);
  const char *miss[] = {"ab", "abcd", "ABC", "bc", "abc ", " abc", "abd", ""};
  for (size_t i = 0; i < sizeof miss / sizeof *miss; i++)
    ASSERT_NULL(find_local(st, miss[i]));
}

TEST(find_local, returned_pointer_is_the_stored_object) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_UNKNOWN, 0);
  f.details.func.ret_valid = false;
  insert_symbol(st, "foo", &f);
  /* the parser fills in the inferred return type after parsing the body */
  find_local(st, "foo")->details.func.ret_type = VAL_STRING;
  find_local(st, "foo")->details.func.ret_valid = true;
  ASSERT_EQ(find_symbol(st, "foo")->details.func.ret_type, VAL_STRING);
  ASSERT(find_function(st, "foo")->details.func.ret_valid);
  ASSERT_PTR_EQ(find_local(st, "foo"), find_symbol(st, "foo"));
}

TEST(find_local, does_not_modify_the_scope_stack) {
  symtable_t *st = fresh();
  push_scopes(st, 5);
  void *snap[16];
  size_t n = stack_snapshot(st, snap, 16);
  find_local(st, "nothing");
  find_local(st, "print");
  ASSERT(stack_matches(st, snap, n));
}

/* ----------------------------------------------------------- find_symbol */

TEST(find_symbol, null_symtable) { ASSERT_NULL(find_symbol(NULL, "x")); }

TEST(find_symbol, null_key) {
  symtable_t *st = fresh();
  ASSERT_NULL(find_symbol(st, NULL));
}

TEST(find_symbol, both_null) { ASSERT_NULL(find_symbol(NULL, NULL)); }

TEST(find_symbol, unknown_name_returns_null) {
  symtable_t *st = fresh();
  push_scopes(st, 3);
  ASSERT_NULL(find_symbol(st, "nope"));
}

TEST(find_symbol, finds_in_current_scope) {
  symtable_t *st = fresh();
  enter_scope(st);
  ins_var(st, "x", VAL_INT, true, 4);
  ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, 4);
}

#define DEEP_FIND(n)                                                           \
  TEST(find_symbol, global_symbol_seen_from_depth_##n) {                       \
    symtable_t *st = fresh();                                                  \
    ins_var(st, "g", VAL_DOUBLE, false, 77);                                   \
    push_scopes(st, n);                                                        \
    sym_data_t *r = find_symbol(st, "g");                                      \
    ASSERT_NOT_NULL(r);                                                        \
    ASSERT_EQ(r->details.var.unique_id, 77);                                   \
    ASSERT_NOT_NULL(find_symbol(st, "print"));                                 \
    ASSERT_EQ(depth(st), (n) + 1);                                             \
  }

DEEP_FIND(1)
DEEP_FIND(2)
DEEP_FIND(10)
DEEP_FIND(511)
DEEP_FIND(512)
DEEP_FIND(700)

TEST(find_symbol, innermost_definition_wins) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 0);
  ins_var(st, "y", VAL_INT, true, 100);
  enter_scope(st);
  ins_var(st, "x", VAL_INT, true, 1);
  enter_scope(st);
  enter_scope(st);
  ins_var(st, "x", VAL_INT, true, 2);
  enter_scope(st);
  ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, 2);
  ASSERT_EQ(find_symbol(st, "y")->details.var.unique_id, 100);
  leave_scope(st);
  leave_scope(st);
  ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, 1);
  leave_scope(st);
  leave_scope(st);
  ASSERT_EQ(find_symbol(st, "x")->details.var.unique_id, 0);
}

TEST(find_symbol, middle_scope_is_found_and_not_overshadowed_by_outer) {
  symtable_t *st = fresh();
  ins_var(st, "m", VAL_INT, true, 0);
  push_scopes(st, 1);
  ins_var(st, "m", VAL_STRING, true, 1);
  push_scopes(st, 4);
  ASSERT_EQ(find_symbol(st, "m")->details.var.unique_id, 1);
  ASSERT_EQ(find_symbol(st, "m")->details.var.type, VAL_STRING);
}

TEST(find_symbol, same_object_as_find_local_when_in_innermost) {
  symtable_t *st = fresh();
  push_scopes(st, 3);
  ins_var(st, "x", VAL_INT, true, 1);
  ASSERT_PTR_EQ(find_symbol(st, "x"), find_local(st, "x"));
}

TEST(find_symbol, stack_unchanged_after_hit_at_every_level) {
  for (int level = 0; level <= 8; level++) {
    symtable_t *st = fresh();
    for (int i = 0; i <= 8; i++) {
      if (i == level)
        ins_var(st, "target", VAL_INT, true, i);
      if (i < 8)
        enter_scope(st);
    }
    void *snap[16];
    size_t n = stack_snapshot(st, snap, 16);
    ASSERT_EQ(n, 9);
    sym_data_t *r = find_symbol(st, "target");
    ASSERT_NOT_NULL(r);
    ASSERT_EQ(r->details.var.unique_id, level);
    ASSERT(stack_matches(st, snap, n));
    /* the stack must also still *work* */
    ASSERT_NOT_NULL(enter_scope(st));
    ASSERT_NOT_NULL(leave_scope(st));
    ASSERT(stack_matches(st, snap, n));
  }
}

TEST(find_symbol, stack_unchanged_after_miss) {
  symtable_t *st = fresh();
  push_scopes(st, 12);
  void *snap[16];
  size_t n = stack_snapshot(st, snap, 16);
  ASSERT_NULL(find_symbol(st, "missing"));
  ASSERT(stack_matches(st, snap, n));
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(find_symbol, stack_unchanged_in_a_deep_stack_1100) {
  symtable_t *st = fresh();
  ins_var(st, "bottom", VAL_INT, true, 5);
  push_scopes(st, 1100);
  static void *snap[1200];
  size_t n = stack_snapshot(st, snap, 1200);
  ASSERT_EQ(n, 1101);
  ASSERT_NOT_NULL(find_symbol(st, "bottom"));
  ASSERT(stack_matches(st, snap, n));
  ASSERT_NULL(find_symbol(st, "absent"));
  ASSERT(stack_matches(st, snap, n));
}

TEST(find_symbol, result_does_not_depend_on_previous_lookups) {
  symtable_t *st = fresh();
  ins_var(st, "a", VAL_INT, true, 1);
  enter_scope(st);
  ins_var(st, "b", VAL_INT, true, 2);
  for (int i = 0; i < 100; i++) {
    ASSERT_EQ(find_symbol(st, "a")->details.var.unique_id, 1);
    ASSERT_EQ(find_symbol(st, "b")->details.var.unique_id, 2);
    ASSERT_NULL(find_symbol(st, "c"));
    ASSERT_EQ(depth(st), 2);
  }
}

TEST(find_symbol, finds_functions_too) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_INT, 1);
  insert_symbol(st, "foo", &f);
  push_scopes(st, 2);
  sym_data_t *r = find_symbol(st, "foo");
  ASSERT_NOT_NULL(r);
  ASSERT_EQ(r->kind, SYM_FUNC);
}

TEST(find_symbol, symbols_of_left_scopes_are_gone) {
  symtable_t *st = fresh();
  for (int i = 0; i < 20; i++) {
    enter_scope(st);
    ins_var(st, nm(i), VAL_INT, true, i);
    ASSERT_NOT_NULL(find_symbol(st, nm(i)));
    leave_scope(st);
    ASSERT_NULL(find_symbol(st, nm(i)));
  }
}

TEST(find_symbol, twenty_thousand_lookups_in_a_nested_table) {
  symtable_t *st = fresh();
  ins_var(st, "g", VAL_INT, true, 1);
  push_scopes(st, 6);
  for (int i = 0; i < 20000; i++) {
    ASSERT_NOT_NULL(find_symbol(st, "g"));
    ASSERT_NULL(find_symbol(st, "zz"));
  }
  ASSERT_EQ(depth(st), 7);
}

TEST(find_symbol, oom_while_searching_is_clean) {
  /* find_symbol builds a temporary stack: failing it must not corrupt or crash */
  for (long n = 0; n < 3; n++) {
    int rc = ST_RUN({
      symtable_t *s = fresh();
      push_scopes(s, 3);
      ah_fail_after(n);
      (void)find_symbol(s, "print");
    });
    if (rc != ST_RETURNS && rc != INTERN_ERR)
      st_fail(__FILE__, __LINE__, "OOM at alloc %ld -> rc=%d", n, rc);
  }
}

FINDING(find_symbol, lookup_does_not_allocate_or_reshuffle_the_stack) {
  /* find_symbol() pops every scope into a freshly allocated 512-slot scratch
   * stack and pushes them back, on every single lookup (2 allocations, ~4 KiB,
   * O(depth) pushes/pops). The result is correct (see the tests above), but a
   * read-only lookup should not allocate: a plain loop over the scope array
   * does the same job. Efficiency / robustness note, not a wrong answer. */
  symtable_t *st = fresh();
  push_scopes(st, 4);
  long before = ah_total();
  find_symbol(st, "print");
  ASSERT_EQ(ah_total() - before, 0);
}

/* ---------------------------------------------------------- find_function */

TEST(find_function, null_symtable) {
  ASSERT_NULL(find_function(NULL, "print"));
}

TEST(find_function, null_name) {
  symtable_t *st = fresh();
  ASSERT_NULL(find_function(st, NULL));
}

TEST(find_function, both_null) { ASSERT_NULL(find_function(NULL, NULL)); }

TEST(find_function, unknown_name) {
  symtable_t *st = fresh();
  ASSERT_NULL(find_function(st, "nope"));
}

TEST(find_function, finds_user_function) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_DOUBLE, 2);
  insert_symbol(st, "area", &f);
  sym_data_t *r = find_function(st, "area");
  ASSERT_NOT_NULL(r);
  ASSERT_EQ(r->details.func.ret_type, VAL_DOUBLE);
  ASSERT_EQ(r->details.func.param_count, 2);
}

TEST(find_function, variable_in_global_scope_is_not_a_function) {
  symtable_t *st = fresh();
  ins_var(st, "notafunc", VAL_INT, true, 1);
  ASSERT_NULL(find_function(st, "notafunc"));
  ASSERT_NOT_NULL(find_symbol(st, "notafunc"));
}

TEST(find_function, works_from_inside_nested_scopes) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_INT, 0);
  insert_symbol(st, "foo", &f);
  push_scopes(st, 9);
  ASSERT_NOT_NULL(find_function(st, "foo"));
  ASSERT_NOT_NULL(find_function(st, "print"));
}

TEST(find_function, local_variable_with_function_name_does_not_hide_it) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_INT, 0);
  insert_symbol(st, "foo", &f);
  enter_scope(st);
  ins_var(st, "foo", VAL_INT, true, 1);
  ASSERT_EQ(find_function(st, "foo")->kind, SYM_FUNC);
}

TEST(find_function, local_variable_alone_is_not_a_function) {
  symtable_t *st = fresh();
  enter_scope(st);
  ins_var(st, "loc", VAL_INT, true, 1);
  ASSERT_NULL(find_function(st, "loc"));
}

TEST(find_function, forward_reference_and_mutual_recursion) {
  /* spec 2.3: a function may be called before its lexical definition */
  symtable_t *st = fresh();
  sym_data_t even = func_data(VAL_BOOLEAN, 1), odd = func_data(VAL_BOOLEAN, 1);
  ASSERT_NOT_NULL(insert_symbol(st, "isEven", &even));
  ASSERT_NOT_NULL(insert_symbol(st, "isOdd", &odd));
  enter_scope(st); /* body of isEven calls isOdd and vice versa */
  ASSERT_NOT_NULL(find_function(st, "isOdd"));
  leave_scope(st);
  enter_scope(st);
  ASSERT_NOT_NULL(find_function(st, "isEven"));
}

TEST(find_function, same_object_as_find_symbol_when_not_shadowed) {
  symtable_t *st = fresh();
  sym_data_t f = func_data(VAL_INT, 0);
  insert_symbol(st, "foo", &f);
  push_scopes(st, 3);
  ASSERT_PTR_EQ(find_function(st, "foo"), find_symbol(st, "foo"));
}

TEST(find_function, does_not_touch_the_scope_stack) {
  symtable_t *st = fresh();
  push_scopes(st, 5);
  void *snap[8];
  size_t n = stack_snapshot(st, snap, 8);
  find_function(st, "print");
  find_function(st, "zzz");
  ASSERT(stack_matches(st, snap, n));
}

/* ==========================================================================
 * TESTS 4f. identifier buffer / keyword_to_type / store_varval_buffer / get_unique_id
 * ========================================================================== */

/* add_identifier_buffer, keyword_to_type, store_varval_buffer, get_unique_id */
/* ---------------------------------------------------- add_identifier_buffer */

TEST(identifier_buffer, null_buffer_is_ignored) {
  ASSERT_RETURNS({ add_identifier_buffer(NULL, "x"); });
}

TEST(identifier_buffer, null_identifier_leaves_buffer_untouched) {
  temp_varval_symbol_t b = {.identifier = strdup("keep"),
                            .type = VAL_INT,
                            .is_modifiable = true,
                            .has_type = true};
  char *p = b.identifier;
  add_identifier_buffer(&b, NULL);
  ASSERT_PTR_EQ(b.identifier, p);
  ASSERT_STR_EQ(b.identifier, "keep");
}

TEST(identifier_buffer, both_null) {
  ASSERT_RETURNS({ add_identifier_buffer(NULL, NULL); });
}

TEST(identifier_buffer, copies_into_empty_buffer) {
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  add_identifier_buffer(&b, "hello");
  ASSERT_NOT_NULL(b.identifier);
  ASSERT_STR_EQ(b.identifier, "hello");
}

TEST(identifier_buffer, makes_an_independent_copy) {
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  char src[] = "abc";
  add_identifier_buffer(&b, src);
  ASSERT_PTR_NE(b.identifier, src);
  src[0] = 'X'; /* e.g. scanner reuses its token buffer */
  ASSERT_STR_EQ(b.identifier, "abc");
}

TEST(identifier_buffer, replaces_a_previous_identifier) {
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  add_identifier_buffer(&b, "first");
  add_identifier_buffer(&b, "second");
  ASSERT_STR_EQ(b.identifier, "second");
}

TEST(identifier_buffer, frees_the_replaced_identifier) {
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  long base = ah_live();
  for (int i = 0; i < 200; i++)
    add_identifier_buffer(&b, nm(i));
  ASSERT_EQ(ah_live() - base, 1); /* only the latest copy is alive */
  free(b.identifier);
  ASSERT_EQ(ah_live() - base, 0);
}

TEST(identifier_buffer, empty_string) {
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  add_identifier_buffer(&b, "");
  ASSERT_NOT_NULL(b.identifier);
  ASSERT_STR_EQ(b.identifier, "");
}

TEST(identifier_buffer, very_long_string) {
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  char *s = malloc(200001);
  memset(s, 'q', 200000);
  s[200000] = 0;
  add_identifier_buffer(&b, s);
  ASSERT_EQ(strlen(b.identifier), 200000);
  ASSERT(strcmp(b.identifier, s) == 0);
}

TEST(identifier_buffer, other_fields_are_not_touched) {
  temp_varval_symbol_t b = {
      .identifier = NULL, .type = VAL_BOOLEAN, .is_modifiable = true,
      .has_type = true};
  add_identifier_buffer(&b, "x");
  ASSERT_EQ(b.type, VAL_BOOLEAN);
  ASSERT(b.is_modifiable);
  ASSERT(b.has_type);
}

TEST(identifier_buffer, oom_exits_with_internal_error) {
  ASSERT_EXITS(INTERN_ERR, {
    temp_varval_symbol_t b;
    memset(&b, 0, sizeof b);
    ah_fail_after(0);
    add_identifier_buffer(&b, "x");
  });
}

/* --------------------------------------------------------- keyword_to_type */

static val_type_t kw2type(int tok) {
  token_t t;
  memset(&t, 0, sizeof t);
  t.type = (TokenTypeKeyword)tok;
  return keyword_to_type(&t);
}

TEST(keyword, int) { ASSERT_EQ(kw2type(KEYWORD_INT), VAL_INT); }
TEST(keyword, double) { ASSERT_EQ(kw2type(KEYWORD_DOUBLE), VAL_DOUBLE); }
TEST(keyword, string) { ASSERT_EQ(kw2type(KEYWORD_STRING), VAL_STRING); }
TEST(keyword, boolean) { ASSERT_EQ(kw2type(KEYWORD_BOOLEAN), VAL_BOOLEAN); }
TEST(keyword, unit) { ASSERT_EQ(kw2type(KEYWORD_UNIT), VAL_UNIT); }

TEST(keyword, attribute_value_is_irrelevant) {
  token_t t;
  memset(&t, 0xAB, sizeof t);
  t.type = KEYWORD_INT;
  ASSERT_EQ(keyword_to_type(&t), VAL_INT);
}

TEST(keyword, every_other_token_is_a_syntax_error) {
  /* all token types between TYPE_IDENTIFIER and KEYWORD_EXTENSION, except the
   * five type keywords: calling keyword_to_type() on them is exit(2) */
  int checked = 0;
  for (int t = TYPE_IDENTIFIER; t <= KEYWORD_EXTENSION; t++) {
    if (t == KEYWORD_INT || t == KEYWORD_DOUBLE || t == KEYWORD_STRING ||
        t == KEYWORD_BOOLEAN || t == KEYWORD_UNIT)
      continue;
    int rc = ST_RUN({ (void)kw2type(t); });
    if (rc != SYNTAX_ERR)
      st_fail(__FILE__, __LINE__, "token type %d -> rc=%d (want %d)", t, rc,
              SYNTAX_ERR);
    checked++;
  }
  ASSERT(checked > 40);
}

TEST(keyword, other_type_keywords_are_not_value_types) {
  /* List / Any style keywords are not valid variable types in the base
   * assignment */
  ASSERT_EXITS(SYNTAX_ERR, { (void)kw2type(KEYWORD_LIST); });
  ASSERT_EXITS(SYNTAX_ERR, { (void)kw2type(KEYWORD_TYPE); });
  ASSERT_EXITS(SYNTAX_ERR, { (void)kw2type(TYPE_IDENTIFIER); });
}

/* ------------------------------------------------------ store_varval_buffer */

static temp_varval_symbol_t mkbuf(const char *name, bool has_type,
                                  val_type_t type, bool modifiable) {
  temp_varval_symbol_t b;
  b.identifier = strdup(name);
  b.has_type = has_type;
  b.type = type;
  b.is_modifiable = modifiable;
  return b;
}

TEST(store, infers_the_type_when_none_is_declared) {
  val_type_t types[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN, VAL_UNIT};
  for (int i = 0; i < 5; i++) {
    symtable_t *st = fresh();
    temp_varval_symbol_t b = mkbuf("x", false, VAL_STRING /*ignored*/, true);
    store_varval_buffer(st, &b, types[i]);
    ASSERT_EQ(find_local(st, "x")->details.var.type, types[i]);
  }
}

TEST(store, declared_type_matrix) {
  /* has_type: stored type = declared type if expr type is the same, or if
   * Int is used to initialise a Double. Everything else is error 6. */
  val_type_t T[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN, VAL_UNIT};
  for (int d = 0; d < 5; d++)
    for (int e = 0; e < 5; e++) {
      bool ok = (d == e) || (T[d] == VAL_DOUBLE && T[e] == VAL_INT);
      if (ok) {
        ASSERT_RETURNS({
          symtable_t *st = fresh();
          temp_varval_symbol_t b = mkbuf("x", true, T[d], false);
          store_varval_buffer(st, &b, T[e]);
          if (find_local(st, "x")->details.var.type != T[d])
            st_exit(ST_FAIL_CODE);
        });
      } else {
        int rc = ST_RUN({
          symtable_t *st = fresh();
          temp_varval_symbol_t b = mkbuf("x", true, T[d], false);
          store_varval_buffer(st, &b, T[e]);
        });
        if (rc != SEM_ERR_COMP)
          st_fail(__FILE__, __LINE__,
                  "declared %d, initialised with %d -> rc=%d (want %d)",
                  (int)T[d], (int)T[e], rc, SEM_ERR_COMP);
      }
    }
}

TEST(store, int_literal_into_double_variable_stores_double) {
  symtable_t *st = fresh();
  temp_varval_symbol_t b = mkbuf("d", true, VAL_DOUBLE, true);
  store_varval_buffer(st, &b, VAL_INT);
  ASSERT_EQ(find_local(st, "d")->details.var.type, VAL_DOUBLE);
}

TEST(store, double_into_int_variable_is_a_type_error) {
  ASSERT_EXITS(SEM_ERR_COMP, {
    symtable_t *st = fresh();
    temp_varval_symbol_t b = mkbuf("i", true, VAL_INT, true);
    store_varval_buffer(st, &b, VAL_DOUBLE);
  });
}

TEST(store, kind_modifiable_and_param_flags) {
  for (int m = 0; m < 2; m++) {
    symtable_t *st = fresh();
    temp_varval_symbol_t b = mkbuf("x", false, VAL_INT, m);
    store_varval_buffer(st, &b, VAL_INT);
    sym_data_t *r = find_local(st, "x");
    ASSERT_EQ(r->kind, SYM_VAR);
    ASSERT_EQ(r->details.var.is_modifiable, m); /* val=false, var=true */
    ASSERT(!r->details.var.is_param);
  }
}

TEST(store, buffer_is_reset_for_the_next_definition) {
  symtable_t *st = fresh();
  temp_varval_symbol_t b = mkbuf("x", true, VAL_INT, true);
  store_varval_buffer(st, &b, VAL_INT);
  ASSERT_NULL(b.identifier);
  ASSERT(!b.has_type);
}

TEST(store, buffer_can_be_reused_for_the_next_variable) {
  symtable_t *st = fresh();
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  for (int i = 0; i < 25; i++) {
    add_identifier_buffer(&b, nm(i));
    b.is_modifiable = i % 2;
    b.has_type = (i % 3) == 0;
    b.type = VAL_DOUBLE;
    store_varval_buffer(st, &b, i % 3 == 0 ? VAL_INT : VAL_STRING);
  }
  for (int i = 0; i < 25; i++) {
    sym_data_t *r = find_local(st, nm(i));
    ASSERT_NOT_NULL(r);
    ASSERT_EQ(r->details.var.is_modifiable, i % 2);
    ASSERT_EQ(r->details.var.type, i % 3 == 0 ? VAL_DOUBLE : VAL_STRING);
  }
}

TEST(store, unique_ids_are_distinct_and_increasing) {
  symtable_t *st = fresh();
  int prev = -1;
  for (int i = 0; i < 50; i++) {
    temp_varval_symbol_t b = mkbuf(nm(i), false, VAL_INT, true);
    store_varval_buffer(st, &b, VAL_INT);
    int id = find_local(st, nm(i))->details.var.unique_id;
    ASSERT(id > prev);
    prev = id;
  }
}

TEST(store, unique_ids_distinct_across_scopes_and_tables) {
  symtable_t *a = fresh(), *b = fresh();
  temp_varval_symbol_t b1 = mkbuf("x", false, VAL_INT, true);
  store_varval_buffer(a, &b1, VAL_INT);
  enter_scope(a);
  temp_varval_symbol_t b2 = mkbuf("x", false, VAL_INT, true);
  store_varval_buffer(a, &b2, VAL_INT);
  temp_varval_symbol_t b3 = mkbuf("x", false, VAL_INT, true);
  store_varval_buffer(b, &b3, VAL_INT);
  int i2 = find_local(a, "x")->details.var.unique_id;
  leave_scope(a);
  int i1 = find_local(a, "x")->details.var.unique_id;
  int i3 = find_local(b, "x")->details.var.unique_id;
  ASSERT(i1 != i2 && i1 != i3 && i2 != i3);
}

TEST(store, defines_in_the_current_scope_only) {
  symtable_t *st = fresh();
  push_scopes(st, 2);
  temp_varval_symbol_t b = mkbuf("loc", false, VAL_INT, true);
  store_varval_buffer(st, &b, VAL_INT);
  ASSERT_NOT_NULL(find_local(st, "loc"));
  leave_scope(st);
  ASSERT_NULL(find_symbol(st, "loc"));
  ASSERT_EQ(st->global_scope->stored_cnt, N_BUILTINS);
}

TEST(store, shadows_an_outer_variable) {
  symtable_t *st = fresh();
  temp_varval_symbol_t o = mkbuf("x", false, VAL_INT, false);
  store_varval_buffer(st, &o, VAL_INT);
  enter_scope(st);
  temp_varval_symbol_t i = mkbuf("x", false, VAL_STRING, true);
  store_varval_buffer(st, &i, VAL_STRING);
  ASSERT_EQ(find_symbol(st, "x")->details.var.type, VAL_STRING);
  leave_scope(st);
  ASSERT_EQ(find_symbol(st, "x")->details.var.type, VAL_INT);
  ASSERT(!find_symbol(st, "x")->details.var.is_modifiable);
}

TEST(store, key_is_looked_up_by_content) {
  symtable_t *st = fresh();
  temp_varval_symbol_t b = mkbuf("name", false, VAL_INT, true);
  store_varval_buffer(st, &b, VAL_INT);
  char other[] = "name";
  ASSERT_NOT_NULL(find_local(st, other));
}

TEST(store, can_define_a_variable_named_like_a_builtin_in_a_block) {
  symtable_t *st = fresh();
  enter_scope(st);
  temp_varval_symbol_t b = mkbuf("print", false, VAL_INT, true);
  store_varval_buffer(st, &b, VAL_INT);
  ASSERT_EQ(find_symbol(st, "print")->kind, SYM_VAR);
}

FINDING(store, redefinition_in_same_scope_is_semantic_error_4) {
  /* spec 2.2: "Opakovaná definice ve stejném bloku vede na chybu 4".
   * store_varval_buffer() exits with INTERN_ERR (99) when insert_symbol()
   * refuses a duplicate. The parser checks find_local() first, so it is only
   * a defence-in-depth problem. */
  ASSERT_EXITS(SEM_ERR_REDEF, {
    symtable_t *st = fresh();
    temp_varval_symbol_t a = mkbuf("x", false, VAL_INT, true);
    store_varval_buffer(st, &a, VAL_INT);
    temp_varval_symbol_t b = mkbuf("x", false, VAL_INT, true);
    store_varval_buffer(st, &b, VAL_INT);
  });
}

TEST(store, redefinition_in_same_scope_does_not_overwrite_or_crash) {
  /* whatever the exit code: must exit (not signal) and the first definition
   * must be the one that stays */
  int rc = ST_RUN({
    symtable_t *st = fresh();
    temp_varval_symbol_t a = mkbuf("x", false, VAL_INT, true);
    store_varval_buffer(st, &a, VAL_INT);
    temp_varval_symbol_t b = mkbuf("x", false, VAL_STRING, true);
    store_varval_buffer(st, &b, VAL_STRING);
    /* if we get here, the duplicate must not have replaced the first */
    if (find_local(st, "x")->details.var.type != VAL_INT)
      st_exit(ST_FAIL_CODE);
  });
  ASSERT(rc < 1000 && rc != ST_FAIL_CODE);
}

TEST(store, null_identifier_exits_cleanly) {
  int rc = ST_RUN({
    symtable_t *st = fresh();
    temp_varval_symbol_t b;
    memset(&b, 0, sizeof b);
    store_varval_buffer(st, &b, VAL_INT);
  });
  ASSERT(rc < 1000); /* an exit code, not a crash */
}

TEST(store, oom_exits_cleanly) {
  for (long n = 0; n < 3; n++) {
    int rc = ST_RUN({
      symtable_t *st = fresh();
      temp_varval_symbol_t b = mkbuf("x", false, VAL_INT, true);
      ah_fail_after(n);
      store_varval_buffer(st, &b, VAL_INT);
    });
    if (rc != ST_RETURNS && rc != INTERN_ERR)
      st_fail(__FILE__, __LINE__, "OOM at alloc %ld -> rc=%d", n, rc);
  }
}

FINDING(store, identifier_ownership_is_released_on_destroy) {
  /* store_varval_buffer() hands the strdup'ed identifier to the table as its
   * key and clears the buffer pointer; the table never frees keys, so every
   * variable leaks its name. */
  long b0 = ah_live();
  symtable_t *st = fresh();
  for (int i = 0; i < 10; i++) {
    temp_varval_symbol_t b = mkbuf(nm(i), false, VAL_INT, true);
    store_varval_buffer(st, &b, VAL_INT);
  }
  destroy_symtable(st);
  long leaked_with_vars = ah_live() - b0;
  b0 = ah_live();
  destroy_symtable(fresh());
  long leaked_empty = ah_live() - b0;
  ASSERT_EQ(leaked_with_vars - leaked_empty, 0);
}

/* ---------------------------------------------------------- get_unique_id */

TEST(unique_id, is_not_negative) { ASSERT(get_unique_id() >= 0); }

TEST(unique_id, strictly_increasing_by_one) {
  int prev = get_unique_id();
  for (int i = 0; i < 100000; i++) {
    int id = get_unique_id();
    ASSERT_EQ(id, prev + 1);
    prev = id;
  }
}

TEST(unique_id, shared_with_store_varval_buffer) {
  symtable_t *st = fresh();
  int before = get_unique_id();
  temp_varval_symbol_t b = mkbuf("x", false, VAL_INT, true);
  store_varval_buffer(st, &b, VAL_INT);
  int stored = find_local(st, "x")->details.var.unique_id;
  int after = get_unique_id();
  ASSERT(stored > before && stored < after);
}

TEST(unique_id, not_reset_by_symtable_init) {
  int a = get_unique_id();
  destroy_symtable(fresh());
  int b = get_unique_id();
  ASSERT(b > a);
}

/* ==========================================================================
 * TESTS 4g. memory balance and robustness
 * ========================================================================== */

/* Memory balance (leaks) and robustness of the public API under stress */
/* Allocations that survive destroy_symtable() of an *unused* table. */
static long baseline_leak(void) {
  long b0 = ah_live();
  destroy_symtable(fresh());
  return ah_live() - b0;
}

TEST(memory, enter_leave_releases_everything) {
  symtable_t *st = fresh();
  long b0 = ah_live();
  for (int i = 0; i < 500; i++) {
    enter_scope(st);
    ins_var(st, "a", VAL_INT, true, i);
    ins_var(st, "b", VAL_INT, true, i);
    leave_scope(st);
  }
  ASSERT_EQ(ah_live() - b0, 0);
}

TEST(memory, nested_enter_leave_releases_everything) {
  symtable_t *st = fresh();
  long b0 = ah_live();
  push_scopes(st, 40);
  for (int i = 0; i < 40; i++)
    leave_scope(st);
  ASSERT_EQ(ah_live() - b0, 0);
}

TEST(memory, find_symbol_allocates_nothing_that_stays) {
  symtable_t *st = fresh();
  push_scopes(st, 10);
  ins_var(st, "x", VAL_INT, true, 1);
  long b0 = ah_live();
  for (int i = 0; i < 5000; i++) {
    find_symbol(st, "x");
    find_symbol(st, "print");
    find_symbol(st, "nope");
  }
  ASSERT_EQ(ah_live() - b0, 0);
}

TEST(memory, find_local_and_find_function_allocate_nothing) {
  symtable_t *st = fresh();
  long b0 = ah_total();
  for (int i = 0; i < 1000; i++) {
    find_local(st, "print");
    find_function(st, "print");
    find_function(st, "nope");
  }
  ASSERT_EQ(ah_total() - b0, 0);
}

TEST(memory, failed_insert_does_not_leak) {
  symtable_t *st = fresh();
  ins_var(st, "x", VAL_INT, true, 1);
  long b0 = ah_live();
  sym_data_t d = var_data(VAL_INT, true, 2);
  for (int i = 0; i < 100; i++)
    ASSERT_NULL(insert_symbol(st, "x", &d));
  ASSERT_EQ(ah_live() - b0, 0);
}

TEST(memory, whole_scope_released_by_one_leave) {
  symtable_t *st = fresh();
  long b0 = ah_live();
  enter_scope(st);
  for (int i = 0; i < 300; i++)
    ins_var(st, nm(i), VAL_INT, true, i);
  ASSERT(ah_live() - b0 > 300);
  leave_scope(st);
  ASSERT_EQ(ah_live() - b0, 0);
}

TEST(memory, destroy_releases_all_scopes_and_symbols) {
  long empty = baseline_leak();
  long b0 = ah_live();
  symtable_t *st = fresh();
  for (int s = 0; s < 20; s++) {
    for (int i = 0; i < 25; i++)
      ins_var(st, nm(s * 25 + i), VAL_INT, true, i);
    enter_scope(st);
  }
  destroy_symtable(st);
  ASSERT_EQ(ah_live() - b0, empty);
}

TEST(memory, two_tables_destroyed_in_any_order) {
  long empty = baseline_leak();
  long b0 = ah_live();
  symtable_t *a = fresh(), *b = fresh();
  push_scopes(a, 3);
  push_scopes(b, 5);
  destroy_symtable(b);
  destroy_symtable(a);
  ASSERT_EQ(ah_live() - b0, 2 * empty);
}

/* --------------------------------------------- state after failed requests */

TEST(robust, failed_leave_then_normal_use) {
  symtable_t *st = fresh();
  for (int i = 0; i < 5; i++)
    ASSERT_NULL(leave_scope(st));
  enter_scope(st);
  ins_var(st, "x", VAL_INT, true, 1);
  ASSERT_NOT_NULL(find_symbol(st, "x"));
  leave_scope(st);
  ASSERT_NULL(leave_scope(st));
  ASSERT_EQ(depth(st), 1);
}

TEST(robust, failed_insert_then_normal_use) {
  symtable_t *st = fresh();
  sym_data_t d = var_data(VAL_INT, true, 1);
  ASSERT_NULL(insert_symbol(st, NULL, &d));
  ASSERT_NULL(insert_symbol(st, "x", NULL));
  ASSERT_NULL(insert_symbol(NULL, "x", &d));
  ASSERT_NOT_NULL(insert_symbol(st, "x", &d));
  ASSERT_NOT_NULL(find_local(st, "x"));
}

TEST(robust, null_arguments_never_crash) {
  symtable_t *st = fresh();
  ASSERT_RETURNS({
    destroy_symtable(NULL);
    (void)enter_scope(NULL);
    (void)leave_scope(NULL);
    (void)insert_symbol(NULL, NULL, NULL);
    (void)insert_symbol(st, NULL, NULL);
    (void)find_local(NULL, NULL);
    (void)find_symbol(NULL, NULL);
    (void)find_function(NULL, NULL);
    (void)get_global_scope(NULL);
    add_identifier_buffer(NULL, NULL);
  });
}

TEST(robust, interleaved_use_of_two_tables) {
  symtable_t *a = fresh(), *b = fresh();
  for (int i = 0; i < 200; i++) {
    symtable_t *t = (i % 2) ? a : b;
    if (i % 5 == 0)
      enter_scope(t);
    ins_var(t, nm(i), VAL_INT, true, i);
  }
  for (int i = 0; i < 200; i++) {
    symtable_t *t = (i % 2) ? a : b, *o = (i % 2) ? b : a;
    ASSERT_EQ(find_symbol(t, nm(i))->details.var.unique_id, i);
    ASSERT_NULL(find_symbol(o, nm(i)));
  }
}

TEST(robust, symbol_defined_after_many_scope_cycles) {
  symtable_t *st = fresh();
  for (int i = 0; i < 2000; i++) {
    enter_scope(st);
    if (i % 3 == 0)
      ins_var(st, "t", VAL_INT, true, i);
    leave_scope(st);
  }
  ins_var(st, "t", VAL_STRING, true, -1); /* global "t" never existed */
  ASSERT_EQ(find_symbol(st, "t")->details.var.type, VAL_STRING);
}

TEST(robust, insert_oom_sweep_never_corrupts_or_crashes) {
  long probe0 = ah_total();
  {
    symtable_t *p = fresh();
    sym_data_t d = var_data(VAL_INT, true, 1);
    long a0 = ah_total();
    insert_symbol(p, "x", &d);
    ASSERT(ah_total() - a0 >= 1);
    (void)probe0;
  }
  for (long n = 0; n < 6; n++) {
    int rc = ST_RUN({
      symtable_t *s = fresh();
      enter_scope(s);
      sym_data_t d = var_data(VAL_INT, true, 1);
      ah_fail_after(n);
      (void)insert_symbol(s, "x", &d);
    });
    if (rc != ST_RETURNS && rc != INTERN_ERR)
      st_fail(__FILE__, __LINE__, "OOM at alloc %ld -> rc=%d", n, rc);
  }
}

/* ==========================================================================
 * TESTS 4h. parser-like scenarios + randomized model test
 * ========================================================================== */

/* Parser-like scenarios (spec chapter 2) and a randomized model-based test */
/* Declare a user function the way the parser would. */
static sym_data_t *declare_func(symtable_t *st, const char *name, val_type_t ret,
                                int argc, const val_type_t *types,
                                char *const *names) {
  sym_data_t d = func_data(ret, argc);
  d.details.func.param_types = (val_type_t *)types;
  d.details.func.param_names = (char **)names;
  ASSERT_NOT_NULL(insert_symbol(st, name, &d));
  return find_function(st, (char *)name);
}

static void declare_param(symtable_t *st, const char *name, val_type_t t) {
  sym_data_t d = var_data(t, false, get_unique_id());
  d.details.var.is_param = true;
  ASSERT_NULL(find_local(st, name)); /* parser: redefinition check */
  ASSERT_NOT_NULL(insert_symbol(st, name, &d));
}

static void define_local(symtable_t *st, const char *name, val_type_t declared,
                         bool has_type, val_type_t expr, bool modifiable) {
  ASSERT_NULL(find_local(st, name)); /* parser: error 4 check */
  temp_varval_symbol_t b;
  memset(&b, 0, sizeof b);
  add_identifier_buffer(&b, name);
  b.has_type = has_type;
  b.type = declared;
  b.is_modifiable = modifiable;
  store_varval_buffer(st, &b, expr);
}

/* spec example: def factorial(n: Int): Int = ... ; @main def runFoo() */
TEST(scenario, factorial_program_from_the_spec) {
  symtable_t *st = fresh();
  val_type_t pt[] = {VAL_INT};
  char *pn[] = {"n"};
  sym_data_t *fac = declare_func(st, "factorial", VAL_INT, 1, pt, pn);
  sym_data_t *run = declare_func(st, "runFoo", VAL_UNIT, 0, NULL, NULL);
  run->details.func.is_main = true;

  /* body of factorial: params + locals in a function scope */
  enter_scope(st);
  declare_param(st, "n", VAL_INT);
  define_local(st, "result", VAL_UNKNOWN, false, VAL_INT, true); /* var */
  define_local(st, "i", VAL_UNKNOWN, false, VAL_INT, true);      /* var i = n */
  ASSERT_EQ(find_symbol(st, "n")->details.var.is_param, true);
  ASSERT(!find_symbol(st, "n")->details.var.is_modifiable); /* assign -> err 7 */
  ASSERT(find_symbol(st, "result")->details.var.is_modifiable);
  enter_scope(st); /* while body */
  ASSERT_NOT_NULL(find_symbol(st, "result"));
  ASSERT_NOT_NULL(find_symbol(st, "i"));
  ASSERT_NULL(find_local(st, "result"));
  leave_scope(st);
  /* recursion inside the body: own function visible */
  ASSERT_PTR_EQ(find_function(st, "factorial"), fac);
  leave_scope(st);
  ASSERT_NULL(find_symbol(st, "n")); /* parameters are gone after the body */
  ASSERT_NULL(find_symbol(st, "result"));

  /* body of runFoo */
  enter_scope(st);
  define_local(st, "n", VAL_UNKNOWN, false, VAL_INT, false); /* val n */
  define_local(st, "result", VAL_UNKNOWN, false, VAL_INT, false);
  ASSERT_NOT_NULL(find_function(st, "print"));
  ASSERT_NOT_NULL(find_function(st, "readInt"));
  ASSERT(!find_symbol(st, "n")->details.var.is_modifiable);
  leave_scope(st);

  ASSERT_EQ(depth(st), 1);
  ASSERT(find_function(st, "runFoo")->details.func.is_main);
  ASSERT_EQ(find_function(st, "factorial")->details.func.param_count, 1);
}

TEST(scenario, function_parameters_are_immutable_local_variables) {
  symtable_t *st = fresh();
  enter_scope(st);
  declare_param(st, "a", VAL_INT);
  declare_param(st, "b", VAL_STRING);
  const char *names[] = {"a", "b"};
  for (int i = 0; i < 2; i++) {
    sym_data_t *d = find_local(st, names[i]);
    ASSERT_EQ(d->kind, SYM_VAR);
    ASSERT(d->details.var.is_param);
    ASSERT(!d->details.var.is_modifiable);
  }
  /* duplicate parameter name -> parser sees find_local != NULL (error 4) */
  ASSERT_NOT_NULL(find_local(st, "a"));
  sym_data_t dup = var_data(VAL_INT, false, 0);
  ASSERT_NULL(insert_symbol(st, "a", &dup));
}

TEST(scenario, if_else_branches_have_separate_scopes) {
  symtable_t *st = fresh();
  enter_scope(st); /* function body */
  define_local(st, "x", VAL_UNKNOWN, false, VAL_INT, true);
  enter_scope(st); /* then */
  define_local(st, "t", VAL_UNKNOWN, false, VAL_INT, false);
  define_local(st, "x", VAL_UNKNOWN, false, VAL_STRING, false); /* shadow */
  ASSERT_EQ(find_symbol(st, "x")->details.var.type, VAL_STRING);
  leave_scope(st);
  enter_scope(st); /* else */
  ASSERT_NULL(find_symbol(st, "t"));
  ASSERT_EQ(find_symbol(st, "x")->details.var.type, VAL_INT);
  define_local(st, "t", VAL_UNKNOWN, false, VAL_STRING, false); /* ok again */
  leave_scope(st);
  ASSERT_NULL(find_symbol(st, "t"));
}

TEST(scenario, variable_used_before_definition_is_undefined) {
  symtable_t *st = fresh();
  enter_scope(st);
  ASSERT_NULL(find_symbol(st, "late")); /* -> error 3 */
  define_local(st, "late", VAL_UNKNOWN, false, VAL_INT, true);
  ASSERT_NOT_NULL(find_symbol(st, "late"));
}

TEST(scenario, variable_outside_its_block_is_undefined) {
  symtable_t *st = fresh();
  enter_scope(st);
  enter_scope(st);
  define_local(st, "inner", VAL_UNKNOWN, false, VAL_INT, true);
  leave_scope(st);
  ASSERT_NULL(find_symbol(st, "inner")); /* -> error 3 */
}

TEST(scenario, redefinition_in_same_block_is_detected_by_find_local) {
  symtable_t *st = fresh();
  enter_scope(st);
  define_local(st, "x", VAL_UNKNOWN, false, VAL_INT, true);
  ASSERT_NOT_NULL(find_local(st, "x")); /* -> error 4 */
  enter_scope(st);
  ASSERT_NULL(find_local(st, "x")); /* nested block: shadowing allowed */
}

TEST(scenario, user_function_redefinition_and_builtin_clash_detected) {
  symtable_t *st = fresh();
  ASSERT_NOT_NULL(declare_func(st, "foo", VAL_INT, 0, NULL, NULL));
  sym_data_t again = func_data(VAL_INT, 0);
  ASSERT_NULL(insert_symbol(st, "foo", &again));     /* error 4 */
  ASSERT_NULL(insert_symbol(st, "readInt", &again)); /* error 4 */
  ASSERT_NOT_NULL(find_function(st, "foo"));
}

TEST(scenario, return_type_inferred_after_the_body_persists) {
  symtable_t *st = fresh();
  sym_data_t d = func_data(VAL_UNKNOWN, 0);
  d.details.func.ret_valid = false;
  d.details.func.explicit_ret = false;
  insert_symbol(st, "f", &d);
  /* ... parse body ... */
  sym_data_t *f = find_function(st, "f");
  f->details.func.ret_type = VAL_DOUBLE;
  f->details.func.ret_valid = true;
  push_scopes(st, 3);
  ASSERT_EQ(find_function(st, "f")->details.func.ret_type, VAL_DOUBLE);
  ASSERT(find_function(st, "f")->details.func.ret_valid);
}

TEST(scenario, call_checks_use_signature_stored_in_symtable) {
  symtable_t *st = fresh();
  val_type_t pt[] = {VAL_INT, VAL_DOUBLE, VAL_STRING};
  char *pn[] = {"a", "b", "c"};
  declare_func(st, "f", VAL_BOOLEAN, 3, pt, pn);
  func_info_t *f = &find_function(st, "f")->details.func;
  ASSERT_EQ(f->param_count, 3);
  for (int i = 0; i < 3; i++) {
    ASSERT_EQ(f->param_types[i], pt[i]);
    ASSERT_STR_EQ(f->param_names[i], pn[i]);
  }
  /* builtins can be checked the same way */
  func_info_t *sub = &find_function(st, "subStr")->details.func;
  ASSERT_EQ(sub->param_count, 3);
  ASSERT_EQ(sub->param_types[1], VAL_INT);
}

TEST(scenario, program_with_200_functions_with_20_locals_each) {
  symtable_t *st = fresh();
  for (int f = 0; f < 200; f++)
    declare_func(st, nm(f), VAL_INT, 0, NULL, NULL);
  for (int f = 0; f < 200; f++) {
    enter_scope(st);
    for (int v = 0; v < 20; v++)
      define_local(st, nm(1000 + v), VAL_UNKNOWN, false, VAL_INT, v % 2);
    ASSERT_NOT_NULL(find_function(st, (char *)nm((f + 1) % 200)));
    ASSERT_EQ(find_symbol(st, nm(1019))->details.var.is_modifiable, 1);
    leave_scope(st);
    ASSERT_NULL(find_symbol(st, nm(1000)));
  }
  ASSERT_EQ(depth(st), 1);
}

TEST(scenario, deeply_nested_while_and_if_blocks) {
  symtable_t *st = fresh();
  enter_scope(st);
  for (int level = 0; level < 150; level++) {
    enter_scope(st);
    define_local(st, nm(level), VAL_UNKNOWN, false, VAL_INT, true);
    for (int k = 0; k <= level; k++)
      ASSERT_NOT_NULL(find_symbol(st, nm(k)));
    ASSERT_NULL(find_symbol(st, nm(level + 1)));
  }
  for (int level = 149; level >= 0; level--) {
    ASSERT_NOT_NULL(find_local(st, nm(level)));
    leave_scope(st);
    ASSERT_NULL(find_symbol(st, nm(level)));
  }
}

TEST(scenario, double_variable_initialised_with_int_keeps_double_type) {
  symtable_t *st = fresh();
  enter_scope(st);
  define_local(st, "d", VAL_DOUBLE, true, VAL_INT, true); /* var d: Double = 1 */
  ASSERT_EQ(find_symbol(st, "d")->details.var.type, VAL_DOUBLE);
}

/* ---------------------------------------------------------- model-based */

#define MODEL_DEPTH 24
#define MODEL_NAMES 40
#define MODEL_CAP 64

typedef struct {
  int name[MODEL_CAP];
  int tag[MODEL_CAP];
  int func[MODEL_CAP];
  int n;
} mscope_t;

static const char *mname(int i) {
  static const char *special[] = {"print", "chr", "readInt", "x", "y", ""};
  if (i < 6)
    return special[i];
  return nm(i);
}

static int mfind(const mscope_t *s, int name) {
  for (int i = 0; i < s->n; i++)
    if (s->name[i] == name)
      return i;
  return -1;
}

static void run_model(unsigned long long seed, int ops) {
  symtable_t *st = fresh();
  mscope_t m[MODEL_DEPTH + 1];
  void *scope_ptr[MODEL_DEPTH + 1];
  memset(m, 0, sizeof m);
  int d = 1;
  scope_ptr[0] = st->global_scope;
  /* model of the global scope: the builtins that the name set can hit */
  for (int i = 0; i < 3; i++) {
    m[0].name[m[0].n] = i;
    m[0].tag[m[0].n] = -1000 - i;
    m[0].func[m[0].n] = 1;
    m[0].n++;
  }
  unsigned long long rs = seed * 0x9E3779B97F4A7C15ull + 12345;
  int next_tag = 1;

  for (int step = 0; step < ops; step++) {
    int op = (int)(rng_next(&rs) % 100);
    int name = (int)(rng_next(&rs) % MODEL_NAMES);
    /* skew towards a few popular names so shadowing is frequent */
    if (rng_next(&rs) % 3 == 0)
      name = (int)(rng_next(&rs) % 6);
    const char *key = mname(name);

    if (op < 30) { /* insert */
      int as_func = rng_next(&rs) % 5 == 0;
      sym_data_t sd = as_func ? func_data(VAL_INT, next_tag)
                              : var_data(VAL_INT, true, next_tag);
      symtable_t *r = insert_symbol(st, key, &sd);
      int exists = mfind(&m[d - 1], name) >= 0;
      if (exists) {
        if (r != NULL)
          st_fail(__FILE__, __LINE__, "seed %llu step %d: duplicate '%s' accepted",
                  seed, step, key);
      } else {
        if (r == NULL)
          st_fail(__FILE__, __LINE__, "seed %llu step %d: insert '%s' refused",
                  seed, step, key);
        mscope_t *s = &m[d - 1];
        if (s->n >= MODEL_CAP)
          st_fail(__FILE__, __LINE__, "model overflow");
        s->name[s->n] = name;
        s->tag[s->n] = next_tag;
        s->func[s->n] = as_func;
        s->n++;
      }
      next_tag++;
    } else if (op < 42) { /* enter */
      if (d < MODEL_DEPTH) {
        if (enter_scope(st) != st)
          st_fail(__FILE__, __LINE__, "seed %llu step %d: enter failed", seed,
                  step);
        scope_ptr[d] = stack_get_top(st->stack_ptr);
        memset(&m[d], 0, sizeof m[d]);
        d++;
      }
    } else if (op < 56) { /* leave */
      symtable_t *r = leave_scope(st);
      if (d > 1) {
        if (r != st)
          st_fail(__FILE__, __LINE__, "seed %llu step %d: leave failed", seed,
                  step);
        d--;
      } else if (r != NULL) {
        st_fail(__FILE__, __LINE__, "seed %llu step %d: left the global scope",
                seed, step);
      }
    } else if (op < 72) { /* find_local */
      sym_data_t *r = find_local(st, key);
      int i = mfind(&m[d - 1], name);
      if ((i >= 0) != (r != NULL))
        st_fail(__FILE__, __LINE__, "seed %llu step %d: find_local '%s'", seed,
                step, key);
      if (r && i >= 0 && m[d - 1].tag[i] > 0 &&
          (m[d - 1].func[i] ? r->details.func.param_count
                            : r->details.var.unique_id) != m[d - 1].tag[i])
        st_fail(__FILE__, __LINE__, "seed %llu step %d: wrong data for '%s'",
                seed, step, key);
    } else if (op < 92) { /* find_symbol */
      sym_data_t *r = find_symbol(st, key);
      int lvl = -1, idx = -1;
      for (int s = d - 1; s >= 0 && lvl < 0; s--)
        if ((idx = mfind(&m[s], name)) >= 0)
          lvl = s;
      if ((lvl >= 0) != (r != NULL))
        st_fail(__FILE__, __LINE__, "seed %llu step %d: find_symbol '%s'", seed,
                step, key);
      if (r && m[lvl].tag[idx] > 0) {
        int got = m[lvl].func[idx] ? r->details.func.param_count
                                   : r->details.var.unique_id;
        if (got != m[lvl].tag[idx])
          st_fail(__FILE__, __LINE__,
                  "seed %llu step %d: find_symbol '%s' hit level %d, wanted %d",
                  seed, step, key, lvl, 0);
        if (r->kind != (m[lvl].func[idx] ? SYM_FUNC : SYM_VAR))
          st_fail(__FILE__, __LINE__, "seed %llu step %d: wrong kind", seed,
                  step);
      }
      if (r && lvl == 0 && m[0].tag[idx] < -999 && r->kind != SYM_FUNC)
        st_fail(__FILE__, __LINE__, "builtin '%s' lost its kind", key);
    } else { /* find_function */
      sym_data_t *r = find_function(st, (char *)key);
      int i = mfind(&m[0], name);
      int want = (i >= 0 && m[0].func[i]);
      if (want != (r != NULL))
        st_fail(__FILE__, __LINE__, "seed %llu step %d: find_function '%s'",
                seed, step, key);
    }

    /* structural invariants after every operation */
    if (stack_stored_cnt(st->stack_ptr) != (size_t)d)
      st_fail(__FILE__, __LINE__, "seed %llu step %d: depth %zu != model %d",
              seed, step, stack_stored_cnt(st->stack_ptr), d);
    for (int s = 0; s < d; s++)
      if (st->stack_ptr->val_ptr[s] != scope_ptr[s])
        st_fail(__FILE__, __LINE__, "seed %llu step %d: scope %d changed",
                seed, step, s);
  }
  destroy_symtable(st);
}

#define MODEL_TEST(a, b)                                                       \
  TEST(model, seeds_##a##_to_##b) {                                            \
    for (unsigned long long s = a; s <= b; s++)                                \
      run_model(s, 2500);                                                      \
  }

MODEL_TEST(1, 25)
MODEL_TEST(26, 50)
MODEL_TEST(51, 75)
MODEL_TEST(76, 100)
MODEL_TEST(101, 125)
MODEL_TEST(126, 150)

TEST(model, long_run_20000_operations) { run_model(424242, 20000); }

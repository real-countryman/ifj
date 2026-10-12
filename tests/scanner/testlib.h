/**
 * @file tests/scanner/testlib.h
 * @brief Minimal header-only unit-test framework (no third-party deps).
 *
 * AI-ASSISTED (Claude). Prompt: "Generate Makefile-integrated TDD unit tests
 * for the IFJ26 lexer and dynamic string module based on the attached spec."
 *
 * Model: a "group" is a function registered with RUN(); a "case" is one
 * t_begin(...) .. next t_begin(...). Failures are counted per case.
 * Usage:  ./test_xxx [FILTER]   -> run only groups whose name contains FILTER.
 */
#ifndef TESTLIB_H
#define TESTLIB_H

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int t_groups = 0, t_groups_failed = 0;
static int t_cases = 0, t_cases_failed = 0, t_case_bad = 0;
static int t_tok = -1;
static const char *t_ctx = "";
static const char *t_filter = NULL;

static inline const char *
t_s (const char *p)
{
  return p ? p : "(null)";
}

/* Print a string with escapes, truncated to keep the output readable. */
static inline void
t_show (const char *s)
{
  int n = 0;
  putchar ('"');
  for (; s && *s; s++)
    {
      unsigned char c = (unsigned char)*s;
      if (++n > 70)
        {
          fputs ("...", stdout);
          break;
        }
      if (c == '\n')
        fputs ("\\n", stdout);
      else if (c == '\t')
        fputs ("\\t", stdout);
      else if (c == '\r')
        fputs ("\\r", stdout);
      else if (c == '"')
        fputs ("\\\"", stdout);
      else if (c < 32 || c > 126)
        printf ("\\x%02X", c);
      else
        putchar (c);
    }
  putchar ('"');
}

/* Start a new test case; ctx is shown when the case fails (usually the input).
 */
static inline void
t_begin (const char *ctx)
{
  t_ctx = ctx;
  t_tok = -1;
  t_case_bad = 0;
  t_cases++;
}

static inline void
t_fail (const char *file, int line, const char *fmt, ...)
{
  if (!t_case_bad)
    {
      t_case_bad = 1;
      t_cases_failed++;
    }
  printf ("    FAIL %s:%d: ", file, line);
  va_list ap;
  va_start (ap, fmt);
  vprintf (fmt, ap);
  va_end (ap);
  printf ("\n         case: ");
  t_show (t_ctx);
  if (t_tok >= 0)
    printf ("  (token #%d)", t_tok);
  printf ("\n");
}

/* CHECK aborts the current function on failure, EXPECT_* only records it. */
#define CHECK(c)                                                              \
  do                                                                          \
    {                                                                         \
      if (!(c))                                                               \
        {                                                                     \
          t_fail (__FILE__, __LINE__, "%s", #c);                              \
          return;                                                             \
        }                                                                     \
    }                                                                         \
  while (0)

#define EXPECT(c)                                                             \
  do                                                                          \
    {                                                                         \
      if (!(c))                                                               \
        t_fail (__FILE__, __LINE__, "%s", #c);                                \
    }                                                                         \
  while (0)

#define EXPECT_INT(a, e)                                                      \
  do                                                                          \
    {                                                                         \
      long long a_ = (long long)(a), e_ = (long long)(e);                     \
      if (a_ != e_)                                                           \
        t_fail (__FILE__, __LINE__, "%s: expected %lld, got %lld", #a, e_,    \
                a_);                                                          \
    }                                                                         \
  while (0)

#define EXPECT_STR(a, e)                                                      \
  do                                                                          \
    {                                                                         \
      const char *a_ = (a);                                                   \
      const char *e_ = (e);                                                   \
      if ((a_ == NULL || e_ == NULL) ? (a_ != e_) : (strcmp (a_, e_) != 0))   \
        t_fail (__FILE__, __LINE__, "%s: expected \"%.70s\", got \"%.70s\"",  \
                #a, t_s (e_), t_s (a_));                                      \
    }                                                                         \
  while (0)

#define EXPECT_DBL(a, e)                                                      \
  do                                                                          \
    {                                                                         \
      double a_ = (a), e_ = (e);                                              \
      double d_ = a_ - e_;                                                    \
      double m_ = e_ < 0 ? -e_ : e_;                                          \
      if (d_ < 0)                                                             \
        d_ = -d_;                                                             \
      if (d_ > 1e-12 * (m_ > 1 ? m_ : 1))                                     \
        t_fail (__FILE__, __LINE__, "%s: expected %.17g, got %.17g", #a, e_,  \
                a_);                                                          \
    }                                                                         \
  while (0)

static inline void
t_init (int argc, char **argv)
{
  if (argc > 1 && argv[1][0] != '\0')
    t_filter = argv[1];
}

static inline void
t_run_group (const char *name, void (*fn) (void))
{
  if (t_filter && !strstr (name, t_filter))
    return;
  int c0 = t_cases, f0 = t_cases_failed;
  printf ("[ RUN  ] %s\n", name);
  fflush (stdout);
  fn ();
  t_groups++;
  int n = t_cases - c0, f = t_cases_failed - f0;
  if (f)
    {
      t_groups_failed++;
      printf ("[ FAIL ] %s (%d of %d cases failed)\n", name, f, n);
    }
  else
    {
      printf ("[  OK  ] %s (%d cases)\n", name, n);
    }
  fflush (stdout);
}

#define RUN(fn) t_run_group (#fn, fn)

static inline int
t_summary (const char *suite)
{
  printf ("\n== %s: %d groups (%d failed), %d cases (%d failed) ==\n", suite,
          t_groups, t_groups_failed, t_cases, t_cases_failed);
  return t_cases_failed ? 1 : 0;
}

#endif

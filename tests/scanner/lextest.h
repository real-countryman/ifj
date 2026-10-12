/**
 * @file tests/scanner/lextest.h
 * @brief Helpers for lexer tests: feed a string to stdin and compare the
 *        produced token stream with an expected one.
 *
 * Token types and keywords live in one enum (TokenTypeKeyword), so a keyword
 * is just a token whose type is KEYWORD_*; there is no TYPE_KEYWORD and no
 * att.keyword any more.
 *
 * AI-ASSISTED (Claude). Prompt: "Generate Makefile-integrated TDD unit tests
 * for the IFJ26 lexer and dynamic string module based on the attached spec."
 */
#ifndef LEXTEST_H
#define LEXTEST_H

#include "../../src/error.h"
#include "../../src/scanner.h"
#include "testlib.h"
#include <stdlib.h>
#include <string.h>

#define X_ERR_TYPE                                                            \
  (-9999) /* marker: "get_next_token must return SCANNER_ERR" */

typedef struct
{
  int type;
  const char *s;
  long long i;
  double d;
} exp_t;

#define X_ID(str) { TYPE_IDENTIFIER, (str), 0, 0.0 }
#define X_STR(str) { TYPE_STRING, (str), 0, 0.0 }
#define X_INT(v) { TYPE_INT, NULL, (long long)(v), 0.0 }
#define X_DBL(v) { TYPE_DOUBLE, NULL, 0, (v) }
#define X_EOF { TYPE_EOF, NULL, 0, 0.0 }
#define X_ERR { X_ERR_TYPE, NULL, 0, 0.0 }
#define X_TOK(t) { (int)(t), NULL, 0, 0.0 }
/* A keyword is a plain token type now: X_KW(KEYWORD_IF) == X_TOK(KEYWORD_IF) */
#define X_KW(k) X_TOK (k)

/* Token types that lex_seq silently skips (e.g. EOL/INDENT/DEDENT, if the
 * lexer emits them). X_ERR_TYPE = unused slot. */
static int t_skip[3] = { X_ERR_TYPE, X_ERR_TYPE, X_ERR_TYPE };

static FILE *g_input = NULL;

/* Replace stdin by a stream containing exactly `src`. */
static inline void
lex_feed (const char *src)
{
  FILE *f = tmpfile ();
  if (!f)
    {
      perror ("tmpfile");
      exit (2);
    }
  fputs (src, f);
  rewind (f);
  FILE *old = g_input;
  g_input = f;
  stdin = f;
  if (old)
    fclose (old);
}

static inline int
lex_next (token_t *t)
{
  memset (t, 0, sizeof *t);
  return get_next_token (t);
}

static inline int
lex_owns_string (const token_t *t)
{
  return t->type == TYPE_IDENTIFIER || t->type == TYPE_STRING;
}

/* The scanner keeps indent/dedent state in static variables. After an error
 * (or an early-finished case) that state would leak into the next case, which
 * does not happen in the real compiler (it exits on the first error). Feed an
 * empty input and read until EOF: the scanner emits the pending DEDENTs and
 * then resets its state. Not counted as a test check. */
static inline void
lex_reset_scanner (void)
{
  lex_feed ("");
  for (int guard = 0; guard < 256; guard++)
    {
      token_t t;
      int rc = lex_next (&t);
      if (rc != EXIT_SUCCESS || t.type == TYPE_EOF)
        break;
      if (lex_owns_string (&t))
        free (t.att.string);
    }
}

static inline void lex_seq_body (const char *src, const exp_t *e, size_t n);

/* One test case: lex `src`, compare with e[0..n-1], then reset the scanner. */
static inline void
lex_seq (const char *src, const exp_t *e, size_t n)
{
  lex_seq_body (src, e, n);
  lex_reset_scanner ();
}

static inline void
lex_seq_body (const char *src, const exp_t *e, size_t n)
{
  t_begin (src);
  lex_feed (src);
  for (size_t i = 0; i < n && !t_case_bad; i++)
    {
      token_t t;
      int rc, skipped;
      do
        {
          t_tok = (int)i;
          rc = lex_next (&t);
          skipped = 0;
          if (rc == EXIT_SUCCESS)
            {
              for (int k = 0; k < 3; k++)
                {
                  if (t_skip[k] != X_ERR_TYPE && (int)t.type == t_skip[k]
                      && e[i].type != t_skip[k])
                    skipped = 1;
                }
            }
        }
      while (skipped);

      if (e[i].type == X_ERR_TYPE)
        {
          if (rc == EXIT_SUCCESS && lex_owns_string (&t))
            free (t.att.string);
          EXPECT_INT (rc, SCANNER_ERR);
          return;
        }
      EXPECT_INT (rc, EXIT_SUCCESS);
      if (rc != EXIT_SUCCESS)
        return;
      EXPECT_INT (t.type, e[i].type);
      int same = ((int)t.type == e[i].type);
      switch (t.type)
        {
        case TYPE_IDENTIFIER:
        case TYPE_STRING:
          if (same)
            EXPECT_STR (t.att.string, e[i].s);
          free (t.att.string);
          break;
        case TYPE_INT:
          if (same)
            EXPECT_INT (t.att.integer, e[i].i);
          break;
        case TYPE_DOUBLE:
          if (same)
            EXPECT_DBL (t.att.decimal, e[i].d);
          break;
        default:
          /* operators, punctuation and KEYWORD_*: the type is the whole
           * token, there is no attribute to compare */
          break;
        }
    }
}

/* SEQ("source", X_ID("a"), X_INT(5), X_EOF);  -> one test case */
#define SEQ(src, ...)                                                         \
  do                                                                          \
    {                                                                         \
      const exp_t seq_[] = { __VA_ARGS__ };                                   \
      lex_seq ((src), seq_, sizeof seq_ / sizeof seq_[0]);                    \
    }                                                                         \
  while (0)

#endif
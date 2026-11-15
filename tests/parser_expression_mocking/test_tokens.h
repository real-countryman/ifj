/**
 * @file tests/parser_expression_mocking/test_tokens.h
 * @brief Shared helpers for building token scripts for the mock scanner.
 *
 * Token layout (matches what src/scanner.c produces):
 *   - a logical line ends with TYPE_LF; blank/comment-only lines produce
 *     nothing
 *   - a block is   <header> LF INDENT stmt LF stmt LF ... DEDENT
 *     (the last LF is missing when the file ends without a newline; the
 *     scanner then emits DEDENT directly before EOF)
 *   - a statement that ends with a block is followed directly by the next
 *     statement (its LF was already emitted before the DEDENT)
 *   - LF inside parentheses is whitespace and never reaches the parser
 *   - '()' is TYPE_LPAREN TYPE_RPAREN (TYPE_UNIT is unused)
 *   - `ifj26`, `main`, `to`, `until`, `by`, member names are identifiers
 */
#ifndef TEST_TOKENS_H
#define TEST_TOKENS_H

#include "mock_scanner.h"
#include "scanner.h"
#include <string.h>

static inline token_t mk(TokenType t) {
  token_t x;
  memset(&x, 0, sizeof x);
  x.type = t;
  return x;
}
static inline token_t mk_str(TokenType t, const char *s) {
  token_t x = mk(t);
  x.att.string = (char *)s;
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

/* ')' that came after a line break inside the parentheses (spec 1.2) */
static inline token_t mk_rp_nl(void) {
  token_t x = mk(TYPE_RPAREN);
  x.nl_before = true;
  return x;
}

#define TY(x) mk(TYPE_##x)
#define KW(x) mk(KEYWORD_##x)
#define ID(s) mk_str(TYPE_IDENTIFIER, (s))
#define LIT_INT(v) mk_int(v)
#define LIT_DBL(v) mk_dbl(v)
#define LIT_STR(s) mk_str(TYPE_STRING, (s))

/* short names for the most common tokens */
#define LF TY(LF)
#define LP TY(LPAREN)
#define RP TY(RPAREN)
#define RP_NL mk_rp_nl()
#define COMMA TY(SEPERATOR)
#define SEMI TY(SEMICOLON)
#define INDENT TY(INDENT)
#define DEDENT TY(DEDENT)
#define END TY(EOF)

/* INTERPOLATEDS: scanner.h has no dedicated token for s"...". By default an
 * interpolated string is assumed to reach the parser as the identifier `s`
 * immediately followed by a string literal. Override with
 * -DINTERP(x)=... if your scanner does it differently. */
#ifndef INTERP
#define INTERP(str) ID("s"), LIT_STR(str)
#endif

/* Append tokens to the mock script. */
#define PUSH(...)                                                              \
  do {                                                                         \
    token_t seq_[] = {__VA_ARGS__};                                            \
    for (size_t i_ = 0; i_ < sizeof seq_ / sizeof seq_[0]; i_++)               \
      mock_push(seq_[i_]);                                                     \
  } while (0)

/* Count tokens in a list (compile-time). */
#define NTOK(...) (sizeof((token_t[]){__VA_ARGS__}) / sizeof(token_t))

#endif

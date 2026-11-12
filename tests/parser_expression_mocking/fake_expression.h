/**
 * @file tests/parser_expression_mocking/fake_expression.h
 * @brief Stand-in for src/parser/expression.c
 *        (`int parse_expression(token_t *next_token, token_t *lookahead_token)`)
 *        so parser.c can be tested without the real expression parser.
 *
 * Contract it implements (same as the real module):
 *   - on entry, *next_token holds the first token of the expression,
 *   - lookahead_token is NULL, or the token after *next_token that the caller
 *     already read from the scanner; it is used once as the second token and
 *     the scanner is only asked for the tokens after it,
 *   - it consumes one expression and returns EXIT_SUCCESS,
 *   - on return, *next_token holds the first token after the expression,
 *   - a missing operand / unclosed parenthesis ends the program with
 *     exit(SYNTAX_ERR); a scanner failure ends it with the scanner's code.
 *
 * It is deliberately permissive: it accepts
 *   operand    INT DOUBLE STRING true false ()  ( expr )  identifier
 *              s"..." (identifier `s` + string, see INTERP in test_tokens.h)
 *   postfix    call (args)(args)...   member .id   .id(args)...
 *   prefix     - !
 *   binary     + - * / < <= > >= == != && ||
 * with no precedence or associativity checks (that is expression.c's job and
 * is covered by tests/parser/test_expression.c). `if` is NOT an operand:
 * if-expressions (CONTROL) must be handled by parser.c.
 *
 * Every call is logged so tests can check what parser.c delegated.
 */
#ifndef FAKE_EXPRESSION_H
#define FAKE_EXPRESSION_H

#include "scanner.h"
#include <stdbool.h>
#include <stddef.h>

typedef struct {
  token_t first;   /**< *next_token when parse_expression was called */
  bool has_second; /**< lookahead_token was not NULL */
  token_t second;  /**< *lookahead_token, if has_second */
  token_t stop;    /**< *next_token when it returned */
} fake_expr_call_t;

/** Forget the call log (used as a test fixture). */
void fake_expr_reset(void);

/** Number of parse_expression calls so far. */
size_t fake_expr_calls(void);

/** The idx-th logged call (0-based), NULL if out of range. */
const fake_expr_call_t *fake_expr_call(size_t idx);

/** Was some expression started at identifier `name`? Returns the call or
 *  NULL. */
const fake_expr_call_t *fake_expr_started_at_id(const char *name);

#endif

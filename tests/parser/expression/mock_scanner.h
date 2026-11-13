/**
 * @file tests/parser/expression/mock_scanner.h
 * @brief Scripted replacement for the real scanner (get_next_token,
 *        get_source_pos). The expression parser is the unit under test, so
 *        the scanner is the only dependency that is replaced.
 */
#ifndef EXPR_MOCK_SCANNER_H
#define EXPR_MOCK_SCANNER_H

#include "scanner.h"
#include <stddef.h>

/** Forget all queued tokens, reset counters, disable failure injection. */
void mock_reset(void);

/** Append a token to the script. When the script is used up, the mock keeps
 *  returning TYPE_EOF (like the real scanner at the end of input). */
void mock_push(token_t tok);

/** Make the idx-th (0-based) call of get_next_token return SCANNER_ERR. */
void mock_fail_at(long idx);

/** Make the idx-th (0-based) call of get_next_token return `code`. */
void mock_fail_with(long idx, int code);

/** Number of scripted tokens that have not been handed out yet. */
size_t mock_unread(void);

/** Number of get_next_token calls so far. */
size_t mock_calls(void);

#endif

/**
 * @file tests/parser_expression_mocking/mock_scanner.h
 * @brief Scripted replacement for the real scanner (get_next_token,
 *        get_source_pos). The parser is the unit under test, so the scanner is
 *        the only dependency that is replaced.
 */
#ifndef MOCK_SCANNER_H
#define MOCK_SCANNER_H

#include "scanner.h"
#include <stddef.h>

/** Forget all queued tokens, reset counters, disable failure injection. */
void mock_reset(void);

/** Append a token to the script. After the script is exhausted the mock
 *  returns TYPE_EOF forever (like a real scanner at end of input). */
void mock_push(token_t tok);

/** Make the idx-th (0-based) call of get_next_token return SCANNER_ERR. */
void mock_fail_at(long idx);

/** Make the idx-th (0-based) call of get_next_token return `code`
 *  (e.g. INTERN_ERR). */
void mock_fail_with(long idx, int code);

/** Number of scripted tokens the parser has NOT been handed yet. */
size_t mock_unread(void);

/** Number of get_next_token calls so far. */
size_t mock_calls(void);

#endif

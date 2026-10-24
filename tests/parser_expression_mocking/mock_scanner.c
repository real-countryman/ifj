/**
 * @file tests/parser_expression_mocking/mock_scanner.c
 * @brief Scripted scanner used by the parser and expression tests.
 */
#include "mock_scanner.h"
#include "error.h"
#include <stdlib.h>
#include <string.h>

#define MOCK_MAX_TOKENS 8192

static token_t script[MOCK_MAX_TOKENS];
static size_t script_len;
static size_t script_pos;
static size_t call_count;
static long fail_idx = -1;
static int fail_code = SCANNER_ERR;

void mock_reset(void) {
  memset(script, 0, sizeof script);
  script_len = script_pos = call_count = 0;
  fail_idx = -1;
  fail_code = SCANNER_ERR;
}

void mock_push(token_t tok) {
  if (script_len >= MOCK_MAX_TOKENS) {
    abort(); /* test bug: script too long */
  }
  script[script_len++] = tok;
}

void mock_fail_at(long idx) { mock_fail_with(idx, SCANNER_ERR); }

void mock_fail_with(long idx, int code) {
  fail_idx = idx;
  fail_code = code;
}

size_t mock_unread(void) { return script_len - script_pos; }

size_t mock_calls(void) { return call_count; }

int get_next_token(token_t *token_ptr) {
  size_t idx = call_count++;
  if (fail_idx >= 0 && idx == (size_t)fail_idx) {
    return fail_code;
  }
  if (script_pos < script_len) {
    *token_ptr = script[script_pos++];
  } else {
    memset(token_ptr, 0, sizeof *token_ptr);
    token_ptr->type = TYPE_EOF;
  }
  return EXIT_SUCCESS;
}

source_pos *get_source_pos(void) {
  static source_pos pos = {1, 1};
  return &pos;
}

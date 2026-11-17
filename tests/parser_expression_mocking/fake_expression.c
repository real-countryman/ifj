/**
 * @file tests/parser_expression_mocking/fake_expression.c
 * @brief Permissive fake of parse_expression(), see fake_expression.h.
 */
#include "fake_expression.h"
#include "error.h"
#include <stdlib.h>
#include <string.h>

#include "expression.h" /* the prototypes parser.c links against */

/* the caller's lookahead token, set on entry to parse_expression() */
static token_t *tok;
/* the second token handed in by the caller, NULL once it was used */
static token_t *pending;

#define FAKE_MAX_CALLS 4096

static fake_expr_call_t call_log[FAKE_MAX_CALLS];
static size_t call_count;

void fake_expr_reset(void) { call_count = 0; }

size_t fake_expr_calls(void) { return call_count; }

const fake_expr_call_t *fake_expr_call(size_t idx) {
  if (idx >= call_count || idx >= FAKE_MAX_CALLS)
    return NULL;
  return &call_log[idx];
}



const fake_expr_call_t *fake_expr_started_at_id(const char *name) {
  for (size_t i = 0; i < call_count && i < FAKE_MAX_CALLS; i++) {
    const token_t *t = &call_log[i].first;
    if (t->type == TYPE_IDENTIFIER && t->att.string &&
        strcmp(t->att.string, name) == 0)
      return &call_log[i];
  }
  return NULL;
}

/* ---------------- tiny permissive expression reader ---------------- */

/* move to the next token: the handed-in second token first, then the
 * scanner */
static void adv(void) {
  if (pending != NULL) {
    *tok = *pending;
    pending = NULL;
    return;
  }
  int rc = get_next_token(tok);
  if (rc != EXIT_SUCCESS)
    exit(rc);
}

static bool is(TokenType t) { return tok->type == t; }

static void expect(TokenType t) {
  if (!is(t))
    exit(SYNTAX_ERR);
  adv();
}

static bool is_binary_op(void) {
  switch (tok->type) {
  case TYPE_PLUS:
  case TYPE_MINUS:
  case TYPE_MUL:
  case TYPE_DIV:
  case TYPE_LT:
  case TYPE_LEQ:
  case TYPE_GT:
  case TYPE_GEQ:
  case TYPE_EQ:
  case TYPE_NEQ:
  case TYPE_AND:
  case TYPE_OR:
    return true;
  default:
    return false;
  }
}

static void expr(void);

static void args(void) {
  expect(TYPE_LPAREN);
  if (is(TYPE_RPAREN)) {
    adv();
    return;
  }
  expr();
  while (is(TYPE_SEPERATOR)) {
    adv();
    if (is(TYPE_RPAREN)) /* trailing comma */
      break;
    expr();
  }
  expect(TYPE_RPAREN);
}

static void operand(void) {
  while (is(TYPE_MINUS) || is(TYPE_NOT))
    adv();

  switch (tok->type) {
  case TYPE_INT:
  case TYPE_DOUBLE:
  case TYPE_STRING:
  case KEYWORD_TRUE:
  case KEYWORD_FALSE:
    adv();
    break;
  case TYPE_IDENTIFIER: {
    bool maybe_interp = tok->att.string &&
                        strcmp(tok->att.string, "s") == 0;
    adv();
    if (maybe_interp && is(TYPE_STRING)) {
      adv();
      break;
    }
    while (is(TYPE_LPAREN))
      args();
    break;
  }
  case TYPE_LPAREN:
    adv();
    if (is(TYPE_RPAREN)) { /* unit literal () */
      adv();
      break;
    }
    expr();
    expect(TYPE_RPAREN);
    break;
  default:
    exit(SYNTAX_ERR);
  }

  while (is(TYPE_DOT)) {
    adv();
    expect(TYPE_IDENTIFIER);
    while (is(TYPE_LPAREN))
      args();
  }
}

static void expr(void) {
  operand();
  while (is_binary_op()) {
    adv();
    operand();
  }
}

int parse_expression(token_t *next_token, token_t *lookahead_token,
                     postfix_t *output) {
  (void)output; /* the fake does not build a postfix */
  tok = next_token;
  pending = lookahead_token;

  size_t idx = call_count++;
  if (idx < FAKE_MAX_CALLS) {
    call_log[idx].first = *tok;
    call_log[idx].has_second = lookahead_token != NULL;
    if (lookahead_token != NULL)
      call_log[idx].second = *lookahead_token;
  }
  expr();
  if (idx < FAKE_MAX_CALLS)
    call_log[idx].stop = *tok;
  return EXIT_SUCCESS;
}

/**
 * @file tests/parser_expression_mocking/fake_expression.c
 * @brief Permissive fake of parse_expression(), see fake_expression.h.
 */
#include "ast/ast_resolve.h"
#include "parser_expr_shared.h" /* extern symtable_t *symtable */
#include "symtable/symtable.h"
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

/* Type guess for the semantic checks in parser.c (while / if need Boolean,
   for ranges Int, ...). Only the top level of the expression counts. */
static int depth;
static bool guess_bool;
static bool have_first;
static TokenType first_type;
/* the whole expression is one variable: its type comes from the symtable */
static bool first_is_id;
static char first_id[64];
/* the expression starts with '(' (so a comparison inside is the top level) */
static bool paren_first;

static val_type_t guessed_type(void) {
  if (guess_bool)
    return VAL_BOOLEAN;
  switch (first_type) {
  case TYPE_STRING:
    return VAL_STRING;
  case TYPE_DOUBLE:
    return VAL_DOUBLE;
  case KEYWORD_TRUE:
  case KEYWORD_FALSE:
    return VAL_BOOLEAN;
  case TYPE_UNIT:
    return VAL_UNIT;
  case TYPE_IDENTIFIER:
    if (first_is_id && symtable != NULL) {
      sym_data_t *sd = find_symbol(symtable, first_id);
      if (sd != NULL && sd->kind == SYM_VAR)
        return sd->details.var.type;
    }
    return VAL_INT;
  default:
    return VAL_INT;
  }
}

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
  while (is(TYPE_MINUS) || is(TYPE_NOT)) {
    if (depth == 1 && !have_first && is(TYPE_NOT))
      guess_bool = true;
    adv();
  }
  bool first_here = false;
  if (depth == 1 && !have_first) {
    have_first = true;
    first_here = true;
    first_type = tok->type;
    paren_first = tok->type == TYPE_LPAREN;
    first_is_id = tok->type == TYPE_IDENTIFIER && tok->att.string != NULL;
    if (first_is_id) {
      strncpy(first_id, tok->att.string, sizeof first_id - 1);
      first_id[sizeof first_id - 1] = '\0';
    }
  }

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
    if (first_here && is(TYPE_LPAREN))
      first_is_id = false; /* a call, not a variable */
    while (is(TYPE_LPAREN))
      args();
    break;
  }
  case TYPE_LPAREN:
    adv();
    if (is(TYPE_RPAREN)) { /* unit literal () */
      if (first_here)
        first_type = TYPE_UNIT;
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
    if (depth == 1)
      first_is_id = false;
    if (depth == 1 && is(TYPE_IDENTIFIER) && tok->att.string) {
      /* a member changes the type of the first operand */
      const char *m = tok->att.string;
      first_type = strcmp(m, "toString") == 0 ? TYPE_STRING
                   : strcmp(m, "floor") == 0  ? TYPE_DOUBLE
                                              : TYPE_INT;
    }
    expect(TYPE_IDENTIFIER);
    while (is(TYPE_LPAREN))
      args();
  }
}

static void expr(void) {
  depth++;
  operand();
  while (is_binary_op()) {
    if (depth == 1)
      first_is_id = false;
    if ((depth == 1 || (depth == 2 && paren_first)) && !is(TYPE_PLUS) &&
        !is(TYPE_MINUS) && !is(TYPE_MUL) && !is(TYPE_DIV))
      guess_bool = true; /* comparison or && / || */
    adv();
    operand();
  }
  depth--;
}

/* The parser builds an AST from the postfix, so the fake hands back the
   smallest valid one: a single Unit literal (expr_type is the guess). */
static void fake_postfix(postfix_t *output) {
  if (output == NULL)
    return;
  symtable_token_t *item = calloc(1, sizeof(*item));
  if (item == NULL)
    exit(INTERN_ERR);
  item->token.type = TYPE_UNIT;
  item->identifier_type = LITERAL;
  item->type = VAL_UNIT;
  free(output->tokens);
  output->tokens = item;
  output->token_cnt = 1;
  output->token_cap = 1;
}

/* The fake expressions are Unit literals, so the second pass over the AST
   (types of the whole program) would reject them; syntax only here. */
int ast_resolve(ast_t *ast, symtable_t *st) {
  (void)ast;
  (void)st;
  return 0;
}

void postfix_destroy(postfix_t *pf) {
  if (pf == NULL)
    return;
  free(pf->tokens);
  pf->tokens = NULL;
  pf->token_cnt = 0;
  pf->token_cap = 0;
}

int parse_expression(token_t *next_token, token_t *lookahead_token,
                     postfix_t *output) {
  tok = next_token;
  depth = 0;
  guess_bool = false;
  have_first = false;
  first_is_id = false;
  paren_first = false;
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
  fake_postfix(output);
  if (output != NULL)
    output->expr_type = guessed_type();
  return EXIT_SUCCESS;
}

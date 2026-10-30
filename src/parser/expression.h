#ifndef EXPRESSION_H__
#define EXPRESSION_H__

#include "../scanner.h"

// next_token: the caller's lookahead token. On entry it holds the first token
// of the expression, on return the first token after it.
int parse_expression(token_t *next_token);
int parse_expression_after_id(token_t *next_token);

#endif

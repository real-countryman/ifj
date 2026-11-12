#ifndef EXPRESSION_H__
#define EXPRESSION_H__

#include "../scanner.h"

int parse_expression(token_t *next_token, token_t *lookahead_token);

#endif

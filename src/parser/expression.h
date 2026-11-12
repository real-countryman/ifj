#ifndef EXPRESSION_H__
#define EXPRESSION_H__

#include "../scanner.h"
#include "../symtable/symtable.h"

typedef enum extra_attribute {
  LITERAL,
  FUNC,
  EXTKW,
  VALMEM,
  IMPLICIT_INT_CONVERSION,
  UMINUS,
} extra_attribute_t;

typedef struct symtable_token {
  token_t token;
  sym_data_t extra_attribute;
} symtable_token_t;

typedef struct postfix {
  val_type_t expr_type;
  size_t token_cnt;
  symtable_token_t *tokens;
} postfix_t;

int parse_expression(token_t *next_token, token_t *lookahead_token, postfix_t *output);

#endif

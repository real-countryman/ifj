#ifndef EXPRESSION_H__
#define EXPRESSION_H__

#include "../scanner.h"
#include "../symtable/symtable.h"

typedef enum identifier_type {
  LITERAL,
  FUNC,
  EXTKW,
  VALMEM,
} IDENTIFIER_TYPE_T;

/**
 * One item of the postfix output.
 *  token               literal / identifier / operator token (no parens);
 *                      the Unit literal () is a TYPE_UNIT token
 *  identifier_type     LITERAL for literals and variables, FUNC for a call
 *                      (its arguments are the items before it), VALMEM for a
 *                      member like .length (receiver is the item before it)
 *  type                result type of this item (codegen: IDIV vs DIV,
 *                      ADD vs CONCAT, 0 vs 0.0 for unary minus, ...)
 *  impl_int_conversion after evaluating this item, convert the Int on top of
 *                      the stack to Double (INT2FLOAT); set on the last item
 *                      of the Int operand, so `type` stays VAL_INT
 *  uminus              TYPE_MINUS item that is unary (one operand)
 * 
 *  braces_cnt          FUNC/EXTKW: number of argument lists written at call
 *  brace_sizes        how many args each list has (NULL = 0)
 *                      freed by postfix_destroy()           
 */
typedef struct symtable_token {
  token_t token;
  IDENTIFIER_TYPE_T identifier_type;
  val_type_t type;
  bool impl_int_conversion;
  bool uminus;
  size_t braces_cnt;
  size_t *brace_sizes;
} symtable_token_t;

typedef struct postfix {
  val_type_t expr_type;
  size_t token_cnt;
  size_t token_cap;
  symtable_token_t *tokens;
} postfix_t;

int parse_expression(token_t *next_token, token_t *lookahead_token, postfix_t *output);

// Frees items of a postfix
void postfix_destroy(postfix_t *pf);

#endif

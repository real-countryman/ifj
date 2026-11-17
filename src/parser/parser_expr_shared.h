#ifndef PARSER_EXPR_SHARED_H__
#define PARSER_EXPR_SHARED_H__
#include "../symtable/symtable.h"

void syntax_error(const char *msg);
extern symtable_t *symtable;

#endif
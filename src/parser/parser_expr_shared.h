#ifndef PARSER_EXPR_SHARED_H__
#define PARSER_EXPR_SHARED_H__
#include "../symtable/symtable.h"

// ? should be static as per parser.c, if not change it
static void syntax_error(const char *msg);
extern symtable_t *symtable;

#endif
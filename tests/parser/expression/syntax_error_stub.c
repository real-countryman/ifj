/**
 * @file tests/parser/expression/syntax_error_stub.c
 * @brief Fallback for syntax_error() so expression.c can be linked alone.
 *
 * expression.c calls syntax_error(), which is declared in parser_p.h but
 * defined as `static` inside parser.c, so expression.o has an unresolved
 * reference to it. This stub behaves like the parser.c version (exit with
 * SYNTAX_ERR). It is weak: once a real non-static syntax_error() is linked
 * in, that one is used instead.
 */
#include "error.h"
#include "symtable/symtable.h"
#include <stdio.h>
#include <stdlib.h>

__attribute__((weak)) void syntax_error(const char *msg) {
  fprintf(stderr, "Syntax error: %s\n", msg);
  exit(SYNTAX_ERR);
}

/* the global symtable is defined in parser.c; expression binary has no parser.c */
__attribute__((weak)) symtable_t *symtable;

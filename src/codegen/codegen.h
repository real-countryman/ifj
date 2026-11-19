

#ifndef CODEGEN_H__
#define CODEGEN_H__

#include "../ast/ast.h"

#include <stdio.h>

/**
 * @brief Vygeneruje cely program v IFJcode26 z AST (po uspesnom ast_resolve).
 * @param ast    strom z parsera, uz doplneny a skontrolovany ast_resolve()
 * @param output vystupny prud (stdout)
 * @return 0 pri uspechu, INTERN_ERR ak chyba funkcia s @main
 */
int codegen(ast_t *ast, FILE *output);

#endif
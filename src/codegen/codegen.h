

#ifndef CODEGEN_H__
#define CODEGEN_H__

#include "../ast/ast.h"

#include <stdio.h>

/**
 * @brief 
 * @param ast    
 * @param output 
 * @return 
 */
int codegen(ast_t *ast, FILE *output);

#endif
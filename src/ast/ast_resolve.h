/**
 * @file src/ast/ast_resolve.h
 * @brief Second pass over the AST
 * @author Michal Holeša <xholesm00>
 */

#ifndef _AST_RESOLVE_H
#define _AST_RESOLVE_H

#include "../symtable/symtable.h"
#include "ast.h"

/**
 * @brief Completes and checks the AST of the whole program
 * @param ast tree from the parser
 * @param st symtable with the built-in functions
 * @return 0 on success otherwise first error
 */
int ast_resolve(ast_t *ast, symtable_t *st);

#endif

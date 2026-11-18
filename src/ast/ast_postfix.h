/**
 * @file src/ast/ast_postfix.h
 * @brief Converts the postfix output of the expression parser to an AST
 * @author Michal Holeša <xholesm00>
 *
 * The postfix is evaluated with a stack of AST nodes:
 *   literal / variable   push a leaf
 *   unary op (!, -u)     pop 1, push UNARY
 *   binary op            pop rhs, pop lhs, push BINARY
 *   FUNC                 pop the arguments, push CALL
 *   VALMEM               pop receiver, push MEMBER (no arguments)
 *   EXTKW                pop the arguments, pop receiver, push MEMBER
 *
 *   braces_cnt == 0      foo, x.twice      -> arglists NULL
 *   braces_cnt == 1      foo(a, b), foo()  -> one list (maybe empty)
 *   braces_cnt > 1       foo(a)(b)()       -> brace_sizes[i] per list
 *
 * Node fields for codegen:
 *   type        result type from the postfix item
 *               UNKNOWN for a call of a function / extension method that was not defined yet
 *   int2float   impl_int_conversion of the item
 */

#ifndef _AST_POSTFIX_H
#define _AST_POSTFIX_H

#include "../parser/expression.h"
#include "../symtable/symtable.h"
#include "ast.h"

/**
 * @brief Builds an expression tree from a postfix
 * @param ast [IN/OUT] tree that owns the new nodes
 * @param pf [IN] postfix from parse_expression()
 * @param st [IN] symtable with the current scopes
 * @return ast_expr_t* root of the expression, NULL if the postfix is empty or error
 */
ast_expr_t *ast_from_postfix(ast_t *ast, const postfix_t *pf, symtable_t *st);

#endif

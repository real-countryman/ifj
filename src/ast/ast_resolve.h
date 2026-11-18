/**
 * @file src/ast/ast_resolve.h
 * @brief Second pass over the AST
 * @author Michal Holeša <xholesm00>
 */

// Runs once after parsing
// What codegen can rely on after a successful ast_resolve():
/**
 * types       -> every expression has a type, no UNKNOWN
 *                // except an if with incompatible branches that is never used
 *                // and an argument of an Any parameter (print, toStr)
 * int2float   -> set where an Int is used as Double
 *                // operands of mixed operators
 *                // arguments, initialisation and assignment of a Double
 *                // return values and the value of a function body
 *                // the Int branch of an if of type Double
 * ret_type    -> set for every function, inferred from the body if omitted
 * DECL        -> every declaration has its type
 *
 * Errors:
 * 3  -> undefined function, extension method or member
 *
 * 5  -> wrong number of argument lists or arguments
 *     | wrong type of an argument
 *
 * 6  -> wrong operand types, conditions, ranges
 *     | initialisation, assignment, return value, value of the body
 *     | recursion or return in a function without a return type
 *     | bare return outside of an explicit Unit function
 *     | a type that cannot be inferred
 *
 * 10 -> zero step of a range written as a literal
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

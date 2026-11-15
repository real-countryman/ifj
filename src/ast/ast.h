/**
 * @file src/ast/ast.h
 * @brief Header file for AST (base + FUNEXP, BOOLTHEN, CONTROL,VALMEM, EXTKW, PARAMLISTS)
 * @author Michal Holeša <xholesm00>
 */
#ifndef _AST_H
#define _AST_H

#include "../global_utils/allocator/allocator.h"
 
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct ast_expr ast_expr_t;
typedef struct ast_stmt ast_stmt_t;
typedef struct ast_block ast_block_t;
typedef struct ast_arglist ast_arglist_t;
typedef struct ast_param ast_param_t;
typedef struct ast_paramlist ast_paramlist_t;
typedef struct ast_func ast_func_t;

typedef enum {
  AST_T_UNKNOWN, 
  AST_T_INT,     // Int
  AST_T_DOUBLE,  // Double
  AST_T_STRING,  // String
  AST_T_UNIT,    // Unit
  AST_T_BOOLEAN  // Boolean
} ast_type_t;

typedef enum {
  AST_UN_NEG,  // -x
  AST_UN_PLUS, // +x
  AST_UN_NOT   // !x
} ast_unop_t;
 
typedef enum {
  AST_BIN_ADD, // +
  AST_BIN_SUB, // -
  AST_BIN_MUL, // *
  AST_BIN_DIV, // /
  AST_BIN_LT,  // <
  AST_BIN_LEQ, // <=
  AST_BIN_GT,  // >
  AST_BIN_GEQ, // >=
  AST_BIN_EQ,  // ==
  AST_BIN_NEQ, // !=
  AST_BIN_AND, // &&
  AST_BIN_OR   // ||
} ast_binop_t;

// Tree struct
typedef struct {
  alloc_list_t *allocs;   // Everything the tree owns, NULL after destroy
  ast_func_t *first_func; // Functions and extension methods in source order
  ast_func_t *last_func;
} ast_t;
 
/**
 * @brief Initializes empty tree
 * @note Exits with INTERN_ERR on failure
 * @param ast Pointer to the tree
 */
void ast_init(ast_t *ast);

/**
 * @brief Frees all nodes and strings of the tree at once
 * @note Can be called twice, call ast_init() again before reusing the tree
 * @param ast Pointer to the tree
 */
void ast_destroy(ast_t *ast);

/**
 * @brief Copies a string, the copy is owned by the tree
 * @param ast Pointer to the tree
 * @param s String to be copied
 * @return Pointer to the copy
 */
char *ast_strdup(ast_t *ast, const char *s);

#endif
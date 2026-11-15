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

struct ast_expr;
struct ast_stmt;
struct ast_block;
struct ast_param;
struct ast_paramlist;
struct ast_func;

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
typedef struct ast_tree{
  alloc_list_t *allocs;   // Everything the tree owns, NULL after destroy
  struct ast_func *first_func; // Functions and extension methods in source order
  struct ast_func *last_func;
} ast_t;
 
// Creates an empty tree
// Exits with INTERN_ERR on failure
void ast_init(ast_t *ast);

// Frees all nodes and strings
// call ast_init() before reusing the tree
void ast_destroy(ast_t *ast);

// Copies a string
// The tree owns the copy
char *ast_strdup(ast_t *ast, const char *s);

// Expressions
typedef enum {
  AST_EXPR_INT,    // 67
  AST_EXPR_DOUBLE, // 3.14
  AST_EXPR_STRING, // "loremipsum"
  AST_EXPR_UNIT,   // ()
  AST_EXPR_BOOL,   // true
  AST_EXPR_VAR,    // foo
  AST_EXPR_UNARY,  // -foo
  AST_EXPR_BINARY, // foo + bar
  AST_EXPR_CALL,   // f(a)(b), f(), f
  AST_EXPR_MEMBER, // x.foo, x.foo(a)
  AST_EXPR_IF      // if cond then a else b
} ast_expr_kind_t;
 
typedef struct ast_expr_list{
  struct ast_expr *first;
  struct ast_expr *last;
  size_t cnt;
} ast_expr_list_t;
 
// One list of arguments in parentheses
typedef struct ast_arglist {
  ast_expr_list_t args;
  struct ast_arglist *next; // Next list in f(a)(b)
}ast_arglist_t;

typedef struct ast_expr {
  ast_expr_kind_t kind;
  ast_type_t type;       // Literals set it themselves
  struct ast_expr *next; // Next expression in a list (arguments, for guards)
  union {
    // AST_EXPR_INT / DOUBLE / BOOL / STRING
    int int_val;
    double double_val;
    bool bool_val;
    const char *str_val; // String without ""

    // AST_EXPR_VAR: foo
    struct {
      const char *name;
      void *sym; // Semantic
    } var;

    // AST_EXPR_UNARY: -x, +x, !x
    struct {
      ast_unop_t op;
      struct ast_expr *operand;
    } unary;

    // AST_EXPR_BINARY: a + b
    struct {
      ast_binop_t op;
      struct ast_expr *lhs;
      struct ast_expr *rhs;
    } binary;

    // AST_EXPR_CALL: f, f(), f(a), f(a)(b)
    struct {
      const char *name;
      ast_arglist_t *arglists; // NULL = without parentheses
      void *sym;               // Semantic
    } call;

    // AST_EXPR_MEMBER: x.foo, x.foo(a)
    struct {
      struct ast_expr *receiver;
      const char *name;
      ast_arglist_t *arglists; // NULL = x.foo !NULL = x.foo()
      void *sym;               // Semantic
    } member;

     // AST_EXPR_IF: if cond then a else b
    struct {
      struct ast_expr *cond;
      struct ast_block *then_blk;
      struct ast_block *else_blk; // NULL = no else
    } if_expr;
  } as;
} ast_expr_t;

// Block of statements
typedef struct ast_block {
  struct ast_stmt *first;
  struct ast_stmt *last;
} ast_block_t;

// Creates a literal
// Type is set immediately
ast_expr_t *ast_int_lit(ast_t *ast, int value);
ast_expr_t *ast_double_lit(ast_t *ast, double value);
ast_expr_t *ast_string_lit(ast_t *ast, const char *value);
ast_expr_t *ast_unit_lit(ast_t *ast);
ast_expr_t *ast_bool_lit(ast_t *ast, bool value);

// Creates a variable
ast_expr_t *ast_var(ast_t *ast, const char *name);
 
// Creates a unary or binary op
ast_expr_t *ast_unary(ast_t *ast, ast_unop_t op, ast_expr_t *operand);
ast_expr_t *ast_binary(ast_t *ast, ast_binop_t op, ast_expr_t *lhs, ast_expr_t *rhs);

// Creates a function call
// arglists is NULL when no parentheses
ast_expr_t *ast_call(ast_t *ast, const char *name, ast_arglist_t *arglists);
 
// Creates a member access (x.foo or x.foo(a))
// arglists is NULL when no parentheses
ast_expr_t *ast_member(ast_t *ast, ast_expr_t *receiver, const char *name, ast_arglist_t *arglists);
 
// Creates an if expression
// else_blk NULL when there is no else
ast_expr_t *ast_if_expr(ast_t *ast, ast_expr_t *cond, ast_block_t *then_blk, ast_block_t *else_blk);
 
// Appends expression to the end of a list
void ast_expr_list_append(ast_expr_list_t *list, ast_expr_t *expr);

// Creates an empty argument list
ast_arglist_t *ast_arglist_new(ast_t *ast);

// Appends an argument list to the end of a chain
// head may point to NULL
void ast_arglists_append(ast_arglist_t **head, ast_arglist_t *list);

#endif
/**
 * @file src/ast/ast.h
 * @brief Header file for AST (base + FUNEXP, BOOLTHEN, CONTROL,VALMEM, EXTKW,
 * PARAMLISTS)
 * @author Michal Holeša <xholesm00>
 *
 * [x] = optional / NULL
 * x* = zero or more, stored as a linked list
 *
 * ast_t -> ast_func*
 *
 * ast_func -> name [receiver: ast_param] [param_lists: ast_paramlist*] ret_type
 * is_main body: ast_block
 *
 * ast_paramlist -> ast_param* // one pair of parentheses
 *
 * ast_param -> name type var_id
 *
 * ast_block -> ast_stmt*
 *
 * ast_stmt -> DECL(name, is_var, type, init: expr, var_id)
 *             ASSIGN(name, value: expr)
 *             WHILE(cond: expr, body: block)
 *             FOR(var, from: expr, to: expr, inclusive, [step: expr], guards:
 * expr*, body: block) RETURN([expr]) EXPR(expr)
 *
 * ast_expr -> INT | DOUBLE | STRING | UNIT | BOOL
 *             VAR(name)
 *             UNARY(op, operand: expr)
 *             BINARY(op, lhs: expr, rhs: expr)
 *             CALL(name, [arglists: ast_arglist*])
 *             MEMBER(receiver: expr, name, [arglists: ast_arglist*])
 *             IF(cond: expr, then: block, [else: block])
 *
 * ast_arglist -> expr* // one pair of parentheses
 */

#ifndef _AST_H
#define _AST_H

#include "symtable.h" // val_type_t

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
typedef struct ast_tree {
  struct ast_func
      *first_func; // Functions and extension methods in source order
  struct ast_func *last_func;
} ast_t;

// Creates an empty tree
void ast_init(ast_t *ast);

// Frees all functions and everything they own, the tree stays empty
void ast_destroy(ast_t *ast);

// Copies a string
// The node that stores the copy owns it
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

typedef struct ast_expr_list {
  struct ast_expr *first;
  struct ast_expr *last;
  size_t cnt;
} ast_expr_list_t;

// One list of arguments in parentheses
typedef struct ast_arglist {
  ast_expr_list_t args;
  struct ast_arglist *next; // Next list in f(a)(b)
} ast_arglist_t;

typedef struct ast_expr {
  ast_expr_kind_t kind;
  val_type_t type;       // Type of the expression
  bool int2float;        // Int result must be converted to Double (INT2FLOAT)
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
      int var_id; // unique_id from symtable, -1 = not set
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
    } call;

    // AST_EXPR_MEMBER: x.foo, x.foo(a)
    struct {
      struct ast_expr *receiver;
      const char *name;
      ast_arglist_t *arglists; // NULL = x.foo !NULL = x.foo()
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
ast_expr_t *ast_binary(ast_t *ast, ast_binop_t op, ast_expr_t *lhs,
                       ast_expr_t *rhs);

// Creates a function call
// arglists is NULL when no parentheses
ast_expr_t *ast_call(ast_t *ast, const char *name, ast_arglist_t *arglists);

// Creates a member access (x.foo or x.foo(a))
// arglists is NULL when no parentheses
ast_expr_t *ast_member(ast_t *ast, ast_expr_t *receiver, const char *name,
                       ast_arglist_t *arglists);

// Creates an if expression
// else_blk NULL when there is no else
ast_expr_t *ast_if_expr(ast_t *ast, ast_expr_t *cond, ast_block_t *then_blk,
                        ast_block_t *else_blk);

// Appends expression to the end of a list
void ast_expr_list_append(ast_expr_list_t *list, ast_expr_t *expr);

// Creates an empty argument list
ast_arglist_t *ast_arglist_new(ast_t *ast);

// Appends an argument list to the end of a chain
// head may point to NULL
void ast_arglists_append(ast_arglist_t **head, ast_arglist_t *list);

// Statements
typedef enum {
  AST_STMT_DECL,   // val x = 1, var x: Int
  AST_STMT_ASSIGN, // x = 1
  AST_STMT_WHILE,  // while cond do ...
  AST_STMT_FOR,    // for i <- 1 to 5 ...
  AST_STMT_RETURN, // return, expr is NULL for bare return
  AST_STMT_EXPR    // expression
} ast_stmt_kind_t;

typedef struct ast_stmt {
  ast_stmt_kind_t kind;
  struct ast_stmt *next; // Next statement in a block
  union {
    // AST_STMT_DECL: val x = 1, var x: Int
    struct {
      const char *name;
      bool is_var;     // var (true) or val (false)
      val_type_t type; // Real type of the variable from the symtable
      ast_expr_t *init;
      int var_id; // unique_id from symtable, -1 = not set
    } decl;

    // AST_STMT_ASSIGN: x = 1
    struct {
      const char *name;
      ast_expr_t *value;
      int var_id; // unique_id from symtable, -1 = not set
    } assign;

    // AST_STMT_WHILE: while cond do ...
    struct {
      ast_expr_t *cond;
      ast_block_t *body;
    } while_loop;

    // AST_STMT_FOR: for i <- 1 to 5 ...
    struct {
      const char *var;
      ast_expr_t *from;
      ast_expr_t *to;
      bool inclusive;   // to (true) or until (false)
      ast_expr_t *step; // NULL = 1
      ast_expr_list_t guards;
      ast_block_t *body;
      int var_id; // unique_id of the loop variable, -1 = not set
    } for_loop;

    // AST_STMT_RETURN / EXPR: return x, f(a), if ...
    ast_expr_t *expr; // NULL for bare return
  } as;
} ast_stmt_t;

// Creates an empty block
ast_block_t *ast_block_new(ast_t *ast);

// Appends a statement to the end of a block
void ast_block_append(ast_block_t *block, ast_stmt_t *stmt);

// Creates a val / var definition
// type is the real type of the variable, as stored in the symtable
ast_stmt_t *ast_var_decl(ast_t *ast, const char *name, bool is_var,
                         val_type_t type, ast_expr_t *init);

// Creates an assignment
ast_stmt_t *ast_assign(ast_t *ast, const char *name, ast_expr_t *value);

// Creates a while loop
ast_stmt_t *ast_while(ast_t *ast, ast_expr_t *cond, ast_block_t *body);

/**
 * Creates a for loop
 * inclusive: true for "to", false for "until"
 * step is NULL for 1
 * Add guards later with ast_expr_list_append() to as.for_loop.guards.
 */
ast_stmt_t *ast_for(ast_t *ast, const char *var, ast_expr_t *from,
                    ast_expr_t *to, bool inclusive, ast_expr_t *step,
                    ast_block_t *body);

// Creates a return statement
// value is NULL for a bare return
ast_stmt_t *ast_return(ast_t *ast, ast_expr_t *value);

// Creates a statement from an expression (call, if...)
ast_stmt_t *ast_expr_stmt(ast_t *ast, ast_expr_t *expr);

// Functions
typedef struct ast_param {
  const char *name;
  val_type_t type;
  int var_id; // unique_id from symtable, -1 = not set
  struct ast_param *next;
} ast_param_t;

typedef struct ast_paramlist {
  ast_param_t *first;
  ast_param_t *last;
  size_t cnt;
  struct ast_paramlist *next; // Next list in def f(a: Int)(b: Int)
} ast_paramlist_t;

typedef struct ast_func {
  const char *name;
  ast_param_t *receiver;        // extension (value: Int), otherwise NULL
  ast_paramlist_t *param_lists; // NULL = no parentheses
  val_type_t ret_type;          // Return type, known after parsing
  bool is_main;                 // @main
  ast_block_t *body;
  struct ast_func *next;
} ast_func_t;

// Creates a parameter
ast_param_t *ast_param_new(ast_t *ast, const char *name, val_type_t type);

// Creates empty parameter list
// Left empty means ()
ast_paramlist_t *ast_paramlist_new(ast_t *ast);

// Appends a parameter to the end of a list
void ast_paramlist_append(ast_paramlist_t *list, ast_param_t *param);

// Appends parameter list to the end of a chain
// head may point to NULL
void ast_paramlists_append(ast_paramlist_t **head, ast_paramlist_t *list);

// Creates a function
// The caller fills in the other fields then registers it with ast_add_func()
ast_func_t *ast_func_new(ast_t *ast, const char *name);

// Adds a function to the end of the tree function list
// The tree owns it from now on
void ast_add_func(ast_t *ast, ast_func_t *func);

// Freeing of nodes that are not in the tree
// expr / stmt / param / func: one node with its children
// block: the block with all its statements
// arglist / paramlist: the whole chain from this list on
void ast_expr_free(ast_expr_t *expr);
void ast_stmt_free(ast_stmt_t *stmt);
void ast_block_free(ast_block_t *block);
void ast_arglist_free(ast_arglist_t *list);
void ast_param_free(ast_param_t *param);
void ast_paramlist_free(ast_paramlist_t *list);
void ast_func_free(ast_func_t *func);
#endif
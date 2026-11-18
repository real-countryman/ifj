/**
 * @file tests/ast/ast_stub.c
 * @brief EMPTY implementation of src/ast/ast.h for the RED check of TDD.
 *
 * `make test-red` links ast-tests.c against this file: it compiles, runs and
 * every group has to FAIL. Used to prove the tests really test something
 * (and that they fail cleanly instead of crashing the whole suite).
 * Every function sits in the stage (AST_STAGE >= N) it is tested in; it is
 * also the ready-made "step 1" of a stage: copy the stage's empty bodies into
 * ast.c together with the declarations in ast.h, and the stage is RED.
 * Keep it in step with ast.h - one empty function per declaration.
 */
#ifndef AST_STAGE
#define AST_STAGE 9
#endif
#include <signal.h>
#define stack_t proj_stack_t
#include "ast/ast.h"

#if AST_STAGE >= 1
void ast_init(ast_t *ast) {
  ast->first_func = NULL;
  ast->last_func = NULL;
}
void ast_destroy(ast_t *ast) { (void)ast; }
char *ast_strdup(ast_t *ast, const char *s) {
  (void)ast;
  (void)s;
  return NULL;
}
#endif

#if AST_STAGE >= 2
ast_expr_t *ast_int_lit(ast_t *ast, int value) {
  (void)ast;
  (void)value;
  return NULL;
}
ast_expr_t *ast_double_lit(ast_t *ast, double value) {
  (void)ast;
  (void)value;
  return NULL;
}
ast_expr_t *ast_string_lit(ast_t *ast, const char *value) {
  (void)ast;
  (void)value;
  return NULL;
}
ast_expr_t *ast_unit_lit(ast_t *ast) {
  (void)ast;
  return NULL;
}
ast_expr_t *ast_bool_lit(ast_t *ast, bool value) {
  (void)ast;
  (void)value;
  return NULL;
}
#endif

#if AST_STAGE >= 3
ast_expr_t *ast_var(ast_t *ast, const char *name) {
  (void)ast;
  (void)name;
  return NULL;
}
ast_expr_t *ast_unary(ast_t *ast, ast_unop_t op, ast_expr_t *operand) {
  (void)ast;
  (void)op;
  (void)operand;
  return NULL;
}
ast_expr_t *ast_binary(ast_t *ast, ast_binop_t op, ast_expr_t *lhs,
                       ast_expr_t *rhs) {
  (void)ast;
  (void)op;
  (void)lhs;
  (void)rhs;
  return NULL;
}
#endif

#if AST_STAGE >= 4
ast_expr_t *ast_call(ast_t *ast, const char *name, ast_arglist_t *arglists) {
  (void)ast;
  (void)name;
  (void)arglists;
  return NULL;
}
ast_expr_t *ast_member(ast_t *ast, ast_expr_t *receiver, const char *name,
                       ast_arglist_t *arglists) {
  (void)ast;
  (void)receiver;
  (void)name;
  (void)arglists;
  return NULL;
}
#endif

#if AST_STAGE >= 6
ast_expr_t *ast_if_expr(ast_t *ast, ast_expr_t *cond, ast_block_t *then_blk,
                        ast_block_t *else_blk) {
  (void)ast;
  (void)cond;
  (void)then_blk;
  (void)else_blk;
  return NULL;
}
#endif

#if AST_STAGE >= 3
void ast_expr_list_append(ast_expr_list_t *list, ast_expr_t *expr) {
  (void)list;
  (void)expr;
}
#endif

#if AST_STAGE >= 4
ast_arglist_t *ast_arglist_new(ast_t *ast) {
  (void)ast;
  return NULL;
}
void ast_arglists_append(ast_arglist_t **head, ast_arglist_t *list) {
  (void)head;
  (void)list;
}
#endif

#if AST_STAGE >= 5
ast_block_t *ast_block_new(ast_t *ast) {
  (void)ast;
  return NULL;
}
void ast_block_append(ast_block_t *block, ast_stmt_t *stmt) {
  (void)block;
  (void)stmt;
}
ast_stmt_t *ast_var_decl(ast_t *ast, const char *name, bool is_var,
                         val_type_t declared, ast_expr_t *init) {
  (void)ast;
  (void)name;
  (void)is_var;
  (void)declared;
  (void)init;
  return NULL;
}
ast_stmt_t *ast_assign(ast_t *ast, const char *name, ast_expr_t *value) {
  (void)ast;
  (void)name;
  (void)value;
  return NULL;
}
ast_stmt_t *ast_while(ast_t *ast, ast_expr_t *cond, ast_block_t *body) {
  (void)ast;
  (void)cond;
  (void)body;
  return NULL;
}
ast_stmt_t *ast_for(ast_t *ast, const char *var, ast_expr_t *from,
                    ast_expr_t *to, bool inclusive, ast_expr_t *step,
                    ast_block_t *body) {
  (void)ast;
  (void)var;
  (void)from;
  (void)to;
  (void)inclusive;
  (void)step;
  (void)body;
  return NULL;
}
ast_stmt_t *ast_return(ast_t *ast, ast_expr_t *value) {
  (void)ast;
  (void)value;
  return NULL;
}
ast_stmt_t *ast_expr_stmt(ast_t *ast, ast_expr_t *expr) {
  (void)ast;
  (void)expr;
  return NULL;
}
#endif

#if AST_STAGE >= 7
ast_param_t *ast_param_new(ast_t *ast, const char *name, val_type_t type) {
  (void)ast;
  (void)name;
  (void)type;
  return NULL;
}
ast_paramlist_t *ast_paramlist_new(ast_t *ast) {
  (void)ast;
  return NULL;
}
void ast_paramlist_append(ast_paramlist_t *list, ast_param_t *param) {
  (void)list;
  (void)param;
}
void ast_paramlists_append(ast_paramlist_t **head, ast_paramlist_t *list) {
  (void)head;
  (void)list;
}
ast_func_t *ast_func_new(ast_t *ast, const char *name) {
  (void)ast;
  (void)name;
  return NULL;
}
void ast_add_func(ast_t *ast, ast_func_t *func) {
  (void)ast;
  (void)func;
}
#endif

#if AST_STAGE >= 9
void ast_expr_free(ast_expr_t *expr) { (void)expr; }
void ast_stmt_free(ast_stmt_t *stmt) { (void)stmt; }
void ast_block_free(ast_block_t *block) { (void)block; }
void ast_arglist_free(ast_arglist_t *list) { (void)list; }
void ast_param_free(ast_param_t *param) { (void)param; }
void ast_paramlist_free(ast_paramlist_t *list) { (void)list; }
void ast_func_free(ast_func_t *func) { (void)func; }
#endif

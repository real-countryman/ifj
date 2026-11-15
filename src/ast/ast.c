/**
 * @file src/ast/ast.c
 * @brief Implementation of AST (base + FUNEXP, BOOLTHEN, CONTROL,VALMEM, EXTKW, PARAMLISTS)
 * @author Michal Holeša <xholesm00>
 */

#include "ast.h"
#include "../global_utils/allocator/allocator.h"

#include <stdlib.h>
#include <string.h>

// Empty tree
void ast_init(ast_t *ast){
    ast->allocs = allocator_init();
    ast->first_func = NULL;
    ast->last_func = NULL;
}

// Frees everything the tree owns
void ast_destroy(ast_t *ast){
    if (ast->allocs == NULL)
        allocator_free_all(ast->allocs);
    ast->allocs = NULL;
    ast->first_func = NULL;
    ast->last_func = NULL;
}

// Memory owned by the tree
static void *ast_alloc(ast_t *ast, size_t size){
    void *ptr;
    SAFE_CALLOC(ptr, 1, size);
    allocator_insert(ptr, ast->allocs);
    return ptr;
}

// Copy of a string
char *ast_strdup(ast_t *ast, const char *s){
    size_t len = strlen(s) + 1;
    char *copy;
    SAFE_MALLOC(copy, len);
    memcpy(copy, s, len);
    allocator_insert(copy, ast->allocs);
    return copy;
}

// Expressions
// Creates a new base expression, rest is filled in by callers
static ast_expr_t *new_expr(ast_t *ast, ast_expr_kind_t kind, ast_type_t type){
    ast_expr_t *expr = ast_alloc(ast, sizeof(*expr));
    expr->kind = kind;
    expr->type = type;
    return expr;
}

// Literals have a known type
ast_expr_t *ast_int_lit(ast_t *ast, int value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_INT, AST_T_INT);
    e->as.int_val = value;
    return e;
}
ast_expr_t *ast_double_lit(ast_t *ast, double value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_DOUBLE, AST_T_DOUBLE);
    e->as.double_val = value;
    return e;
}
ast_expr_t *ast_string_lit(ast_t *ast, const char *value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_STRING, AST_T_STRING);
    e->as.str_val = ast_strdup(ast, value);
    return e;
}
ast_expr_t *ast_unit_lit(ast_t *ast){
    return new_expr(ast, AST_EXPR_UNIT, AST_T_UNIT);
}
ast_expr_t *ast_bool_lit(ast_t *ast, bool value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_BOOL, AST_T_BOOLEAN);
    e->as.bool_val = value;
    return e;
}

// Type and symbol are handled by semantics
ast_expr_t *ast_var(ast_t *ast, const char *name) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_VAR, AST_T_UNKNOWN);
  e->as.var.name = ast_strdup(ast, name);
  return e;
}
 
ast_expr_t *ast_unary(ast_t *ast, ast_unop_t op, ast_expr_t *operand) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_UNARY, AST_T_UNKNOWN);
  e->as.unary.op = op;
  e->as.unary.operand = operand;
  return e;
}
 
ast_expr_t *ast_binary(ast_t *ast, ast_binop_t op, ast_expr_t *lhs, ast_expr_t *rhs) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_BINARY, AST_T_UNKNOWN);
  e->as.binary.op = op;
  e->as.binary.lhs = lhs;
  e->as.binary.rhs = rhs;
  return e;
}

ast_expr_t *ast_call(ast_t *ast, const char *name, ast_arglist_t *arglists) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_CALL, AST_T_UNKNOWN);
  e->as.call.name = ast_strdup(ast, name);
  e->as.call.arglists = arglists;
  return e;
}
 
ast_expr_t *ast_member(ast_t *ast, ast_expr_t *receiver, const char *name, ast_arglist_t *arglists) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_MEMBER, AST_T_UNKNOWN);
  e->as.member.receiver = receiver;
  e->as.member.name = ast_strdup(ast, name);
  e->as.member.arglists = arglists;
  return e;
}
 
ast_expr_t *ast_if_expr(ast_t *ast, ast_expr_t *cond, ast_block_t *then_blk, ast_block_t *else_blk) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_IF, AST_T_UNKNOWN);
  e->as.if_expr.cond = cond;
  e->as.if_expr.then_blk = then_blk;
  e->as.if_expr.else_blk = else_blk;
  return e;
}
 
// New expression always becomes the last one
void ast_expr_list_append(ast_expr_list_t *list, ast_expr_t *expr) {
  expr->next = NULL;
  if (list->last != NULL)
    list->last->next = expr;
  else
    list->first = expr;
  list->last = expr;
  list->cnt++;
}
 
// Empty list means ()
ast_arglist_t *ast_arglist_new(ast_t *ast) {
  return ast_alloc(ast, sizeof(ast_arglist_t));
}

// Go to the end of the chain
void ast_arglists_append(ast_arglist_t **head, ast_arglist_t *list) {
  while (*head != NULL)
    head = &(*head)->next;
  *head = list;
}

// Statements
// Creates a new base expression, rest is filled in by callers
static ast_stmt_t *new_stmt(ast_t *ast, ast_stmt_kind_t kind){
    ast_stmt_t *stmt = ast_alloc(ast, sizeof(*stmt));
    stmt->kind = kind;
    return stmt;
}

// Empty block
ast_block_t *ast_block_new(ast_t *ast){
    return ast_alloc(ast, sizeof(ast_block_t));
}
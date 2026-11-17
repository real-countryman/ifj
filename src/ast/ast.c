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
    if (ast->allocs != NULL)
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
static ast_expr_t *new_expr(ast_t *ast, ast_expr_kind_t kind, val_type_t type){
    ast_expr_t *expr = ast_alloc(ast, sizeof(*expr));
    expr->kind = kind;
    expr->type = type;
    return expr;
}

// Literals have a known type
ast_expr_t *ast_int_lit(ast_t *ast, int value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_INT, VAL_INT);
    e->as.int_val = value;
    return e;
}
ast_expr_t *ast_double_lit(ast_t *ast, double value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_DOUBLE, VAL_DOUBLE);
    e->as.double_val = value;
    return e;
}
ast_expr_t *ast_string_lit(ast_t *ast, const char *value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_STRING, VAL_STRING);
    e->as.str_val = ast_strdup(ast, value);
    return e;
}
ast_expr_t *ast_unit_lit(ast_t *ast){
    return new_expr(ast, AST_EXPR_UNIT, VAL_UNIT);
}
ast_expr_t *ast_bool_lit(ast_t *ast, bool value){
    ast_expr_t *e = new_expr(ast, AST_EXPR_BOOL, VAL_BOOLEAN);
    e->as.bool_val = value;
    return e;
}

// Type and var_id are set by the caller (they come from the symtable)
ast_expr_t *ast_var(ast_t *ast, const char *name) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_VAR, UNKNOWN);
  e->as.var.name = ast_strdup(ast, name);
  e->as.var.var_id = -1;
  return e;
}
 
ast_expr_t *ast_unary(ast_t *ast, ast_unop_t op, ast_expr_t *operand) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_UNARY, UNKNOWN);
  e->as.unary.op = op;
  e->as.unary.operand = operand;
  return e;
}
 
ast_expr_t *ast_binary(ast_t *ast, ast_binop_t op, ast_expr_t *lhs, ast_expr_t *rhs) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_BINARY, UNKNOWN);
  e->as.binary.op = op;
  e->as.binary.lhs = lhs;
  e->as.binary.rhs = rhs;
  return e;
}

ast_expr_t *ast_call(ast_t *ast, const char *name, ast_arglist_t *arglists) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_CALL, UNKNOWN);
  e->as.call.name = ast_strdup(ast, name);
  e->as.call.arglists = arglists;
  return e;
}
 
ast_expr_t *ast_member(ast_t *ast, ast_expr_t *receiver, const char *name, ast_arglist_t *arglists) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_MEMBER, UNKNOWN);
  e->as.member.receiver = receiver;
  e->as.member.name = ast_strdup(ast, name);
  e->as.member.arglists = arglists;
  return e;
}
 
ast_expr_t *ast_if_expr(ast_t *ast, ast_expr_t *cond, ast_block_t *then_blk, ast_block_t *else_blk) {
  ast_expr_t *e = new_expr(ast, AST_EXPR_IF, UNKNOWN);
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
// Creates a new base expression, rest is filled by callers
static ast_stmt_t *new_stmt(ast_t *ast, ast_stmt_kind_t kind){
    ast_stmt_t *stmt = ast_alloc(ast, sizeof(*stmt));
    stmt->kind = kind;
    return stmt;
}

// Empty block
ast_block_t *ast_block_new(ast_t *ast){
    return ast_alloc(ast, sizeof(ast_block_t));
}

// New statement always becomes the last one
void ast_block_append(ast_block_t *block, ast_stmt_t *stmt) {
  stmt->next = NULL;
  if (block->last != NULL)
    block->last->next = stmt;
  else
    block->first = stmt;
  block->last = stmt;
}
 
ast_stmt_t *ast_var_decl(ast_t *ast, const char *name, bool is_var, val_type_t type, ast_expr_t *init) {
  ast_stmt_t *s = new_stmt(ast, AST_STMT_DECL);
  s->as.decl.name = ast_strdup(ast, name);
  s->as.decl.is_var = is_var;
  s->as.decl.type = type;
  s->as.decl.var_id = -1;
  s->as.decl.init = init;
  return s;
}
 
ast_stmt_t *ast_assign(ast_t *ast, const char *name, ast_expr_t *value) {
  ast_stmt_t *s = new_stmt(ast, AST_STMT_ASSIGN);
  s->as.assign.name = ast_strdup(ast, name);
  s->as.assign.value = value;
  s->as.assign.var_id = -1;
  return s;
}
 
ast_stmt_t *ast_while(ast_t *ast, ast_expr_t *cond, ast_block_t *body) {
  ast_stmt_t *s = new_stmt(ast, AST_STMT_WHILE);
  s->as.while_loop.cond = cond;
  s->as.while_loop.body = body;
  return s;
}
 
// Guards are added later to as.for_loop.guards
ast_stmt_t *ast_for(ast_t *ast, const char *var, ast_expr_t *from, ast_expr_t *to, bool inclusive, ast_expr_t *step, ast_block_t *body) {
  ast_stmt_t *s = new_stmt(ast, AST_STMT_FOR);
  s->as.for_loop.var = ast_strdup(ast, var);
  s->as.for_loop.from = from;
  s->as.for_loop.to = to;
  s->as.for_loop.inclusive = inclusive;
  s->as.for_loop.step = step;
  s->as.for_loop.body = body;
  s->as.for_loop.var_id = -1;
  return s;
}
 
// value is NULL for bare return
ast_stmt_t *ast_return(ast_t *ast, ast_expr_t *value) {
  ast_stmt_t *s = new_stmt(ast, AST_STMT_RETURN);
  s->as.expr = value;
  return s;
}
 
ast_stmt_t *ast_expr_stmt(ast_t *ast, ast_expr_t *expr) {
  ast_stmt_t *s = new_stmt(ast, AST_STMT_EXPR);
  s->as.expr = expr;
  return s;
}

// Functions
ast_param_t *ast_param_new(ast_t *ast, const char *name, val_type_t type){
    ast_param_t *p = ast_alloc(ast, sizeof(*p));
    p->name = ast_strdup(ast, name);
    p->type = type;
    p->var_id = -1;
    return p;
}

// Empty list means ()
ast_paramlist_t *ast_paramlist_new(ast_t *ast) {
  return ast_alloc(ast, sizeof(ast_paramlist_t));
}
 
void ast_paramlist_append(ast_paramlist_t *list, ast_param_t *param) {
  param->next = NULL;
  if (list->last != NULL)
    list->last->next = param;
  else
    list->first = param;
  list->last = param;
  list->cnt++;
}
 
void ast_paramlists_append(ast_paramlist_t **head, ast_paramlist_t *list) {
  while (*head != NULL)
    head = &(*head)->next;
  *head = list;
}
 
// Everything except the name is filled in by the caller
ast_func_t *ast_func_new(ast_t *ast, const char *name) {
  ast_func_t *f = ast_alloc(ast, sizeof *f);
  f->name = ast_strdup(ast, name);
  f->ret_type = UNKNOWN; // VAL_INT is 0, the memory is zeroed
  return f;
}
 
// Functions stay in the order of the source
void ast_add_func(ast_t *ast, ast_func_t *func) {
  func->next = NULL;
  if (ast->last_func != NULL)
    ast->last_func->next = func;
  else
    ast->first_func = func;
  ast->last_func = func;
}
/**
 * @file src/ast/ast_resolve.c
 * @brief Second pass over the AST
 * @author Michal Holeša <xholesm00>
*/

#include "ast_resolve.h"

#include "../error.h"
#include "../global_utils/safe_alloc_utils.h"

#include <stdlib.h>
#include <string.h>

typedef struct resolver {
  ast_t *ast;
  symtable_t *st;
  ast_func_t **funcs; // all functions in source order
  size_t nfuncs;
  int err;             // first error or 0
} resolver_t;

static void fail(resolver_t *rs, int code) {
  if (rs->err == 0) {
    rs->err = code;
  }
}

static bool is_num(val_type_t t) {
  return t == VAL_INT || t == VAL_DOUBLE;
}

static ast_func_t *find_func(resolver_t *rs, const char *name) {
  for (size_t i = 0; i < rs->nfuncs; i++) {
    if (rs->funcs[i]->receiver == NULL && strcmp(rs->funcs[i]->name, name) == 0) {
      return rs->funcs[i];
    }
  }
  return NULL;
}

static ast_func_t *find_ext(resolver_t *rs, val_type_t recv, const char *name) {
  for (size_t i = 0; i < rs->nfuncs; i++) {
    ast_func_t *f = rs->funcs[i];
    if (f->receiver != NULL && f->receiver->type == recv && strcmp(f->name, name) == 0) {
      return f;
    }
  }
  return NULL;
}

// Return type
static val_type_t ret_of(resolver_t *rs, ast_func_t *f) {
  (void)rs;
  return f->ret_type;
}

static val_type_t resolve_expr(resolver_t *rs, ast_expr_t *e);
static void resolve_block(resolver_t *rs, ast_block_t *b);

static bool expr_falls(const ast_expr_t *e);
 
static bool block_falls(const ast_block_t *b) {
  // empty block or no else
  if (b == NULL || b->last == NULL) {
    return true;
  }
  // return as the last statement
  if (b->last->kind == AST_STMT_RETURN) {
    return false;
  }
  // last statement is an expression
  // it can be an if with returns inside
  if (b->last->kind == AST_STMT_EXPR) {
    return expr_falls(b->last->as.expr);
  }
  // decl, assign, while, fors
  return true;
}
 
static bool expr_falls(const ast_expr_t *e) {
  // only an if can contain a return
  if (e->kind != AST_EXPR_IF) {
    return true;
  }
  // an if falls when at least one branch falls
  return block_falls(e->as.if_expr.then_blk) || block_falls(e->as.if_expr.else_blk); // missing else falls (())
}
 
// Type of the value of a block that falls out
static val_type_t block_type(const ast_block_t *b) {
  // empty block
  if (b == NULL || b->last == NULL || b->last->kind != AST_STMT_EXPR) {
    return VAL_UNIT;
  }
  // the type of the last expression
  return b->last->as.expr->type;
}
 
// Type of an if-expression from its branches
static val_type_t if_type(resolver_t *rs, ast_expr_t *e) {
  (void)rs;
  ast_block_t *th = e->as.if_expr.then_blk;
  ast_block_t *el = e->as.if_expr.else_blk;
  bool tf = block_falls(th), ef = block_falls(el); // then / else reaches its end
  val_type_t tt = block_type(th), et = block_type(el);
 
  // both branches return
  if (!tf && !ef) {
    return VAL_UNIT; // the value is never used
  }
  // then returns only else gives the value
  if (!tf) {
    return et;
  }
  // else returns only then gives the value
  if (!ef) {
    return tt;
  }
  // same types
  if (tt == et) {
    return tt;
  }
  // Int and Double mix to Double
  if (is_num(tt) && is_num(et)) {
    return VAL_DOUBLE;
  }
  return VAL_UNKNOWN; // incompatible
}

static val_type_t resolve_binary(resolver_t *rs, ast_expr_t *e) {
  ast_expr_t *l = e->as.binary.lhs, *r = e->as.binary.rhs;
  val_type_t lt = resolve_expr(rs, l);
  val_type_t rt = resolve_expr(rs, r);
  if (rs->err) {
    return VAL_UNKNOWN;
  }

  bool mixed = is_num(lt) && is_num(rt) && lt != rt;
  val_type_t num = mixed ? VAL_DOUBLE : lt;

  switch (e->as.binary.op) {
    case AST_BIN_ADD:
      if (lt == VAL_STRING && rt == VAL_STRING) {
        return VAL_STRING;
      }
      // fall through
    case AST_BIN_SUB:
    case AST_BIN_MUL:
    case AST_BIN_DIV:
      return is_num(lt) && is_num(rt) ? num : VAL_UNKNOWN;
    case AST_BIN_LT:
    case AST_BIN_LEQ:
    case AST_BIN_GT:
    case AST_BIN_GEQ:
    case AST_BIN_EQ:
    case AST_BIN_NEQ:
    case AST_BIN_AND:
    case AST_BIN_OR:
      return VAL_BOOLEAN;
  }
  return VAL_UNKNOWN;
}

// Types of all arguments of a call
// TODO check params
static void resolve_args(resolver_t *rs, ast_arglist_t *al) {
  while (al != NULL){
    for (ast_expr_t *a = al->args.first; a != NULL; a = a->next) {
      resolve_expr(rs, a);
    }
    al = al->next;
  }
}

static val_type_t resolve_call(resolver_t *rs, ast_expr_t *e) {
  ast_func_t *f = find_func(rs, e->as.call.name);
  if (f != NULL) {
    resolve_args(rs, e->as.call.arglists);
    return ret_of(rs, f);
  }

  // built-in function
  sym_data_t *sd = find_function(rs->st, (char *)e->as.call.name);
  if (sd == NULL || !sd->details.func.is_builtin) {
    return VAL_UNKNOWN;
  }
  resolve_args(rs, e->as.call.arglists);
  return sd->details.func.ret_type;
}

static val_type_t resolve_member(resolver_t *rs, ast_expr_t *e) {
  val_type_t rt = resolve_expr(rs, e->as.member.receiver);
  if (rs->err) {
    return VAL_UNKNOWN;
  }
  if (rt == VAL_UNKNOWN) {
    return VAL_UNKNOWN;
  }
  const char *name = e->as.member.name;

  // extension method wins over a built-in member
  ast_func_t *f = find_ext(rs, rt, name);
  if (f != NULL) {
    resolve_args(rs, e->as.member.arglists);
    return ret_of(rs, f);
  }

  // same receiver types as the expression parser accepts
  if (e->as.member.arglists == NULL) {
    if (strcmp(name, "toString") == 0) {
      return VAL_STRING;
    }
    if (strcmp(name, "toInt") == 0 && rt == VAL_DOUBLE) {
      return VAL_INT;
    }
    if (strcmp(name, "floor") == 0 && rt == VAL_DOUBLE) {
      return VAL_DOUBLE;
    }
    if (strcmp(name, "length") == 0 && rt == VAL_STRING) {
      return VAL_INT;
    }
  }
  return VAL_UNKNOWN;
}

// Sets and returns the type of e
static val_type_t resolve_expr(resolver_t *rs, ast_expr_t *e) {
  if (rs->err) {
    return VAL_UNKNOWN;
  }
  val_type_t t = e->type;
  switch (e->kind) {
    case AST_EXPR_INT:
    case AST_EXPR_DOUBLE:
    case AST_EXPR_STRING:
    case AST_EXPR_BOOL:
    case AST_EXPR_UNIT: break;
    case AST_EXPR_VAR: break; // from symtable
    case AST_EXPR_UNARY: {
      val_type_t o = resolve_expr(rs, e->as.unary.operand);
      t = e->as.unary.op == AST_UN_NOT ? VAL_BOOLEAN : o;
      break;
    }
    case AST_EXPR_BINARY: t = resolve_binary(rs, e); break;
    case AST_EXPR_CALL: t = resolve_call(rs, e); break;
    case AST_EXPR_MEMBER: t = resolve_member(rs, e); break;
    case AST_EXPR_IF:
      if (resolve_expr(rs, e->as.if_expr.cond) != VAL_BOOLEAN) {
        fail(rs, SEM_ERR_COMP);
      }
      resolve_block(rs, e->as.if_expr.then_blk);
      resolve_block(rs, e->as.if_expr.else_blk);
      t = rs->err ? VAL_UNKNOWN : if_type(rs, e);
      break;
  }
  e->type = t;
  return t;
}

// statements
static void resolve_stmt(resolver_t *rs, ast_stmt_t *s) {
  switch (s->kind) {
  case AST_STMT_DECL: resolve_expr(rs, s->as.decl.init); break;
  case AST_STMT_ASSIGN: resolve_expr(rs, s->as.assign.value); break;
  case AST_STMT_WHILE:
    if (resolve_expr(rs, s->as.while_loop.cond) != VAL_BOOLEAN) {
      fail(rs, SEM_ERR_COMP);
    }
    resolve_block(rs, s->as.while_loop.body);
    break;
  case AST_STMT_FOR: {
    ast_expr_t *range[3] = {s->as.for_loop.from, s->as.for_loop.to, s->as.for_loop.step};
    for (int i = 0; i < 3; i++) {
      if (range[i] != NULL && resolve_expr(rs, range[i]) != VAL_INT) {
        fail(rs, SEM_ERR_COMP);
      }
    }
    for (ast_expr_t *g = s->as.for_loop.guards.first; g != NULL; g = g->next) {
      if (resolve_expr(rs, g) != VAL_BOOLEAN) {
        fail(rs, SEM_ERR_COMP);
      }
    }
    resolve_block(rs, s->as.for_loop.body);
    break;
  }
  case AST_STMT_RETURN:
    if (s->as.expr != NULL) {
      resolve_expr(rs, s->as.expr);
    }
    break;
  case AST_STMT_EXPR: resolve_expr(rs, s->as.expr); break;
  }
}

static void resolve_block(resolver_t *rs, ast_block_t *b) {
  if (b == NULL) {
    return;
  }
  for (ast_stmt_t *s = b->first; s != NULL && rs->err == 0; s = s->next) {
    resolve_stmt(rs, s);
  }
}

static void resolve_func(resolver_t *rs, ast_func_t *f) {

  resolve_block(rs, f->body);
}

int ast_resolve(ast_t *ast, symtable_t *st) {
  if (ast == NULL || st == NULL) {
    return INTERN_ERR;
  }
  resolver_t rs = {0};
  rs.ast = ast;
  rs.st = st;

  for (ast_func_t *f = ast->first_func; f != NULL; f = f->next) {
    rs.nfuncs++;
  }
  size_t n = rs.nfuncs ? rs.nfuncs : 1;
  SAFE_MALLOC(rs.funcs, n * sizeof(*rs.funcs));
  size_t i = 0;
  for (ast_func_t *f = ast->first_func; f != NULL; f = f->next) {
    rs.funcs[i++] = f;
  }

  for (i = 0; i < rs.nfuncs && rs.err == 0; i++) {
    resolve_func(&rs, rs.funcs[i]);
  }

  free(rs.funcs);
  return rs.err;
}

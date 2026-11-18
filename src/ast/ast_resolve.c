/**
 * @file src/ast/ast_resolve.c
 * @brief Second pass over the AST
 * @author Michal Holeša <xholesm00>
 *
 * Value of a block is its last statement if that is an expression, else ()
 * A block ending with return never falls out so it is skipped when typing an if-expression
 * Variable types: table indexed by unique_id (var_id)
 * A call of a function with a left out return type resolves the callee first
 * A call back into a function that is still being resolved is recursion, it needs a declared return type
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
  char *state;        // per function: 0 not resolved, 1 in progress, 2 done
  size_t nfuncs;
  val_type_t *vtypes; // var_id -> type
  size_t vcap;
  ast_func_t *cur;     // function being resolved
  bool cur_has_return; // 'return' somewhere in cur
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

// variables
// Sets the type of the variable with var_id
static void vt_set(resolver_t *rs, int id, val_type_t t) {
  if (id < 0) {
    return;
  }
  if ((size_t)id >= rs->vcap) {
    size_t cap = rs->vcap ? rs->vcap : 64;
    while (cap <= (size_t)id) {
      cap *= 2;
    }
    val_type_t *p;
    SAFE_REALLOC(p, rs->vtypes, cap * sizeof(*p));
    // new slots are not typed yet
    for (size_t i = rs->vcap; i < cap; i++) {
      p[i] = VAL_UNKNOWN;
    }
    rs->vtypes = p;
    rs->vcap = cap;
  }
  rs->vtypes[id] = t;
}

// UNKNOWN when the variable has no type yet
static val_type_t vt_get(resolver_t *rs, int id) {
  if (id < 0 || (size_t)id >= rs->vcap) {
    return VAL_UNKNOWN;
  }
  return rs->vtypes[id];
}

// Position of f in funcs
static size_t func_index(resolver_t *rs, const ast_func_t *f) {
  for (size_t i = 0; i < rs->nfuncs; i++) {
    if (rs->funcs[i] == f) {
      return i;
    }
  }
  return 0;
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

static void resolve_func(resolver_t *rs, ast_func_t *f);

// return type of f
// resolves f first if its type was left out
static val_type_t ret_of(resolver_t *rs, ast_func_t *f) {
  if (f->ret_type != VAL_UNKNOWN) {
    return f->ret_type;
  }
  size_t i = func_index(rs, f);
  // still in progress
  if (rs->state[i] == 1) {
    fail(rs, SEM_ERR_COMP); // recursion needs a declared return type
    return VAL_UNKNOWN;
  }
  // not resolved yet
  if (rs->state[i] == 0) {
    resolve_func(rs, f);
  }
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
 
static void use_value(resolver_t *rs, ast_expr_t *e, val_type_t want, int code);

static void use_block_value(resolver_t *rs, ast_block_t *b, val_type_t want, int code) {
  // empty block or no else
  if (b == NULL || b->last == NULL) {
    if (want != VAL_UNIT && want != VAL_ANY) {
      fail(rs, code);
    }
    return;
  }
  switch (b->last->kind) {
  case AST_STMT_RETURN: return; // never falls out
  case AST_STMT_EXPR: use_value(rs, b->last->as.expr, want, code); return;
  default: // val / var / assignment / loop: ()
    if (want != VAL_UNIT && want != VAL_ANY) {
      fail(rs, code);
    }
    return;
  }
}


// The value of e is used where 'want' is expected
// Int for Double sets int2float
static void use_value(resolver_t *rs, ast_expr_t *e, val_type_t want, int code) {
  // an if is checked branch by branch
  if (e->kind == AST_EXPR_IF) {
    use_block_value(rs, e->as.if_expr.then_blk, want, code);
    use_block_value(rs, e->as.if_expr.else_blk, want, code);
    if (want != VAL_ANY) {
      e->type = want;
    }
    return;
  }
  // same type or anything is wanted
  if (want == VAL_ANY || e->type == want) {
    return;
  }
  // Int for Double
  if (e->type == VAL_INT && want == VAL_DOUBLE) {
    e->int2float = true;
    return;
  }
  fail(rs, code);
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
    // the Int branch is converted
    use_block_value(rs, th, VAL_DOUBLE, SEM_ERR_COMP);
    use_block_value(rs, el, VAL_DOUBLE, SEM_ERR_COMP);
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

  // operand flags are decided here
  l->int2float = false;
  r->int2float = false;
  bool mixed = is_num(lt) && is_num(rt) && lt != rt;
  // the Int side of a mixed operator is converted to Double
  if (mixed) {
    (lt == VAL_INT ? l : r)->int2float = true;
  }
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
      // arithmetic only on numbers
      if (!is_num(lt) || !is_num(rt)) {
        fail(rs, SEM_ERR_COMP);
        return VAL_UNKNOWN;
      }
      return num;
    case AST_BIN_LT:
    case AST_BIN_LEQ:
    case AST_BIN_GT:
    case AST_BIN_GEQ:
      // relations on numbers or two Strings
      if (!(is_num(lt) && is_num(rt)) && !(lt == VAL_STRING && rt == VAL_STRING)) {
        fail(rs, SEM_ERR_COMP);
      }
      return VAL_BOOLEAN;
    case AST_BIN_EQ:
    case AST_BIN_NEQ:
      // same types or two numbers
      if (lt != rt && !mixed)
        fail(rs, SEM_ERR_COMP);
      return VAL_BOOLEAN;
    case AST_BIN_AND:
    case AST_BIN_OR:
      // logic only on Booleans
      if (lt != VAL_BOOLEAN || rt != VAL_BOOLEAN)
        fail(rs, SEM_ERR_COMP);
      return VAL_BOOLEAN;
  }
  return VAL_UNKNOWN;
}

// Arguments of a user function / extension method against its parameters
static void check_call(resolver_t *rs, ast_func_t *f, ast_arglist_t *args) {
  ast_paramlist_t *pl = f->param_lists;
  ast_arglist_t *al = args;
  // NULL means no parentheses
  if ((pl == NULL) != (al == NULL)) {
    fail(rs, SEM_ERR_ARGS);
    return;
  }
  while (pl != NULL && al != NULL) {
    // number of arguments in this list
    if (pl->cnt != al->args.cnt) {
      fail(rs, SEM_ERR_ARGS);
      return;
    }
    // types of the arguments
    // Int for Double sets int2float
    ast_param_t *p = pl->first;
    for (ast_expr_t *a = al->args.first; a != NULL; a = a->next, p = p->next) {
      resolve_expr(rs, a);
      use_value(rs, a, p->type, SEM_ERR_ARGS);
    }
    pl = pl->next;
    al = al->next;
  }
  // different number of lists
  if (pl != NULL || al != NULL) {
    fail(rs, SEM_ERR_ARGS);
  }
}

static val_type_t resolve_call(resolver_t *rs, ast_expr_t *e) {
  ast_func_t *f = find_func(rs, e->as.call.name);
  if (f != NULL) {
    check_call(rs, f, e->as.call.arglists);
    return ret_of(rs, f);
  }

  // built-in function
  // f(args) with the parameters from the symtable
  sym_data_t *sd = find_function(rs->st, (char *)e->as.call.name);
  if (sd == NULL || !sd->details.func.is_builtin) {
    // neither a function of the program nor a built-in one
    fail(rs, SEM_ERR_UNDEF);
    return VAL_UNKNOWN;
  }
  func_info_t *fi = &sd->details.func;
  ast_arglist_t *al = e->as.call.arglists;
  // exactly one list with the right number of arguments
  if (al == NULL || al->next != NULL || al->args.cnt != (size_t)fi->param_count) {
    fail(rs, SEM_ERR_ARGS);
    return fi->ret_type;
  }
  // types of the arguments, 
  // Int for Double sets int2float
  size_t i = 0;
  for (ast_expr_t *a = al->args.first; a != NULL; a = a->next, i++) {
    resolve_expr(rs, a);
    use_value(rs, a, fi->param_types[i], SEM_ERR_ARGS);
  }
  return fi->ret_type;
}

static val_type_t resolve_member(resolver_t *rs, ast_expr_t *e) {
  val_type_t rt = resolve_expr(rs, e->as.member.receiver);
  if (rs->err) {
    return VAL_UNKNOWN;
  }
  // receiver without a type
  if (rt == VAL_UNKNOWN) {
    fail(rs, SEM_ERR_COMP);
    return VAL_UNKNOWN;
  }
  const char *name = e->as.member.name;

  // extension method wins over a built-in member
  ast_func_t *f = find_ext(rs, rt, name);
  if (f != NULL) {
    check_call(rs, f, e->as.member.arglists);
    return ret_of(rs, f);
  }

  // built-in members, same receiver types as the expression parser accepts
  if (e->as.member.arglists == NULL) {
    if (strcmp(name, "toString") == 0) {
      return VAL_STRING;
    }
    // toInt and floor need a Double receiver
    if (strcmp(name, "toInt") == 0 || strcmp(name, "floor") == 0) {
      if (rt != VAL_DOUBLE) {
        fail(rs, SEM_ERR_COMP);
      }
      return strcmp(name, "toInt") == 0 ? VAL_INT : VAL_DOUBLE;
    }
    // length needs a String receiver
    if (strcmp(name, "length") == 0) {
      if (rt != VAL_STRING) {
        fail(rs, SEM_ERR_COMP);
      }
      return VAL_INT;
    }
  }
  // neither an extension method nor a built-in member
  fail(rs, SEM_ERR_UNDEF);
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
    case AST_EXPR_VAR:
      // the parser does not know it yet
      if (t == VAL_UNKNOWN) {
        t = vt_get(rs, e->as.var.var_id);
      }
      break;
    case AST_EXPR_UNARY: {
      val_type_t o = resolve_expr(rs, e->as.unary.operand);
      if (e->as.unary.op == AST_UN_NOT) {
        // ! only on Boolean
        if (o != VAL_BOOLEAN) {
          fail(rs, SEM_ERR_COMP);
        }
        t = VAL_BOOLEAN;
      } else {
        // unary - and + only on numbers
        if (!is_num(o)) {
          fail(rs, SEM_ERR_COMP);
        }
        t = o;
      }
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

// Is e a literal 0 (also -0 and +0)?
static bool is_zero_literal(const ast_expr_t *e) {
  if (e->kind == AST_EXPR_UNARY && e->as.unary.op != AST_UN_NOT) {
    e = e->as.unary.operand;
  }
  return e->kind == AST_EXPR_INT && e->as.int_val == 0;
}

// statements
static void resolve_stmt(resolver_t *rs, ast_stmt_t *s) {
  switch (s->kind) {
  case AST_STMT_DECL: {
    val_type_t it = resolve_expr(rs, s->as.decl.init);
    if (rs->err) {
      return;
    }
    if (s->as.decl.type == VAL_UNKNOWN) {
      // type comes from init
      if (it == VAL_UNKNOWN || it == VAL_ANY) {
        fail(rs, SEM_ERR_COMP); 
        return;
      }
      s->as.decl.type = it;
    } else {
      // init must fit
      use_value(rs, s->as.decl.init, s->as.decl.type, SEM_ERR_COMP);
    }
    vt_set(rs, s->as.decl.var_id, s->as.decl.type);
    break;
  }
  case AST_STMT_ASSIGN:
    resolve_expr(rs, s->as.assign.value);
    // value must fit type
    use_value(rs, s->as.assign.value, vt_get(rs, s->as.assign.var_id), SEM_ERR_COMP);
    break;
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
    // zero step known at compile time
    if (s->as.for_loop.step != NULL && is_zero_literal(s->as.for_loop.step)) {
      fail(rs, SEM_ERR_OTHER);
    }
    // loop variable is Int
    vt_set(rs, s->as.for_loop.var_id, VAL_INT);
    for (ast_expr_t *g = s->as.for_loop.guards.first; g != NULL; g = g->next) {
      if (resolve_expr(rs, g) != VAL_BOOLEAN)
        fail(rs, SEM_ERR_COMP);
    }
    resolve_block(rs, s->as.for_loop.body);
    break;
  }
  case AST_STMT_RETURN: {
    rs->cur_has_return = true;
    val_type_t ret = rs->cur->ret_type;
    // bare return
    // only in a function with explicit Unit
    if (s->as.expr == NULL) {
      if (ret != VAL_UNIT)
        fail(rs, SEM_ERR_COMP);
      break;
    }
    resolve_expr(rs, s->as.expr);
    // the value must fit the return type
    if (ret != VAL_UNKNOWN && ret != VAL_UNIT) {
      use_value(rs, s->as.expr, ret, SEM_ERR_COMP);
    }
    break;
  }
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
  // every function only once
  size_t idx = func_index(rs, f);
  if (rs->state[idx] != 0) {
    return;
  }
  rs->state[idx] = 1;
  // callee can be resolved in the middle of this function
  ast_func_t *saved = rs->cur;
  bool saved_ret = rs->cur_has_return;
  rs->cur = f;
  rs->cur_has_return = false;

  // receiver and parameters are typed from the header
  if (f->receiver != NULL) {
    vt_set(rs, f->receiver->var_id, f->receiver->type);
  }
  for (ast_paramlist_t *l = f->param_lists; l != NULL; l = l->next) {
    for (ast_param_t *p = l->first; p != NULL; p = p->next) {
      vt_set(rs, p->var_id, p->type);
    }
  }

  resolve_block(rs, f->body);

  // return type left out
  if (rs->err == 0 && f->ret_type == VAL_UNKNOWN) {
    // not allowed with return
    if (rs->cur_has_return) {
      fail(rs, SEM_ERR_COMP);
    } else {
      val_type_t t = block_type(f->body);
      if (t == VAL_UNKNOWN || t == VAL_ANY) {
        fail(rs, SEM_ERR_COMP);
      } else {
        f->ret_type = t;
      }
    }
  } else if (rs->err == 0 && f->ret_type != VAL_UNIT && block_falls(f->body)) {
    // declared type
    // Int for Double sets int2float
    // Unit drops the value
    use_block_value(rs, f->body, f->ret_type, SEM_ERR_COMP);
  }

  rs->cur = saved;
  rs->cur_has_return = saved_ret;
  rs->state[idx] = 2;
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
  SAFE_CALLOC(rs.state, n, 1);
  size_t i = 0;
  for (ast_func_t *f = ast->first_func; f != NULL; f = f->next) {
    rs.funcs[i++] = f;
  }

  for (i = 0; i < rs.nfuncs && rs.err == 0; i++) {
    resolve_func(&rs, rs.funcs[i]);
  }

  free(rs.funcs);
  free(rs.state);
  free(rs.vtypes);
  return rs.err;
}
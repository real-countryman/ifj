/**
 * @file src/ast/ast_postfix.c
 * @brief Converts the postfix output of the expression parser to an AST
 * @author Michal Holeša <xholesm00>
 */

#include "ast_postfix.h"

#include "error.h"
#include "safe_alloc_utils.h"
#include "stack.h"

#include <stdlib.h>

// Initial capacity of the stack of finished subtrees
#define NODE_STACK_INIT 16

// stack holds ast_expr_t *
static ast_expr_t *node_pop(stack_t *s) { return (ast_expr_t *)stack_pop(s); }

// Operator token -> AST binary op
static bool binop_of(TokenTypeKeyword t, ast_binop_t *op) {
  switch (t) {
  case TYPE_PLUS:
    *op = AST_BIN_ADD;
    return true;
  case TYPE_MINUS:
    *op = AST_BIN_SUB;
    return true;
  case TYPE_MUL:
    *op = AST_BIN_MUL;
    return true;
  case TYPE_DIV:
    *op = AST_BIN_DIV;
    return true;
  case TYPE_LT:
    *op = AST_BIN_LT;
    return true;
  case TYPE_LEQ:
    *op = AST_BIN_LEQ;
    return true;
  case TYPE_GT:
    *op = AST_BIN_GT;
    return true;
  case TYPE_GEQ:
    *op = AST_BIN_GEQ;
    return true;
  case TYPE_EQ:
    *op = AST_BIN_EQ;
    return true;
  case TYPE_NEQ:
    *op = AST_BIN_NEQ;
    return true;
  case TYPE_AND:
    *op = AST_BIN_AND;
    return true;
  case TYPE_OR:
    *op = AST_BIN_OR;
    return true;
  default:
    return false;
  }
}

// Pops the arguments of a FUNC / EXTKW item and splits them to argument lists
static bool pop_arglists(ast_t *ast, stack_t *s, const symtable_token_t *it,
                         ast_arglist_t **out) {
  *out = NULL;
  if (it->braces_cnt == 0) {
    return true;
  }
  if (it->brace_sizes == NULL) {
    return false;
  }

  size_t total = 0;
  for (size_t i = 0; i < it->braces_cnt; i++) {
    total += it->brace_sizes[i];
  }
  if (stack_stored_cnt(s) < total) {
    return false;
  }

  // last argument is on top
  // pop backwards to keep source order
  ast_expr_t **arg = NULL;
  if (total > 0) {
    SAFE_MALLOC(arg, total * sizeof(*arg));
    for (size_t i = total; i-- > 0;) {
      arg[i] = node_pop(s);
    }
  }

  size_t idx = 0;
  for (size_t i = 0; i < it->braces_cnt; i++) {
    ast_arglist_t *list = ast_arglist_new(ast);
    for (size_t j = 0; j < it->brace_sizes[i]; j++) {
      ast_expr_list_append(&list->args, arg[idx++]);
    }
    ast_arglists_append(out, list);
  }

  free(arg);
  return true;
}

// Leaf
// literal or variable
static ast_expr_t *convert_leaf(ast_t *ast, const symtable_token_t *it,
                                symtable_t *st) {
  ast_expr_t *e = NULL;
  switch (it->token.type) {
  case TYPE_INT:
    e = ast_int_lit(ast, it->token.att.integer);
    break;
  case TYPE_DOUBLE:
    e = ast_double_lit(ast, it->token.att.decimal);
    break;
  case TYPE_STRING:
    e = ast_string_lit(ast, it->token.att.string);
    break;
  case KEYWORD_TRUE:
    e = ast_bool_lit(ast, true);
    break;
  case KEYWORD_FALSE:
    e = ast_bool_lit(ast, false);
    break;
  case TYPE_UNIT:
    e = ast_unit_lit(ast);
    break;
  case TYPE_IDENTIFIER: {
    sym_data_t *sd = find_symbol(st, it->token.att.string);
    if (sd == NULL || sd->kind != SYM_VAR) {
      return NULL;
    }
    e = ast_var(ast, it->token.att.string);
    e->as.var.var_id = sd->details.var.unique_id;
    e->type = sd->details.var.type;
    return e;
  }
  default:
    return NULL;
  }
  return e; // literals already have their type
}

// Function call
// foo, foo(), foo(a, b), foo(a)(b)
static ast_expr_t *convert_call(ast_t *ast, stack_t *s,
                                const symtable_token_t *it) {
  ast_arglist_t *args;
  if (!pop_arglists(ast, s, it, &args)) {
    return NULL;
  }
  ast_expr_t *e = ast_call(ast, it->token.att.string, args);
  e->type = it->type;
  return e;
}

// Member:
// x.length (VALMEM)
// x.twice, x.plus(1) (EXTKW)
static ast_expr_t *convert_member(ast_t *ast, stack_t *s,
                                  const symtable_token_t *it) {
  ast_arglist_t *args = NULL;
  if (it->identifier_type == EXTKW && !pop_arglists(ast, s, it, &args)) {
    return NULL;
  }

  ast_expr_t *recv = node_pop(s); // receiver is below the arguments
  if (recv == NULL) {
    ast_arglist_free(args);
    return NULL;
  }
  ast_expr_t *e = ast_member(ast, recv, it->token.att.string, args);
  e->type = it->type;
  return e;
}

// Operator: !x, -x, a op b
static ast_expr_t *convert_op(ast_t *ast, stack_t *s,
                              const symtable_token_t *it) {
  ast_binop_t bop;
  ast_expr_t *e;

  if (it->token.type == TYPE_NOT ||
      (it->token.type == TYPE_MINUS && it->uminus)) {
    ast_expr_t *operand = node_pop(s);
    if (operand == NULL) {
      return NULL;
    }
    ast_unop_t op = it->token.type == TYPE_NOT ? AST_UN_NOT : AST_UN_NEG;
    e = ast_unary(ast, op, operand);
  } else if (binop_of(it->token.type, &bop)) {
    ast_expr_t *rhs = node_pop(s);
    ast_expr_t *lhs = node_pop(s);
    if (lhs == NULL || rhs == NULL) {
      ast_expr_free(lhs);
      ast_expr_free(rhs);
      return NULL;
    }
    e = ast_binary(ast, bop, lhs, rhs);
  } else {
    return NULL;
  }
  e->type = it->type;
  return e;
}

// Broken postfix
static void free_stack_nodes(stack_t *s) {
  ast_expr_t *e;
  while ((e = node_pop(s)) != NULL) {
    ast_expr_free(e);
  }
}

static bool is_leaf_token(TokenTypeKeyword t) {
  return t == TYPE_IDENTIFIER || t == TYPE_INT || t == TYPE_DOUBLE ||
         t == TYPE_STRING || t == KEYWORD_TRUE || t == KEYWORD_FALSE ||
         t == TYPE_UNIT;
}

static ast_expr_t *convert_item(ast_t *ast, stack_t *s,
                                const symtable_token_t *it, symtable_t *st) {
  ast_expr_t *e;
  switch (it->identifier_type) {
  case FUNC:
    e = convert_call(ast, s, it);
    break;
  case VALMEM:
  case EXTKW:
    e = convert_member(ast, s, it);
    break;
  case LITERAL:
  default:
    e = is_leaf_token(it->token.type) ? convert_leaf(ast, it, st)
                                      : convert_op(ast, s, it);
    break;
  }

  // INT2FLOAT
  if (e != NULL && it->impl_int_conversion && e->type == VAL_INT) {
    e->int2float = true;
  }
  return e;
}

ast_expr_t *ast_from_postfix(ast_t *ast, const postfix_t *pf, symtable_t *st) {
  if (ast == NULL || pf == NULL || st == NULL || pf->token_cnt == 0) {
    return NULL;
  }

  stack_t *s = stack_init(NODE_STACK_INIT);
  if (s == NULL) {
    exit(INTERN_ERR);
  }
  for (size_t i = 0; i < pf->token_cnt; i++) {
    ast_expr_t *e = convert_item(ast, s, &pf->tokens[i], st);
    if (e == NULL) {
      free_stack_nodes(s);
      stack_destroy(s);
      return NULL;
    }
    stack_push(s, e);
  }

  ast_expr_t *root = stack_stored_cnt(s) == 1 ? node_pop(s) : NULL;
  free_stack_nodes(s); // more than one subtree left
  stack_destroy(s);
  return root;
}

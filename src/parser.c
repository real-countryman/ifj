// authors: Marek Ivan, Dávid Novák

// Rules (kept in sync with the RULE macros below):
/**
 * prolog -> KEYWORD_IMPORT TYPE_IDENTIFIER("ifj26") TYPE_DOT TYPE_MUL lf_or_eof
 *
 * lf_or_eof -> TYPE_EOF // program ends right away
 *            | TYPE_LF def_or_main_or_extension
 *
 * ---------------------------------------------------------------------
 *
 * def_or_main_or_extension -> def_main def_or_main_or_extension
 *                           | def_non_main def_or_main_or_extension
 *                           | extension def_or_main_or_extension
 *                           | TYPE_LF def_or_main_or_extension
 *                           | TYPE_EOF
 *
 * // number of parameters is checked by the semantic analyzer
 * def_main -> TYPE_AT TYPE_IDENTIFIER("main") lf_or_def
 *
 * lf_or_def -> TYPE_LF def_non_main | def_non_main
 *
 * def_non_main -> KEYWORD_DEF TYPE_IDENTIFIER omit_parentheses omit_return_type
 *                 TYPE_ASSIGN block_or_oneline
 *
 * omit_return_type -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 *
 * ---------------------------------------------------------------------
 *
 * extension -> KEYWORD_EXTENSION extension_paren TYPE_LF TYPE_INDENT methods
 *
 * extension_paren -> TYPE_LPAREN TYPE_IDENTIFIER TYPE_COLON type TYPE_RPAREN
 *
 * methods -> extension_def methods_tail
 *
 * methods_tail -> methods | TYPE_DEDENT def_or_main_or_extension | TYPE_LF
 * methods_tail
 *
 * extension_def -> KEYWORD_DEF TYPE_IDENTIFIER omit_parentheses
 * omit_return_type TYPE_ASSIGN block_or_oneline
 *
 * omit_parentheses -> parentheses | eps(TYPE_COLON | TYPE_ASSIGN)
 *
 * ---------------------------------------------------------------------
 *
 * parentheses -> TYPE_LPAREN parameters TYPE_RPAREN parentheses_or_eps
 *
 * parentheses_or_eps -> parentheses
 *                     | epsilon(TYPE_COLON)
 *                     | epsilon(TYPE_ASSIGN) // return type omitted
 *
 * parameters -> TYPE_IDENTIFIER TYPE_COLON type comma | epsilon(TYPE_RPAREN)
 *
 * comma -> TYPE_SEPERATOR parameters | epsilon(TYPE_RPAREN)
 *
 * // expression = whole expression, parsed by expression.c
 * block_or_oneline -> TYPE_LF TYPE_INDENT block | ternary_or_expression
 *
 * ---------------------------------------------------------------------
 *
 * // LIST is not implemented for now
 * type -> KEYWORD_INT | KEYWORD_STRING | KEYWORD_DOUBLE | KEYWORD_UNIT
 *       | KEYWORD_BOOLEAN
 *
 * ---------------------------------------------------------------------
 *
 * block -> identifier_statement block_tail
 *        | var_definition block_tail
 *        | val_definition block_tail
 *        | return_statement block_tail
 *        | expression block_tail      // starts with INT, DOUBLE, STRING,
 *                                     // LPAREN or MINUS (not an identifier)
 *        | for_loop block_cont
 *        | if_statement block_cont
 *        | while_loop block_cont
 *
 * block_tail -> TYPE_LF block_cont
 *             | TYPE_SEMICOLON block
 *             | TYPE_DEDENT
 *
 * block_cont -> TYPE_LF block_cont
 *             | TYPE_DEDENT
 *             | block
 *
 * return_statement -> KEYWORD_RETURN ternary_or_expression
 *                   | KEYWORD_RETURN // followed by LF, ';', DEDENT or EOF
 *
 * ---------------------------------------------------------------------
 *
 * // decided by the 2nd token
 * identifier_statement -> TYPE_IDENTIFIER TYPE_ASSIGN ternary_or_expression
 *                       | expression // can also start with ID, that's why
 *                                    // we call parse_expression(next,
 * lookahead)
 *
 * ---------------------------------------------------------------------
 *
 * for_loop -> KEYWORD_FOR for_rest
 *
 * for_rest -> TYPE_LF TYPE_INDENT IDENTIFIER ARROW expression (to | until)
 *             expression [by expression] TYPE_LF { IF expression TYPE_LF }
 *             TYPE_DEDENT KEYWORD_DO (TYPE_LF TYPE_INDENT block | expression)
 *
 *           | IDENTIFIER ARROW expression (to | until) expression
 *             [by expression] KEYWORD_DO
 *                          (TYPE_LF TYPE_INDENT block | expression)
 *
 *
 * while_loop -> KEYWORD_WHILE expression KEYWORD_DO TYPE_LF TYPE_INDENT block
 *
 * if_statement -> KEYWORD_IF expression KEYWORD_THEN if_body
 *                 | KEYWORD_IF expression KEYWORD_THEN if_body
 *                   KEYWORD_ELSE if_statement   // else if
 *
 * if_body -> TYPE_LF TYPE_INDENT block | expression
 *
 * ---------------------------------------------------------------------
 *
 * var_definition -> KEYWORD_VAR TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 *                   ternary_or_expression
 *
 * val_definition -> KEYWORD_VAL TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 *                   ternary_or_expression
 *
 * var_val_ids -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 *
 * ternary_or_expression -> expression
 *                        | KEYWORD_IF expression KEYWORD_THEN
 * omit_lf_expression omit_lf_else else_branch
 *
 *          else_branch -> ternary_or_expression   // when next is KEYWORD_IF
 * (part of the ternary_or_expression) | omit_lf_expression end_on_indent
 *
 * omit_lf_expression -> TYPE_LF TYPE_INDENT expression
 *                     | expression
 *
 * omit_lf_else -> KEYWORD_ELSE
 *               | TYPE_LF TYPE_DEDENT KEYWORD_ELSE
 *
 * end_on_indent -> if yes, then EOF | block_cont
 *                  if not, then eps
 *
 * else_end_on_indent -> TYPE_LF else_end_on_indent
 *                     | TYPE_DEDENT block
 */

#include "ast.h"
#include "ast_postfix.h"
#include "ast_resolve.h"
#include "error.h"
#include "expression.h"
#include "parser_p.h"
#include "parser_utils.h"
#include "safe_alloc_utils.h"
#include "scanner.h"
#include "symtable.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

temp_varval_symbol_t varval_buffer;

temp_func_symbol_t func_buffer;

symtable_t *symtable;

static val_type_t last_expr_type = VAL_UNKNOWN;

// AST of the whole program
ast_t *parser_get_ast(void) {
  static ast_t ast;
  return &ast;
}

// AST building
typedef struct ast_builder {
  ast_block_t *block;
  ast_func_t *func;
  ast_paramlist_t *paramlist;
  int param_lists;
  int *list_sizes;    // parameters in each list
  char *ext_receiver; // extension (name: type)
  int **sym_sizes;    // param_list_sizes given to the symtable
  size_t sym_sizes_cnt;
  val_type_t ext_type;
} ast_builder_t;

static ast_builder_t *ast_builder(void) {
  static ast_builder_t builder;
  return &builder;
}

static void emit(ast_stmt_t *stmt) {
  // statements exist only in function bodies
  if (ast_builder()->block == NULL)
    exit(INTERN_ERR);
  ast_block_append(ast_builder()->block, stmt);
}

// Frees what the builder owns
static void free_ast_builder(void) {
  ast_builder_t *b = ast_builder();
  for (size_t i = 0; i < b->sym_sizes_cnt; i++) {
    free(b->sym_sizes[i]);
  }
  free(b->sym_sizes);
  free(b->list_sizes);
  free(b->ext_receiver);
  memset(b, 0, sizeof(*b));
}

// Starts a new block
static ast_block_t *begin_block(void) {
  ast_block_t *prev = ast_builder()->block;
  ast_builder()->block = ast_block_new(parser_get_ast());
  return prev;
}

// Ends the block started by begin_block()
static ast_block_t *end_block(ast_block_t *prev) {
  ast_block_t *blk = ast_builder()->block;
  ast_builder()->block = prev;
  return blk;
}

// One-line body
static ast_block_t *expr_block(ast_expr_t *expr) {
  ast_block_t *blk = ast_block_new(parser_get_ast());
  ast_block_append(blk, ast_expr_stmt(parser_get_ast(), expr));
  return blk;
}

// Int / Double mix to Double
static ast_expr_t *if_value(ast_expr_t *cond, ast_expr_t *then_e,
                            ast_expr_t *else_e) {
  ast_expr_t *e = ast_if_expr(parser_get_ast(), cond, expr_block(then_e),
                              expr_block(else_e));
  if (then_e->type == else_e->type)
    e->type = then_e->type;
  else if ((then_e->type == VAL_INT && else_e->type == VAL_DOUBLE) ||
           (then_e->type == VAL_DOUBLE && else_e->type == VAL_INT)) {
    e->type = VAL_DOUBLE;
  }
  return e;
}

// Parses one expression
// type -> last_expr_type
// tree -> return value
// variables get unique_id from the symtable
static ast_expr_t *parse_expr(token_t *next, token_t *look) {
  postfix_t out = {.expr_type = VAL_UNKNOWN};
  int rc = parse_expression(next, look, &out);
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }
  last_expr_type = out.expr_type;

  ast_expr_t *expr = ast_from_postfix(parser_get_ast(), &out, symtable);
  postfix_destroy(&out);
  if (expr == NULL)
    exit(INTERN_ERR);
  return expr;
}

// Type check of the last expression
// UNKNOWN (call of a function defined later) is checked by ast_resolve()
static void expect_type(val_type_t want) {
  if (last_expr_type != VAL_UNKNOWN && last_expr_type != want)
    exit(SEM_ERR_COMP);
}

void syntax_error(const char *msg) {
  source_pos *pos = get_source_pos();
  fprintf(stderr, "Syntax error at %u:%u: %s\n", pos->row, pos->col, msg);
  exit(SYNTAX_ERR);
}

static void match(TokenTypeKeyword token, token_t *next_token) {
  if (token != next_token->type) {
    exit(SYNTAX_ERR);
  }

  int rc = get_next_token(next_token);
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }
}

static void parse_prolog(token_t *next_token) {
  TERMINAL(KEYWORD_IMPORT);
  TERMINAL_IDENTIFIER("ifj26");
  TERMINAL(TYPE_DOT);
  TERMINAL(TYPE_MUL);
  NON_TERMINAL(lf_or_eof);
}

static void parse_lf_or_eof(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_EOF:
    TERMINAL(TYPE_EOF);
    break;
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    NON_TERMINAL(def_or_main_or_extension);
    break;
  default:
    syntax_error("parse_lf_or_eof");
  }
}

static void parse_def_or_main_or_extension(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_AT:
    NON_TERMINAL(def_main);
    NON_TERMINAL(def_or_main_or_extension);
    break;

  case KEYWORD_DEF:
    NON_TERMINAL(def_non_main);
    NON_TERMINAL(def_or_main_or_extension);
    break;
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    NON_TERMINAL(def_or_main_or_extension);
    break;
  case KEYWORD_EXTENSION:
    NON_TERMINAL(extension);
    NON_TERMINAL(def_or_main_or_extension);
    break;
  case TYPE_EOF:
    TERMINAL(TYPE_EOF);
    break;
  default:
    syntax_error("def_or_main_or_extension");
  }
}

static void parse_extension(token_t *next_token) {
  TERMINAL(KEYWORD_EXTENSION);
  NON_TERMINAL(extension_paren);
  TERMINAL(TYPE_LF);
  TERMINAL(TYPE_INDENT);
  NON_TERMINAL(methods);
}

static void parse_extension_paren(token_t *next_token) {
  TERMINAL(TYPE_LPAREN);
  if (next_token->type != TYPE_IDENTIFIER)
    syntax_error("extension receiver");
  free(ast_builder()->ext_receiver);
  ast_builder()->ext_receiver = strdup_safe(next_token->att.string);
  if (ast_builder()->ext_receiver == NULL)
    exit(INTERN_ERR);
  TERMINAL(TYPE_IDENTIFIER);
  TERMINAL(TYPE_COLON);
  ast_builder()->ext_type = keyword_to_type(next_token);
  NON_TERMINAL(type);
  TERMINAL(TYPE_RPAREN);
}

static void parse_methods(token_t *next_token) {
  NON_TERMINAL(extension_def);
  NON_TERMINAL(methods_tail);
}

static void parse_methods_tail(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_DEF:
    NON_TERMINAL(methods);
    break;
  case TYPE_DEDENT:
    TERMINAL(TYPE_DEDENT);
    free(ast_builder()->ext_receiver); // end of the extension
    ast_builder()->ext_receiver = NULL;
    NON_TERMINAL(def_or_main_or_extension);
    break;
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    NON_TERMINAL(methods_tail);
    break;
  default:
    syntax_error("methods_tail");
  }
}

static void parse_extension_def(token_t *next_token) {
  parse_function_def(next_token, false, true);
}

static void parse_omit_parentheses(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_LPAREN:
    NON_TERMINAL(parentheses);
    break;
  case TYPE_COLON: // eps
    break;
  case TYPE_ASSIGN: // eps
    break;
  default:
    syntax_error("omit_parentheses");
  }
}

static int main_count = 0;
static bool next_def_is_main = false;

static void parse_def_main(token_t *next_token) {
  TERMINAL(TYPE_AT);
  TERMINAL_IDENTIFIER("main");
  main_count++;
  if (main_count > 1) {
    exit(SEM_ERR_REDEF);
  }
  next_def_is_main = true;

  NON_TERMINAL(lf_or_def);
}

static void parse_lf_or_def(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    NON_TERMINAL(def_non_main);
    break;

  case KEYWORD_DEF:
    NON_TERMINAL(def_non_main);
    break;
  default:
    syntax_error("lf_or_def");
  }
}

static int current_param_count = 0;
static val_type_t current_ret_type = VAL_UNKNOWN;

static void register_current_function(bool is_main, bool is_ext) {
  ast_builder_t *b = ast_builder();
  sym_data_t added_symbol = {
      .kind = is_ext ? SYM_EXT_METHOD : SYM_FUNC,
      .details.func.is_main = is_main,
      .details.func.ret_type = current_ret_type,
      .details.func.explicit_ret =
          current_ret_type == VAL_UNKNOWN ? false : true,
      .details.func.ret_valid = current_ret_type == VAL_UNKNOWN ? false : true,
      .details.func.is_builtin = false,
      .details.func.is_defined = true,
      .details.func.param_count = func_buffer.param_count};

  if (added_symbol.details.func.param_count > 0) {
    added_symbol.details.func.parameters = (parameter_t *)malloc(
        sizeof(parameter_t) * added_symbol.details.func.param_count);
    if (added_symbol.details.func.parameters == NULL) {
      exit(INTERN_ERR);
    }

    for (int idx = 0; idx < added_symbol.details.func.param_count; idx++) {
      added_symbol.details.func.parameters[idx].identifier =
          func_buffer.parameters[idx].identifier;
      added_symbol.details.func.parameters[idx].type =
          func_buffer.parameters[idx].type;
    }
  } else {
    added_symbol.details.func.parameters = NULL;
  }
  free(func_buffer.parameters);
  func_buffer.parameters = NULL;

  // PARAMLISTS
  // 'def f' parameterless,
  // f(..) one list (count 0)
  // f(..)(..) list sizes
  added_symbol.details.func.parameterless = b->param_lists == 0;
  if (b->param_lists > 1) {
    int *sizes;
    SAFE_MALLOC(sizes, sizeof(int) * b->param_lists);
    memcpy(sizes, b->list_sizes, sizeof(int) * b->param_lists);
    int **kept;
    SAFE_REALLOC(kept, b->sym_sizes, sizeof(int *) * (b->sym_sizes_cnt + 1));
    b->sym_sizes = kept;
    b->sym_sizes[b->sym_sizes_cnt++] = sizes;
    added_symbol.details.func.param_list_count = b->param_lists;
    added_symbol.details.func.param_list_sizes = sizes;
  }
  free(b->list_sizes);
  b->list_sizes = NULL;

  // stored as <Type>.<name>
  if (is_ext) {
    char key[256];
    ext_method_key(key, sizeof(key), b->ext_type, func_buffer.identifier);
    free(func_buffer.identifier);
    func_buffer.identifier = strdup_safe(key);
    if (func_buffer.identifier == NULL) {
      exit(INTERN_ERR);
    }
    added_symbol.details.func.receiver_type = b->ext_type;
  }

  if (insert_function(symtable, func_buffer.identifier, &added_symbol) == NULL)
    exit(SEM_ERR_REDEF);
}

// Receiver of an extension method
static void declare_receiver(ast_func_t *func) {
  ast_builder_t *b = ast_builder();
  char *name = strdup_safe(b->ext_receiver);
  if (name == NULL) {
    exit(INTERN_ERR);
  }
  sym_data_t data = {.kind = SYM_VAR};
  data.details.var.type = b->ext_type;
  data.details.var.is_modifiable = false;
  data.details.var.is_param = true;
  data.details.var.unique_id = get_unique_id();
  if (insert_symbol(symtable, name, &data) == NULL) {
    exit(INTERN_ERR);
  }
  func->receiver = ast_param_new(parser_get_ast(), name, b->ext_type);
  func->receiver->var_id = data.details.var.unique_id;
}

// def name [(params)...] [: type] = body
static void parse_function_def(token_t *next_token, bool is_main, bool is_ext) {
  ast_builder_t *b = ast_builder();
  TERMINAL(KEYWORD_DEF);
  if (next_token->type != TYPE_IDENTIFIER) {
    syntax_error("function name");
  }
  func_buffer.identifier = strdup_safe(next_token->att.string);
  if (func_buffer.identifier == NULL) {
    exit(INTERN_ERR);
  }
  func_buffer.parameters = NULL;
  func_buffer.param_count = 0;

  ast_func_t *func = ast_func_new(parser_get_ast(), next_token->att.string);
  func->is_main = is_main;
  b->func = func;
  b->paramlist = NULL;
  b->param_lists = 0;
  b->list_sizes = NULL;

  TERMINAL(TYPE_IDENTIFIER);
  ENTERSCOPE();
  if (is_ext) {
    declare_receiver(func);
  }
  current_param_count = 0;
  current_ret_type = VAL_UNKNOWN;
  NON_TERMINAL(omit_parentheses);
  if (is_main && current_param_count > 0) {
    exit(SEM_ERR_ARGS);
  }
  NON_TERMINAL(omit_return_type);
  if (is_main && current_ret_type != VAL_UNKNOWN &&
      current_ret_type != VAL_UNIT) {
    exit(SEM_ERR_COMP);
  }
  func->ret_type = current_ret_type;
  register_current_function(is_main, is_ext);
  ast_add_func(parser_get_ast(), func);
  b->func = NULL;

  TERMINAL(TYPE_ASSIGN);
  func->body = parse_block_or_oneline(next_token);
  LEAVESCOPE();
}

static void parse_def_non_main(token_t *next_token) {
  bool is_main = next_def_is_main;
  next_def_is_main = false;
  parse_function_def(next_token, is_main, false);
}

static void parse_omit_return_type(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_COLON:
    TERMINAL(TYPE_COLON);
    current_ret_type = keyword_to_type(next_token);
    NON_TERMINAL(type);
    break;

  case TYPE_ASSIGN:
    break;
  default:
    syntax_error("omit_return_type");
  }
}

static void parse_parentheses(token_t *next_token) {
  ast_builder_t *b = ast_builder();
  TERMINAL(TYPE_LPAREN);

  // new parameter list
  b->paramlist = ast_paramlist_new(parser_get_ast());
  ast_paramlists_append(&b->func->param_lists, b->paramlist);
  int *sizes = realloc(b->list_sizes, sizeof(int) * (b->param_lists + 1));
  if (sizes == NULL) {
    exit(INTERN_ERR);
  }
  b->list_sizes = sizes;
  b->list_sizes[b->param_lists++] = 0;

  NON_TERMINAL(parameters);
  TERMINAL(TYPE_RPAREN);
  NON_TERMINAL(parentheses_or_eps);
}

static void parse_parentheses_or_eps(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_LPAREN:
    NON_TERMINAL(parentheses);
    break;

  case TYPE_COLON: // eps rule
    break;

  case TYPE_ASSIGN: // return type omited
    break;
  default:
    syntax_error("parentheses_or_eps");
  }
}

// we do not implement LIST for now
static void parse_type(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_INT:
    TERMINAL(KEYWORD_INT);
    break;

  case KEYWORD_STRING:
    TERMINAL(KEYWORD_STRING);
    break;

  case KEYWORD_DOUBLE:
    TERMINAL(KEYWORD_DOUBLE);
    break;

  case KEYWORD_UNIT:
    TERMINAL(KEYWORD_UNIT);
    break;

  case KEYWORD_BOOLEAN:
    TERMINAL(KEYWORD_BOOLEAN);
    break;
  default:
    syntax_error("type");
  }
}

// returns the body of a function
static ast_block_t *parse_block_or_oneline(token_t *next_token) {
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    ast_block_t *prev = begin_block();
    NON_TERMINAL(block);
    return end_block(prev);
  }
  return expr_block(parse_ternary_or_expression(next_token));
}

static void parse_parameters(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_IDENTIFIER: {
    char *name = strdup_safe(next_token->att.string);
    if (name == NULL) {
      exit(INTERN_ERR);
    }

    if (find_local(symtable, name) != NULL) {
      exit(SEM_ERR_REDEF);
    }

    TERMINAL(TYPE_IDENTIFIER);
    TERMINAL(TYPE_COLON);

    val_type_t param_type = keyword_to_type(next_token);
    NON_TERMINAL(type);

    sym_data_t data = {.kind = SYM_VAR};
    data.details.var.type = param_type;
    data.details.var.is_modifiable = false;
    data.details.var.is_param = true;
    data.details.var.unique_id = get_unique_id();

    if (insert_symbol(symtable, name, &data) == NULL) {
      exit(INTERN_ERR);
    }

    ast_builder_t *b = ast_builder();
    ast_param_t *param = ast_param_new(parser_get_ast(), name, param_type);
    param->var_id = data.details.var.unique_id;
    ast_paramlist_append(b->paramlist, param);
    b->list_sizes[b->param_lists - 1]++;

    current_param_count++;
    func_buffer.parameters =
        realloc(func_buffer.parameters,
                sizeof(parameter_t) * (func_buffer.param_count + 1));
    if (func_buffer.parameters == NULL) {
      exit(INTERN_ERR);
    }
    func_buffer.parameters[func_buffer.param_count].identifier =
        strdup_safe(name);
    func_buffer.parameters[func_buffer.param_count].type = param_type;
    if (func_buffer.parameters[func_buffer.param_count].identifier == NULL) {
      exit(INTERN_ERR);
    }
    func_buffer.param_count++;
    NON_TERMINAL(comma);
    break;
  }
  case TYPE_RPAREN:
    break;
  default:
    syntax_error("parameters");
  }
}

static void parse_comma(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_SEPERATOR:
    TERMINAL(TYPE_SEPERATOR);
    // trailing comma is allowed only with a line break before ')'
    if (next_token->type == TYPE_RPAREN && !next_token->nl_before) {
      syntax_error("Trailing comma requires a line break before ')'");
    }
    NON_TERMINAL(parameters);
    break;

  case TYPE_RPAREN:
    break;
  default:
    syntax_error("comma");
  }
}

// returns the unique_id of the loop variable
static int declare_loop_var(char *name) {
  sym_data_t inserted_var = {.kind = SYM_VAR,
                             .details.var.type = VAL_INT,
                             .details.var.is_modifiable = false,
                             .details.var.is_param = false,
                             .details.var.unique_id = get_unique_id()};

  if (insert_symbol(symtable, name, &inserted_var) == NULL) {
    exit(INTERN_ERR);
  }
  return inserted_var.details.var.unique_id;
}

// body of for: block or one-line expression
static ast_block_t *parse_loop_body(token_t *next_token) {
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    ast_block_t *prev = begin_block();
    NON_TERMINAL(block);
    return end_block(prev);
  }
  return expr_block(parse_expr(next_token, NULL));
}

static void parse_for_rest(token_t *next_token) {
  ast_t *ast = parser_get_ast();
  bool multiline = next_token->type == TYPE_LF;
  if (multiline) { // NEW LINE AFTER KEYWORD FOR
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
  } else if (next_token->type != TYPE_IDENTIFIER) {
    syntax_error("for_rest");
  }

  if (next_token->type != TYPE_IDENTIFIER) {
    syntax_error("for loop variable");
  }
  char *loop_var = strdup_safe(next_token->att.string);
  if (loop_var == NULL) {
    exit(INTERN_ERR);
  }
  TERMINAL(TYPE_IDENTIFIER);
  TERMINAL(TYPE_ARROW);

  ast_expr_t *from = parse_expr(next_token, NULL);
  expect_type(VAL_INT); // range start must be Int

  bool inclusive = next_token->type == TYPE_IDENTIFIER &&
                   strcmp(next_token->att.string, "to") == 0;
  if (inclusive) {
    TERMINAL_IDENTIFIER("to");
  } else {
    TERMINAL_IDENTIFIER("until");
  }

  ast_expr_t *to = parse_expr(next_token, NULL);
  expect_type(VAL_INT); // range end must be Int

  ast_expr_t *step = NULL;
  if (next_token->type != TYPE_LF && next_token->type != KEYWORD_DO) {
    TERMINAL_IDENTIFIER("by");
    step = parse_expr(next_token, NULL);
    expect_type(VAL_INT); // step must be Int
  }

  ast_expr_list_t guards = {NULL, NULL, 0};
  int var_id;
  if (multiline) {
    ENTERSCOPE();
    var_id = declare_loop_var(loop_var);
    TERMINAL(TYPE_LF);
    while (next_token->type == KEYWORD_IF) {
      TERMINAL(KEYWORD_IF);
      ast_expr_t *guard = parse_expr(next_token, NULL);
      expect_type(VAL_BOOLEAN); // guard must be Boolean
      ast_expr_list_append(&guards, guard);
      TERMINAL(TYPE_LF);
    }
    TERMINAL(TYPE_DEDENT);
    TERMINAL(KEYWORD_DO);
  } else {
    TERMINAL(KEYWORD_DO);
    ENTERSCOPE();
    var_id = declare_loop_var(loop_var);
  }

  ast_block_t *body = parse_loop_body(next_token);
  LEAVESCOPE();

  ast_stmt_t *loop = ast_for(ast, loop_var, from, to, inclusive, step, body);
  loop->as.for_loop.guards = guards;
  loop->as.for_loop.var_id = var_id;
  emit(loop);
}

static void parse_for_loop(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_FOR:
    TERMINAL(KEYWORD_FOR);
    NON_TERMINAL(for_rest);
    break;
  default:
    syntax_error("for_loop");
  }
}

static void parse_return_statement(token_t *next_token) {
  TERMINAL(KEYWORD_RETURN);
  ast_expr_t *value = NULL; // bare return
  if (next_token->type != TYPE_LF && next_token->type != TYPE_SEMICOLON &&
      next_token->type != TYPE_DEDENT && next_token->type != TYPE_EOF) {
    value = parse_ternary_or_expression(next_token);
  }
  emit(ast_return(parser_get_ast(), value));
}

// TODO: no global variable, return through functions and pass maybe?
// maybe okay? too complicated?
static bool ternary_end_on_indent = false;

static void parse_block(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_IDENTIFIER:
    NON_TERMINAL(identifier_statement);
    NON_TERMINAL(block_tail);
    break;

  case KEYWORD_VAR:
    NON_TERMINAL(var_definition);
    NON_TERMINAL(block_tail);
    break;

  case KEYWORD_VAL:
    NON_TERMINAL(val_definition);
    if (ternary_end_on_indent) {
      NON_TERMINAL(block_cont);
    } else {
      NON_TERMINAL(block_tail);
    }
    break;

  case KEYWORD_FOR:
    NON_TERMINAL(for_loop);
    NON_TERMINAL(block_cont);
    break;

  case KEYWORD_IF:
    emit(ast_expr_stmt(parser_get_ast(), parse_if_statement(next_token)));
    NON_TERMINAL(block_cont);
    break;

  case KEYWORD_WHILE:
    NON_TERMINAL(while_loop);
    NON_TERMINAL(block_cont);
    break;

  case KEYWORD_RETURN:
    NON_TERMINAL(return_statement);
    NON_TERMINAL(block_tail);
    break;

  default: // anything else is up to expression.c
    emit(ast_expr_stmt(parser_get_ast(), parse_expr(next_token, NULL)));
    NON_TERMINAL(block_tail);
  }
}

static void parse_block_tail(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    NON_TERMINAL(block_cont);
    break;
  case TYPE_SEMICOLON:
    TERMINAL(TYPE_SEMICOLON);
    NON_TERMINAL(block);
    break;
  case TYPE_DEDENT:
    TERMINAL(TYPE_DEDENT);
    break;
  default:
    syntax_error("block_tail");
  }
}

static void parse_block_cont(token_t *next_token) {
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    NON_TERMINAL(block_cont);
  } else if (next_token->type == TYPE_DEDENT) {
    TERMINAL(TYPE_DEDENT);
  } else {
    NON_TERMINAL(block);
  }
}

static void parse_identifier_statement(token_t *next_token) {
  token_t lookahead_token;
  int rc = get_next_token(&lookahead_token);
  if (rc != EXIT_SUCCESS) {
    fprintf(stderr, "Token reading fail\n");
    exit(rc);
  }
  if (next_token->type != TYPE_IDENTIFIER) {
    return;
  }

  // identifier_statement -> TYPE_IDENTIFIER TYPE_ASSIGN ternary_or_expression
  if (lookahead_token.type == TYPE_ASSIGN) {
    char *name = next_token->att.string;
    sym_data_t *sym = find_symbol(symtable, name);
    if (sym == NULL) {
      exit(SEM_ERR_UNDEF);
    }
    if (sym->kind != SYM_VAR || !sym->details.var.is_modifiable) {
      exit(SEM_ERR_UNMOD); // val, parameter or function
    }
    val_type_t var_type = sym->details.var.type;
    int var_id = sym->details.var.unique_id;

    rc = get_next_token(next_token);
    if (rc != EXIT_SUCCESS) {
      fprintf(stderr, "Scanner error\n");
      exit(rc);
    }
    ast_expr_t *value = parse_ternary_or_expression(next_token);

    // the type of a variable does not change
    if (var_type != VAL_UNKNOWN && last_expr_type != VAL_UNKNOWN &&
        var_type != last_expr_type &&
        !(var_type == VAL_DOUBLE && last_expr_type == VAL_INT)) {
      exit(SEM_ERR_COMP);
    }

    ast_stmt_t *assign = ast_assign(parser_get_ast(), name, value);
    assign->as.assign.var_id = var_id;
    emit(assign);
  } else {
    emit(ast_expr_stmt(parser_get_ast(),
                       parse_expr(next_token, &lookahead_token)));
  }
}

// if cond then body [else (if ... | body)]
static ast_expr_t *parse_if_statement(token_t *next_token) {
  if (next_token->type != KEYWORD_IF) {
    syntax_error("if_statement");
  }
  TERMINAL(KEYWORD_IF);
  ast_expr_t *cond = parse_expr(next_token, NULL);
  expect_type(VAL_BOOLEAN);
  TERMINAL(KEYWORD_THEN);
  ast_block_t *then_blk = parse_if_body(next_token);
  ast_block_t *else_blk = NULL; // else is optional
  if (next_token->type == KEYWORD_ELSE) {
    TERMINAL(KEYWORD_ELSE);
    if (next_token->type == KEYWORD_IF) { // else if
      else_blk = expr_block(parse_if_statement(next_token));
    } else {
      else_blk = parse_if_body(next_token);
    }
  }
  return ast_if_expr(parser_get_ast(), cond, then_blk, else_blk);
}

static ast_block_t *parse_if_body(token_t *next_token) {
  ast_block_t *body;
  ENTERSCOPE();
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    ast_block_t *prev = begin_block();
    NON_TERMINAL(block);
    body = end_block(prev);
  } else {
    body = expr_block(parse_expr(next_token, NULL));
  }
  LEAVESCOPE();
  return body;
}

// Stores the variable from varval_buffer and emits its declaration
static void emit_declaration(bool is_var, val_type_t type, ast_expr_t *init) {
  ast_stmt_t *decl = ast_var_decl(parser_get_ast(), varval_buffer.identifier,
                                  is_var, type, init);
  store_varval_buffer(symtable, &varval_buffer, type);
  sym_data_t *sym = find_local(symtable, (char *)decl->as.decl.name);
  decl->as.decl.var_id = sym != NULL ? sym->details.var.unique_id : -1;
  emit(decl);
}

static void parse_var_definition(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_VAR:
    TERMINAL(KEYWORD_VAR);
    if (next_token->type != TYPE_IDENTIFIER) {
      syntax_error("var name");
    }
    add_identifier_buffer(&varval_buffer, next_token->att.string);
    if (find_local(symtable, varval_buffer.identifier) != NULL) {
      exit(SEM_ERR_REDEF);
    }
    varval_buffer.is_modifiable = true;

    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(var_val_ids);
    TERMINAL(TYPE_ASSIGN);
    ast_expr_t *init = parse_ternary_or_expression(next_token);
    // declared type wins
    // without one the type of the init
    // UNKNOWN until ast_resolve()
    if (varval_buffer.has_type && last_expr_type != VAL_UNKNOWN &&
        varval_buffer.type != last_expr_type &&
        !(varval_buffer.type == VAL_DOUBLE && last_expr_type == VAL_INT)) {
      exit(SEM_ERR_COMP);
    }
    val_type_t final_type =
        varval_buffer.has_type ? varval_buffer.type : last_expr_type;

    emit_declaration(true, final_type, init);
    break;
  default:
    syntax_error("var_definition");
  }
}

static void parse_val_definition(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_VAL:
    TERMINAL(KEYWORD_VAL);
    if (next_token->type != TYPE_IDENTIFIER) {
      syntax_error("val name");
    }
    add_identifier_buffer(&varval_buffer, next_token->att.string);
    if (find_local(symtable, varval_buffer.identifier) != NULL) {
      exit(SEM_ERR_REDEF);
    }
    varval_buffer.is_modifiable = false;

    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(var_val_ids);
    TERMINAL(TYPE_ASSIGN);
    ast_expr_t *init = parse_ternary_or_expression(next_token);
    // declared type wins
    // without one the type of the init
    // UNKNOWN until ast_resolve()
    if (varval_buffer.has_type && last_expr_type != VAL_UNKNOWN &&
        varval_buffer.type != last_expr_type &&
        !(varval_buffer.type == VAL_DOUBLE && last_expr_type == VAL_INT)) {
      exit(SEM_ERR_COMP);
    }
    val_type_t final_type =
        varval_buffer.has_type ? varval_buffer.type : last_expr_type;

    emit_declaration(false, final_type, init);
    break;
  default:
    syntax_error("val_definition");
  }
}

static void parse_var_val_ids(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_COLON:

    TERMINAL(TYPE_COLON);

    varval_buffer.has_type = true;
    varval_buffer.type = keyword_to_type(next_token);

    NON_TERMINAL(type);
    break;

  case TYPE_ASSIGN:
    varval_buffer.has_type = false;
    break;
  default:
    syntax_error("var_val_ids");
  }
}

static void parse_while_loop(token_t *next_token) {
  if (next_token->type != KEYWORD_WHILE) {
    syntax_error("while_loop");
  }
  TERMINAL(KEYWORD_WHILE);
  ast_expr_t *cond = parse_expr(next_token, NULL);
  expect_type(VAL_BOOLEAN);

  TERMINAL(KEYWORD_DO);
  TERMINAL(TYPE_LF);
  TERMINAL(TYPE_INDENT);
  ENTERSCOPE();
  ast_block_t *prev = begin_block();
  NON_TERMINAL(block);
  ast_block_t *body = end_block(prev);
  LEAVESCOPE();
  emit(ast_while(parser_get_ast(), cond, body));
}

// CONTROL
// CONTROL: expression or if-expression, returns its tree
static ast_expr_t *parse_ternary_or_expression(token_t *next_token) {
  ternary_end_on_indent = false;
  if (next_token->type != KEYWORD_IF) {
    return parse_expr(next_token, NULL);
  }

  TERMINAL(KEYWORD_IF);
  ast_expr_t *cond = parse_expr(next_token, NULL);
  TERMINAL(KEYWORD_THEN);
  ast_expr_t *then_e = parse_omit_lf_expression(next_token);
  NON_TERMINAL(omit_lf_else);

  ast_expr_t *else_e;
  if (next_token->type == KEYWORD_IF) {
    // else if: the nested ternary handles its own end_on_indent
    else_e = parse_ternary_or_expression(next_token);
  } else {
    else_e = parse_omit_lf_expression(next_token);
    NON_TERMINAL(end_on_indent);
  }
  return if_value(cond, then_e, else_e);
}

static ast_expr_t *parse_omit_lf_expression(token_t *next_token) {
  ast_expr_t *expr;
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    expr = parse_expr(next_token, NULL);
    ternary_end_on_indent = true;
  } else {
    expr = parse_expr(next_token, NULL);
    ternary_end_on_indent = false;
  }
  return expr;
}

static void parse_omit_lf_else(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_ELSE:
    TERMINAL(KEYWORD_ELSE);
    break;
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_DEDENT);
    TERMINAL(KEYWORD_ELSE);
    break;
  default:
    syntax_error("omit_lf_else");
  }
}

static void parse_end_on_indent(token_t *next_token) {
  if (ternary_end_on_indent) {
    switch (next_token->type) {
    case TYPE_EOF:
      TERMINAL(TYPE_EOF);
      break;

    case TYPE_LF:
      NON_TERMINAL(else_end_on_indent);
      break;

    default:
      syntax_error("end_on_indent");
    }
  } else {
    // continue
  }
}

static void parse_else_end_on_indent(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_LF:
    TERMINAL(TYPE_LF);
    NON_TERMINAL(else_end_on_indent);
    break;
  case TYPE_DEDENT:
    TERMINAL(TYPE_DEDENT);
    break;
  default:
    syntax_error("else_end_on_indent");
  }
}

// todo: don't exit right away!
int parse() {

  symtable = symtable_init();
  insert_builtin_functions(symtable);
  ast_init(parser_get_ast()); // freed by the caller with ast_destroy()
  memset(ast_builder(), 0, sizeof(*ast_builder()));
  token_t next_token;
  int rc = get_next_token(&next_token);
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }

  parse_prolog(&next_token);
  MAINCNTAFTERPARSE(); // Checks if 1 main function

  // forward calls
  int resolve_rc = ast_resolve(parser_get_ast(), symtable);
  if (resolve_rc != 0)
    exit(resolve_rc);
  destroy_symtable(symtable);
  free_ast_builder();
  return EXIT_SUCCESS;
}
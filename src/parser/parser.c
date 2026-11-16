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

#include "../error.h"
#include "../scanner.h"
#include "../symtable/symtable.h"
#include "expression.h"
#include "parser_p.h"
#include "parser_utils.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

temp_varval_symbol_t varval_buffer;

temp_func_symbol_t func_buffer;

symtable_t *symtable;

static val_type_t last_expr_type = VAL_UNKNOWN;

static val_type_t parse_expr(token_t *next, token_t *look) {
  postfix_t out = {.expr_type = VAL_UNKNOWN};
  int rc = parse_expression(next, look, &out); // <- tady byl parse_expr
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }
  last_expr_type = out.expr_type;
  return last_expr_type;
}

static void syntax_error(const char *msg) {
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
  TERMINAL(TYPE_IDENTIFIER);
  TERMINAL(TYPE_COLON);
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
  TERMINAL(KEYWORD_DEF);
  TERMINAL(TYPE_IDENTIFIER);
  NON_TERMINAL(omit_parentheses);
  NON_TERMINAL(omit_return_type);
  TERMINAL(TYPE_ASSIGN);
  NON_TERMINAL(block_or_oneline);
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

static void register_current_function(bool is_main) {
  sym_data_t added_symbol = {
      .kind = SYM_FUNC,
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

  if (insert_function(symtable, func_buffer.identifier, &added_symbol) ==
      NULL) {
    exit(SEM_ERR_REDEF);
  }
}

static void parse_def_non_main(token_t *next_token) {
  bool is_main = next_def_is_main;
  next_def_is_main = false;
  TERMINAL(KEYWORD_DEF);
  func_buffer.identifier = strdup(next_token->att.string);
  if (func_buffer.identifier == NULL) {
    exit(INTERN_ERR);
  }
  func_buffer.parameters = NULL;
  func_buffer.param_count = 0;
  TERMINAL(TYPE_IDENTIFIER);
  ENTERSCOPE();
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
  register_current_function(is_main);
  TERMINAL(TYPE_ASSIGN);
  NON_TERMINAL(block_or_oneline);
  LEAVESCOPE();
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
  TERMINAL(TYPE_LPAREN);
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

static void parse_block_or_oneline(token_t *next_token) {
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    NON_TERMINAL(block);
  } else {
    NON_TERMINAL(ternary_or_expression);
  }
}

static void parse_parameters(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_IDENTIFIER: {
    char *name = strdup(next_token->att.string);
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
    current_param_count++;
    func_buffer.parameters =
        realloc(func_buffer.parameters,
                sizeof(parameter_t) * (func_buffer.param_count + 1));
    if (func_buffer.parameters == NULL) {
      exit(INTERN_ERR);
    }
    func_buffer.parameters[func_buffer.param_count].identifier = strdup(name);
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
    NON_TERMINAL(parameters);
    break;

  case TYPE_RPAREN:
    break;
  default:
    syntax_error("comma");
  }
}

static void declare_loop_var(char *name) {
    sym_data_t inserted_var = {
        .kind = SYM_VAR,
        .details.var.type = VAL_INT, 
        .details.var.is_modifiable = false,
        .details.var.is_param = false,
        .details.var.unique_id = get_unique_id()
    };

    if (insert_symbol(symtable, name, &inserted_var) == NULL) {
        exit(INTERN_ERR);
    }
}

static void parse_for_rest(token_t *next_token) {
  switch (next_token->type) {
  case TYPE_LF: // NEW LINE AFTER KEYWORD FOR
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);

    char *loop_var_name_lf = strdup(next_token->att.string);
    if (loop_var_name_lf == NULL) {
      exit(INTERN_ERR);
    }
    TERMINAL(TYPE_IDENTIFIER);
    TERMINAL(TYPE_ARROW);
    
    parse_expr(next_token, NULL);
    if (last_expr_type != VAL_INT) {
        exit(SEM_ERR_COMP); // Chyba 6: zacatek rozsahu musi byt Int[cite: 11]
    }

    if (next_token->type == TYPE_IDENTIFIER &&
        strcmp(next_token->att.string, "to") == 0) {
      TERMINAL_IDENTIFIER("to");
    } else {
      TERMINAL_IDENTIFIER("until");
    }
    
    parse_expr(next_token, NULL);
    if (last_expr_type != VAL_INT) {
        exit(SEM_ERR_COMP); // Chyba 6: konec rozsahu musi byt Int[cite: 11]
    }

    if (next_token->type != TYPE_LF) {
      TERMINAL_IDENTIFIER("by");
      parse_expr(next_token, NULL);
      if (last_expr_type != VAL_INT) {
          exit(SEM_ERR_COMP); // Chyba 6: krok musi byt Int[cite: 11]
      }
    }
    
    ENTERSCOPE();
    declare_loop_var(loop_var_name_lf);
    
    TERMINAL(TYPE_LF);

    while (next_token->type == KEYWORD_IF) {
      TERMINAL(KEYWORD_IF);
      parse_expr(next_token, NULL);
      if (last_expr_type != VAL_BOOLEAN) {
          exit(SEM_ERR_COMP); // Chyba 6: straz musi byt Boolean[cite: 11]
      }
      TERMINAL(TYPE_LF);
    }

    TERMINAL(TYPE_DEDENT);
    TERMINAL(KEYWORD_DO);

    if (next_token->type == TYPE_LF) { // EXPRESSIONS ON NEW LINE, DEDENT
      TERMINAL(TYPE_LF);
      TERMINAL(TYPE_INDENT);
      NON_TERMINAL(block);
    } else {
      parse_expr(next_token, NULL); // ONE LINE FOR LOOP
    }
    
    LEAVESCOPE();
    break;

  case TYPE_IDENTIFIER: { // CONDITIONS IN SAME LINE AS FOR KEYWORD
    char *loop_var_name_id = strdup(next_token->att.string);
    if (loop_var_name_id == NULL) {
      exit(INTERN_ERR);
    }
    TERMINAL(TYPE_IDENTIFIER);
    TERMINAL(TYPE_ARROW);
    
    parse_expr(next_token, NULL);
    if (last_expr_type != VAL_INT) {
        exit(SEM_ERR_COMP); // Chyba 6: zacatek rozsahu musi byt Int[cite: 11]
    }

    if (next_token->type == TYPE_IDENTIFIER &&
        strcmp(next_token->att.string, "to") == 0) {
      TERMINAL_IDENTIFIER("to");
    } else {
      TERMINAL_IDENTIFIER("until");
    }
    
    parse_expr(next_token, NULL);
    if (last_expr_type != VAL_INT) {
        exit(SEM_ERR_COMP); // Chyba 6: konec rozsahu musi byt Int[cite: 11]
    }

    if (next_token->type != KEYWORD_DO && next_token->type != TYPE_LF) {
      TERMINAL_IDENTIFIER("by");
      parse_expr(next_token, NULL);
      if (last_expr_type != VAL_INT) {
          exit(SEM_ERR_COMP); // Chyba 6: krok musi byt Int[cite: 11]
      }
    }

    TERMINAL(KEYWORD_DO);
    
    ENTERSCOPE();
    declare_loop_var(loop_var_name_id);

    if (next_token->type == TYPE_LF) {
      TERMINAL(TYPE_LF);
      TERMINAL(TYPE_INDENT);
      NON_TERMINAL(block);
    } else {
      parse_expr(next_token, NULL);
    }
    
    LEAVESCOPE();
    break;
  }
  default:
    syntax_error("for_rest");
  }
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
  if (next_token->type != TYPE_LF && next_token->type != TYPE_SEMICOLON &&
      next_token->type != TYPE_DEDENT && next_token->type != TYPE_EOF) {
    NON_TERMINAL(ternary_or_expression);
  }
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
    NON_TERMINAL(if_statement);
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
    parse_expr(next_token, NULL);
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
  // identifier_statement -> TYPE_IDENTIFIER TYPE_ASSIGN ternary_or_expression
  if (next_token->type == TYPE_IDENTIFIER) {
    if (lookahead_token.type == TYPE_ASSIGN) {
      int rc = get_next_token(next_token);
      if (rc != EXIT_SUCCESS) {
        fprintf(stderr, "Scanner error\n");
        exit(rc);
      }
      NON_TERMINAL(ternary_or_expression);
    } else {
      parse_expr(next_token, &lookahead_token);
    }
  }
}

static void parse_if_statement(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_IF:
    TERMINAL(KEYWORD_IF);
    parse_expr(next_token, NULL);
    if (last_expr_type != VAL_BOOLEAN) {
        exit(SEM_ERR_COMP);
    }
    TERMINAL(KEYWORD_THEN);
    NON_TERMINAL(if_body);
    if (next_token->type == KEYWORD_ELSE) {
      TERMINAL(KEYWORD_ELSE);
      if (next_token->type == KEYWORD_IF) {
        NON_TERMINAL(if_statement); // else if
      } else {
        NON_TERMINAL(if_body);
      }
    }
    break;
  default:
    syntax_error("if_statement");
  }
}

static void parse_if_body(token_t *next_token) {

  ENTERSCOPE();
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    NON_TERMINAL(block);
  } else {
    parse_expr(next_token, NULL);
  }
  LEAVESCOPE();
}

static void parse_var_definition(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_VAR:
    TERMINAL(KEYWORD_VAR);
    add_identifier_buffer(&varval_buffer, next_token->att.string);
    if (find_local(symtable, varval_buffer.identifier) != NULL) {
      exit(SEM_ERR_REDEF);
    }
    varval_buffer.is_modifiable = true;

    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(var_val_ids);
    TERMINAL(TYPE_ASSIGN);
    NON_TERMINAL(ternary_or_expression);
    if (varval_buffer.has_type) {
        // Kontrola shody typů, povolena je konverze z Int na Double
        if (varval_buffer.type != last_expr_type) {
            if (!(varval_buffer.type == VAL_DOUBLE && last_expr_type == VAL_INT)) {
                exit(SEM_ERR_COMP); // Sémantická chyba 6: nekompatibilní typy
            }
        }
    } else if (last_expr_type == VAL_UNKNOWN) {
        // Typ nebyl uveden a nelze ho odvodit z výrazu
        exit(SEM_ERR_COMP); 
    }

    // Pokud je proměnná Double a výraz Int, musíme si typ upravit na Double (implicitní konverze)
    val_type_t final_type = (varval_buffer.has_type && varval_buffer.type == VAL_DOUBLE) ? VAL_DOUBLE : last_expr_type;

    store_varval_buffer(symtable, &varval_buffer, final_type);
    break;
  default:
    syntax_error("var_definition");
  }
}

static void parse_val_definition(token_t *next_token) {
  switch (next_token->type) {
  case KEYWORD_VAL:
    TERMINAL(KEYWORD_VAL);

    add_identifier_buffer(&varval_buffer, next_token->att.string);
    if (find_local(symtable, varval_buffer.identifier) != NULL) {
      exit(SEM_ERR_REDEF);
    }
    varval_buffer.is_modifiable = false;

    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(var_val_ids);
    TERMINAL(TYPE_ASSIGN);
    NON_TERMINAL(ternary_or_expression);
    if (varval_buffer.has_type) {
        // Kontrola shody typů, povolena je konverze z Int na Double
        if (varval_buffer.type != last_expr_type) {
            if (!(varval_buffer.type == VAL_DOUBLE && last_expr_type == VAL_INT)) {
                exit(SEM_ERR_COMP); // Sémantická chyba 6: nekompatibilní typy
            }
        }
    } else if (last_expr_type == VAL_UNKNOWN) {
        // Typ nebyl uveden a nelze ho odvodit z výrazu
        exit(SEM_ERR_COMP); 
    }

    // Pokud je proměnná Double a výraz Int, musíme si typ upravit na Double (implicitní konverze)
    val_type_t final_type = (varval_buffer.has_type && varval_buffer.type == VAL_DOUBLE) ? VAL_DOUBLE : last_expr_type;

    store_varval_buffer(symtable, &varval_buffer, final_type);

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
  switch (next_token->type) {
  case KEYWORD_WHILE:
    TERMINAL(KEYWORD_WHILE);
    parse_expr(next_token, NULL);

    if (last_expr_type != VAL_BOOLEAN) {
        exit(SEM_ERR_COMP);
    }

    TERMINAL(KEYWORD_DO);
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    ENTERSCOPE();
    NON_TERMINAL(block);
    LEAVESCOPE();
    break;
  default:
    syntax_error("while_loop");
  }
}

// CONTROL
static void parse_ternary_or_expression(token_t *next_token) {
  ternary_end_on_indent = false;
  if (next_token->type == KEYWORD_IF) {
    TERMINAL(KEYWORD_IF);
    parse_expr(next_token, NULL);
    TERMINAL(KEYWORD_THEN);
    NON_TERMINAL(omit_lf_expression);
    NON_TERMINAL(omit_lf_else);

    if (next_token->type == KEYWORD_IF) {
      // else if: the nested ternary handles its own end_on_indent
      NON_TERMINAL(ternary_or_expression);
    } else {
      NON_TERMINAL(omit_lf_expression);
      NON_TERMINAL(end_on_indent);
    }
  } else {
    parse_expr(next_token, NULL);
  }
}

static void parse_omit_lf_expression(token_t *next_token) {
  if (next_token->type == TYPE_LF) {
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    parse_expr(next_token, NULL);

    ternary_end_on_indent = true;
  } else {
    parse_expr(next_token, NULL);

    ternary_end_on_indent = false;
  }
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
  token_t next_token;
  int rc = get_next_token(&next_token);
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }

  parse_prolog(&next_token);
  MAINCNTAFTERPARSE(); // Checks if 1 main function
  destroy_symtable(symtable);
  return EXIT_SUCCESS;
}

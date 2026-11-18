#include "expression.h"
#include "../global_utils/safe_alloc_utils.h"
#include "../stack/include/stack.h"
#include "expression_p.h"
#include "../linked_list/linked_list_params.h"

#define INIT_POSTFIX_TOKEN_COUNT 100

static int parse_table[NON_TERMINAL_CNT][TERMINAL_CNT];
static int precedence_table[PTAB_SIZE][PTAB_SIZE];

// ---- postfix output ----

static postfix_t *init_postfix_tokens(int init_token_cnt) {
  postfix_t *postfix_tokens;
  SAFE_MALLOC(postfix_tokens, sizeof(postfix_t));
  postfix_tokens->expr_type = UNKNOWN;
  postfix_tokens->token_cnt = 0;
  postfix_tokens->token_cap = init_token_cnt;

  SAFE_CALLOC(postfix_tokens->tokens, init_token_cnt, sizeof(symtable_token_t));
  return postfix_tokens;
}

static void output_increment_cnt_realloc_tokens(postfix_t *output) {
  output->token_cnt++;

  if (output->token_cnt == output->token_cap) {
    symtable_token_t *realloc_ptr;
    SAFE_REALLOC(realloc_ptr, output->tokens, output->token_cap * 2 * sizeof(symtable_token_t));
    memset(realloc_ptr + output->token_cap, 0, output->token_cap * sizeof(symtable_token_t)); // zero the new memory

    output->tokens = realloc_ptr;

    output->token_cap *= 2;
  }
}

// Remembers amount of args lists a call had and how many args each list has
static void set_arg_lists(symtable_token_t *item, parameters_head_t *param_list){
  item->braces_cnt = 0;
  item->brace_sizes = NULL;

  if (param_list == NULL || param_list->braces_cnt == 0)
    return;
  
  item->braces_cnt = param_list->braces_cnt;
  SAFE_MALLOC(item->brace_sizes, item->braces_cnt*sizeof(size_t));
  param_brace_t *brace = param_list->first;
  for (size_t i=0; i<item->braces_cnt; i++){
    item->brace_sizes[i] = brace->param_cnt;
    brace = brace->next;
  }
}

static void add_token_to_output(postfix_t *output, grammar_symbol_t *gs, parameters_head_t *param_list) {
  if (output->token_cnt == output->token_cap) {
    symtable_token_t *realloc_ptr;
    SAFE_REALLOC(realloc_ptr, output->tokens, output->token_cap * 2 * sizeof(symtable_token_t));
    output->tokens = realloc_ptr;

    output->token_cap *= 2;
  }

  output->tokens[output->token_cnt].token = gs->token;
  switch (gs->token.type)
  {
  case TYPE_INT:
    output->expr_type = VAL_INT;
    output->tokens[output->token_cnt].identifier_type = LITERAL;
    output->tokens[output->token_cnt].type = VAL_INT;
    output->tokens[output->token_cnt].impl_int_conversion = false;

    output_increment_cnt_realloc_tokens(output);
    break;
  case TYPE_DOUBLE:
    output->expr_type = VAL_DOUBLE;
    output->tokens[output->token_cnt].identifier_type = LITERAL;
    output->tokens[output->token_cnt].type = VAL_DOUBLE;

    output_increment_cnt_realloc_tokens(output);
    break;
  case TYPE_STRING:
    output->expr_type = VAL_STRING;
    output->tokens[output->token_cnt].identifier_type = LITERAL;
    output->tokens[output->token_cnt].type = VAL_STRING;

    output_increment_cnt_realloc_tokens(output);
    break;
  case KEYWORD_TRUE:
    output->expr_type = VAL_BOOLEAN;
    output->tokens[output->token_cnt].identifier_type = LITERAL;
    output->tokens[output->token_cnt].type = VAL_BOOLEAN;

    output_increment_cnt_realloc_tokens(output);
    break;
  case KEYWORD_FALSE:
    output->expr_type = VAL_BOOLEAN;
    output->tokens[output->token_cnt].identifier_type = LITERAL;
    output->tokens[output->token_cnt].type = VAL_BOOLEAN;

    output_increment_cnt_realloc_tokens(output);
    break;
  case TYPE_RPAREN:
    output->expr_type = VAL_UNIT;
    output->tokens[output->token_cnt].identifier_type = LITERAL;
    output->tokens[output->token_cnt].type = VAL_UNIT;
    output->tokens[output->token_cnt].token.type = TYPE_UNIT;

    output_increment_cnt_realloc_tokens(output);
    break;
  case TYPE_IDENTIFIER:
    sym_data_t *sd = find_global(symtable, gs->token.att.string);
    if (sd == NULL) {
      symtable_token_t *output_token = &output->tokens[output->token_cnt];
      output_token->type = UNKNOWN;
      output_token->identifier_type = FUNC;
      set_arg_lists(output_token, param_list);
      output->expr_type = UNKNOWN;

      output_increment_cnt_realloc_tokens(output);
      break;
    }

    switch (sd->kind)
    {
    case SYM_VAR:
      val_type_t var_ret_type = sd->details.var.type;
      output->expr_type = var_ret_type;
      output->tokens[output->token_cnt].identifier_type = LITERAL;
      output->tokens[output->token_cnt].type = var_ret_type;

      output_increment_cnt_realloc_tokens(output);
      break;
    case SYM_FUNC:
      val_type_t func_ret_type = sd->details.func.ret_type;
      output->expr_type = func_ret_type;
      output->tokens[output->token_cnt].identifier_type = FUNC;
      output->tokens[output->token_cnt].type = func_ret_type;
      set_arg_lists(&output->tokens[output->token_cnt], param_list);

      // implicit conversion of parameter check
      size_t param_idx = 0;
      param_brace_t *cur_brace = param_list->first;
      for (size_t i = 0; i < param_list->braces_cnt; i++) {
        param_node_t *cur_param = cur_brace->parameters;
        for (size_t j = 0; j < cur_brace->param_cnt; j++) {
          // Int argument for a Double parameter -> convert its last item
          if (cur_param->param_type == VAL_INT &&
              sd->details.func.param_types[param_idx] == VAL_DOUBLE) {
            output->tokens[cur_param->last_item_idx].impl_int_conversion = true;
          }

          param_idx++;
          cur_param = cur_param->next;
        }
        cur_brace = cur_brace->next;
      }

      output_increment_cnt_realloc_tokens(output);
      break;
    default:
      break;
    }
    break;
  default:
    break;
  }
}

static void add_tokens_to_output(postfix_t *tokens_postfix, postfix_t *output) {
  if (output == NULL) { // caller doesn't want the postfix
    return;
  }

  size_t needed = output->token_cnt + tokens_postfix->token_cnt;
  if (needed > output->token_cap) {
    size_t new_cap = output->token_cap;
    if (new_cap == 0) {
      new_cap = INIT_POSTFIX_TOKEN_COUNT;
    }
    while (new_cap < needed) {
      new_cap *= 2;
    }
    symtable_token_t *new_ptr;
    SAFE_REALLOC(new_ptr, output->tokens, new_cap * sizeof(symtable_token_t));

    output->tokens = new_ptr;
    output->token_cap = new_cap;
  }

  for (size_t i = 0; i < tokens_postfix->token_cnt; i++) {
    output->tokens[output->token_cnt++] = tokens_postfix->tokens[i];
  }

  output->expr_type = tokens_postfix->expr_type;
}

// ---- types / semantic checks ----

// TODO: add_postfix_token() with realloc if no more space

static bool int_or_double(val_type_t type) {
  return (type == VAL_INT || type == VAL_DOUBLE);
}

static bool types_neq(val_type_t type_1, val_type_t type_2) {
  return !(type_1 == type_2);
}

static bool is_ineq_comparable(grammar_symbol_t *subexpr_e_1, grammar_symbol_t *subexpr_e_2) {
  val_type_t e1_type = subexpr_e_1->subexpr_type;
  val_type_t e2_type = subexpr_e_2->subexpr_type;

  // check if type is ineq comparable on its own
  switch (e1_type)
  {
  case VAL_INT:
  case VAL_DOUBLE:
  case VAL_STRING:
  case UNKNOWN:
    break;
  
  default:
    return false;
    break;
  }

  switch (e2_type)
  {
  case VAL_INT:
  case VAL_DOUBLE:
  case VAL_STRING:
  case UNKNOWN:
    break;
  
  default:
    return false;
    break;
  }

  // same types
  if (e1_type == e2_type) {
    return true;
  } else if ( // int double mix
    (e1_type == VAL_INT && e2_type == VAL_DOUBLE) ||
    (e1_type == VAL_DOUBLE && e2_type == VAL_INT) ||

    (e1_type == VAL_INT && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_INT) ||

    (e1_type == VAL_DOUBLE && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_DOUBLE) ||

    (e1_type == VAL_STRING && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_STRING)
  ) {
    return true;
  }

  return false;
}

static bool is_eq_comparable(grammar_symbol_t *subexpr_e_1, grammar_symbol_t *subexpr_e_2) {
  val_type_t e1_type = subexpr_e_1->subexpr_type;
  val_type_t e2_type = subexpr_e_2->subexpr_type;

  if (e1_type == e2_type) {
    return true;
  } else if (
    // ipl. int conversion
    (e1_type == VAL_INT && e2_type == VAL_DOUBLE) ||
    (e1_type == VAL_DOUBLE && e2_type == VAL_INT) ||

    // comparisons with UNKNOWN
    (e1_type == VAL_INT && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_INT) ||

    (e1_type == VAL_DOUBLE && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_DOUBLE) ||

    (e1_type == VAL_STRING && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_STRING) ||

    (e1_type == VAL_BOOLEAN && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_BOOLEAN) ||

    (e1_type == VAL_UNIT && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == VAL_UNIT) ||

    (e1_type == UNKNOWN && e2_type == UNKNOWN) ||
    (e1_type == UNKNOWN && e2_type == UNKNOWN)
  ) {
    return true;
  }

  return false;
}

static bool arg_type_ok(val_type_t param, val_type_t arg) {
  return param == VAL_ANY || param == arg || arg == UNKNOWN ||
         (param == VAL_DOUBLE && arg == VAL_INT); // implicit Int -> Double
}

static void check_args(func_info_t *func, parameters_head_t *param_list, const char *identifier, postfix_t *output) {
  size_t expected_braces;
  if (func->parameterless) { // answer
    expected_braces = 0;
  } else if (func->param_list_count == 0) { // ordinary function: foo(...)
    expected_braces = 1;
  } else { // foo(...)(...)...
    expected_braces = (size_t)func->param_list_count;
  }
  if (param_list->braces_cnt != expected_braces) {
    fprintf(stderr, "Wrong number of argument lists in call of '%s'\n", identifier);
    exit(SEM_ERR_ARGS);
  }

  param_brace_t *cur_brace = param_list->first;
  size_t param_idx = 0; // index into func->param_types (all lists flattened)
  for (size_t i = 0; i < param_list->braces_cnt; i++) {
    size_t expected_size;
    if (func->param_list_count == 0) { // one list, param_list_sizes is NULL
      expected_size = (size_t)func->param_count;
    } else {
      expected_size = (size_t)func->param_list_sizes[i];
    }
    if (cur_brace->param_cnt != expected_size) {
      fprintf(stderr, "Wrong number of arguments in call of '%s'\n", identifier);
      exit(SEM_ERR_ARGS);
    }

    param_node_t *cur_param = cur_brace->parameters;
    for (size_t j = 0; j < cur_brace->param_cnt; j++) {
      if (!arg_type_ok(func->param_types[param_idx], cur_param->param_type)) {
        fprintf(stderr, "Wrong type of argument in call of '%s'\n", identifier);
        exit(SEM_ERR_ARGS);
      }

      if (output != NULL) {
        if (cur_param->param_type == VAL_INT && func->param_types[param_idx] == VAL_DOUBLE) {
          output->tokens[cur_param->last_item_idx].impl_int_conversion = true;
        }
      }
      param_idx++;
      cur_param = cur_param->next;
    }
    cur_brace = cur_brace->next;
  }
}

// comments generated by AI

static val_type_t function_semantic_check(const char *identifier, parameters_head_t *param_list) {
  sym_data_t *symbol = find_global(symtable, identifier);
  if (symbol == NULL) {
    return UNKNOWN;
  }

  if (symbol->kind == SYM_VAR) {
    if (param_list->braces_cnt != 0) { // x(1)
      fprintf(stderr, "'%s' is not a function\n", identifier);
      exit(SEM_ERR_UNDEF);
    }
    return symbol->details.var.type;
  }

  func_info_t *func = &symbol->details.func;
  check_args(func, param_list, identifier, NULL);

  return func->ret_type;
}

static val_type_t token_to_val_type_remap(TokenTypeKeyword token_type) {
  switch (token_type)
  {
  case TYPE_INT:
    return VAL_INT;
  case TYPE_STRING:
    return VAL_STRING;
  case TYPE_DOUBLE:
    return VAL_DOUBLE;
  case KEYWORD_TRUE:
    return VAL_BOOLEAN;
  case KEYWORD_FALSE:
    return VAL_BOOLEAN;
  default:
    return UNKNOWN;
    break;
  }
}

// ---- grammar symbols / stack ----

static grammar_symbol_t *allocate_grammar_symbol(grammar_symbol_t gs) {
  grammar_symbol_t *gs_ptr;
  SAFE_MALLOC(gs_ptr, sizeof(grammar_symbol_t));
  *gs_ptr = gs;

  return gs_ptr;
}

bool is_terminal(grammar_symbol_t grammar_symbol) {
  return grammar_symbol.terminal;
}

static void push_symbol_stack_and_token(stack_t *stack, int symbol, bool is_terminal, token_t *token) {
  grammar_symbol_t gs = {0};
    if ((is_terminal)) {
      gs.grammar_symbol.token_kw = (TokenTypeKeyword)symbol;
    } else {
      if (symbol < (int)EXTRA_UMINUS) {
        gs.grammar_symbol.non_terminal = (NON_TERMINAL_T)symbol;
      } else {
        gs.grammar_symbol.extra_token = (EXTRA_TOKENS_T)symbol;
      }
    }
    gs.terminal = is_terminal;

    if (token != NULL) {
      gs.token = *token;
      gs.has_token = true;
    } else {
      gs.has_token = false;
    }

    stack_push(stack, allocate_grammar_symbol(gs));
}

static void push_symbol(stack_t *stack, int symbol, bool is_terminal) {
  push_symbol_stack_and_token(stack, symbol, is_terminal, NULL);
}

static void push_e(stack_t *stack, val_type_t subexpr_type, size_t subexpr_size) {
  grammar_symbol_t gs = {0};
  gs.grammar_symbol.extra_token = EXTRA_E;
  gs.has_token = false;
  gs.terminal = false;
  gs.subexpr_type = subexpr_type;
  gs.subexpr_size = subexpr_size;

  stack_push(stack, allocate_grammar_symbol(gs));
}

static bool symbol_eq(grammar_symbol_t *symbol, token_t *token) {
  if (symbol->terminal) {
    if (symbol->grammar_symbol.token_kw == token->type) {
      return true;
    }
  }

  return false;
}

// ---- LL parser for 'i' (identifiers, calls) ----

/**
 * Parsing Rules:
 *
 * E -> E && E
 * E -> E || E
 * E -> !E
 *
 * E -> E < E
 * E -> E > E
 * E -> E <= E
 * E -> E >= E
 * E -> E == E
 * E -> E != E
 *
 * E -> E * E
 * E -> E / E
 * E -> E + E
 * E -> E - E
 * E -> (E)
 *
 * E -> UMINUS E // UMINUS != '-'
 *
 * E -> i
 * E -> () // Unit
 * E -> E .id
 *
 * i                -> ID func_call_or_id | literal // Unit rule in E -> ()
 * // ID can still be a func_call with no '( params )'
 * func_call_or_id  -> args_call func_call_or_id | eps
 * args_call        -> ( args )
 * args             -> arg args_tail | eps
 * args_tail        -> , arg args_tail | eps
 *
 * arg              -> parse_expression() // recursively
 * literal          -> INT | DOUBLE | STRING | TRUE | FALSE
 */

// used for 'i' NT in Parsing Rules
static void init_parse_table() {
  // i -> ID func_call_or_id
  parse_table[NT_I][TYPE_IDENTIFIER] = 1;

  // i -> literal
  parse_table[NT_I][TYPE_INT] = 2;
  parse_table[NT_I][TYPE_DOUBLE] = 2;
  parse_table[NT_I][TYPE_STRING] = 2;
  parse_table[NT_I][KEYWORD_TRUE] = 2;
  parse_table[NT_I][KEYWORD_FALSE] = 2;

  // func_call_or_id -> args_call func_call_or_id
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LPAREN] = 3;

  // func_call_or_id -> eps
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_RPAREN] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_PLUS] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_MINUS] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_MUL] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_DIV] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_OR] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_AND] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LT] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LEQ] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_GT] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_GEQ] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_EQ] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_NEQ] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_SEPERATOR] = 4; // f(a, b)
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_DOT] = 4;       // foo().toString
  // $ add all upcoming tokens EPS RULE!!!
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LF] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_EOF] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_SEMICOLON] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_DEDENT] = 4;

  parse_table[NT_FUNC_CALL_OR_ID][KEYWORD_DO] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][KEYWORD_THEN] = 4;
  parse_table[NT_FUNC_CALL_OR_ID][KEYWORD_ELSE] = 4;

  parse_table[NT_FUNC_CALL_OR_ID][TYPE_IDENTIFIER] = 4; // to, until, by

  // args_call -> ( args )
  parse_table[NT_ARGS_CALL][TYPE_LPAREN] = 5;

  // args -> arg args_tail
  parse_table[NT_ARGS][TYPE_IDENTIFIER] = 6;
  parse_table[NT_ARGS][TYPE_INT] = 6;
  parse_table[NT_ARGS][TYPE_DOUBLE] = 6;
  parse_table[NT_ARGS][TYPE_STRING] = 6;
  parse_table[NT_ARGS][KEYWORD_TRUE] = 6;
  parse_table[NT_ARGS][KEYWORD_FALSE] = 6;
  parse_table[NT_ARGS][TYPE_LPAREN] = 6; // Unit | (E)
  parse_table[NT_ARGS][TYPE_MINUS] = 6;  // foo(-1)
  parse_table[NT_ARGS][TYPE_NOT] = 6;    // foo(!a)

  // args -> eps
  parse_table[NT_ARGS][TYPE_RPAREN] = 7;

  // args_tail -> , arg args_tail
  parse_table[NT_ARGS_TAIL][TYPE_SEPERATOR] = 8;

  // args_tail -> eps
  parse_table[NT_ARGS_TAIL][TYPE_RPAREN] = 9;

  // arg -> ID
  // call parse_expression(), no NT to push

  // literal -> INT
  parse_table[NT_LITERAL][TYPE_INT] = 13;

  // literal -> DOUBLE
  parse_table[NT_LITERAL][TYPE_DOUBLE] = 14;

  // literal -> STRING
  parse_table[NT_LITERAL][TYPE_STRING] = 15;

  // literal -> TRUE
  parse_table[NT_LITERAL][KEYWORD_TRUE] = 16;

  // literal -> FALSE
  parse_table[NT_LITERAL][KEYWORD_FALSE] = 17;
}

// used for 'i' NT in Parsing Rules
static void apply_production(stack_t *stack, int production, parameters_head_t *param_list) {
  switch (production) {
  case 1: // i -> ID func_call_or_id
    push_symbol(stack, NT_FUNC_CALL_OR_ID, false);
    push_symbol(stack, TYPE_IDENTIFIER, true);
    break;
  case 2: // i -> literal
    push_symbol(stack, NT_LITERAL, false);
    break;
  case 3: // func_call_or_id -> args_call func_call_or_id
    insert_braces_last(param_list); // save foo'(...)'

    push_symbol(stack, NT_FUNC_CALL_OR_ID, false);
    push_symbol(stack, NT_ARGS_CALL, false);
    break;
  case 4: // func_call_or_id -> eps
    break;
  case 5: // args_call -> ( args )
    push_symbol(stack, TYPE_RPAREN, true);
    push_symbol(stack, NT_ARGS, false);
    push_symbol(stack, TYPE_LPAREN, true);
    break;
  case 6: // args -> arg args_tail
    push_symbol(stack, NT_ARGS_TAIL, false);
    push_symbol(stack, NT_ARG, false);
    break;
  case 7: // args -> eps
    break;
  case 8: // args_tail -> , args (args may be eps => trailing comma)
    push_symbol(stack, NT_ARGS, false);
    push_symbol(stack, TYPE_SEPERATOR, true);
    break;
  case 9: // args_tail -> eps
    break;
  case 10: // arg -> ID
    push_symbol(stack, TYPE_IDENTIFIER, true);
    break;
  case 11: // arg -> literal
    push_symbol(stack, NT_LITERAL, false);
    break;
  case 12: // arg -> ( ) // Unit
    push_symbol(stack, TYPE_RPAREN, true);
    push_symbol(stack, TYPE_LPAREN, true);
    break;
  case 13: // literal -> INT
    push_symbol(stack, TYPE_INT, true);
    break;
  case 14: // literal -> DOUBLE
    push_symbol(stack, TYPE_DOUBLE, true);
    break;
  case 15: // literal -> STRING
    push_symbol(stack, TYPE_STRING, true);
    break;
  case 16: // literal -> TRUE
    push_symbol(stack, KEYWORD_TRUE, true);
    break;
  case 17: // literal -> FALSE
    push_symbol(stack, KEYWORD_FALSE, true);
    break;
  default:
    syntax_error("Expression with wrong format");
    break;
  }
}

static int get_next_token_lookahead(token_t *next_token, token_t **lookahead_token) {
  int rc;
  if (*lookahead_token == NULL) {
    if ((rc = get_next_token(next_token)) != EXIT_SUCCESS) {
      return rc;
    }
  } else {
    *next_token = **lookahead_token;
    *lookahead_token = NULL;
  }
  return EXIT_SUCCESS;
}

// main loop of the predictive 'i' parser: runs until the stack is empty
/**
 * i                -> ID func_call_or_id | literal // Unit rule in E -> ()
 * // ID can still be a func_call with no '( params )'
 * func_call_or_id  -> args_call func_call_or_id | eps
 * args_call        -> ( args )
 * args             -> arg args_tail | eps
 * args_tail        -> , arg args_tail | eps
 *
 * arg              -> parse_expression() // recursively
 * literal          -> INT | DOUBLE | STRING | TRUE | FALSE
 */
/**
 * Only parses one 'i' (literal, variable, call), no semantic checks: those are
 * done when 'i' is reduced (apply_parsing_rule: E -> i, E -> E .id).
 *
 * subexpr_type: type of a literal, UNKNOWN for an identifier (its type is
 *               known only after function_semantic_check() in the reduction)
 * subexpr_size: number of output items of this E
 * returns:      argument lists of the call (no braces for a variable or a
 *               literal); the caller owns it and frees it with free_all()
 */
static parameters_head_t *run_i_parser(token_t *next_token, token_t **lookahead_token, postfix_t *output,
                                       val_type_t *subexpr_type, size_t *subexpr_size) {
  size_t start_cnt = output->token_cnt; // output items before this i
  stack_t *stack = stack_init(STACK_INIT_CAPACITY);
  parameters_head_t *param_list = init_parameters_list(); // create list of params in foo(...)...

  push_symbol(stack, NT_FUNC_CALL_OR_ID, false);
  push_symbol(stack, next_token->type, true); // ID

  *subexpr_type = token_to_val_type_remap(next_token->type); // UNKNOWN for ID

  while (stack_stored_cnt(stack) != 0) {
    grammar_symbol_t *symbol = stack_pop(stack);

    if (!symbol->terminal && symbol->grammar_symbol.non_terminal == NT_ARG) {
      parse_expression(next_token, *lookahead_token, output); // foo(goo(expression)) - recursively
      *lookahead_token = NULL;

      // the argument's items were just appended; its last one is at the end
      insert_parameter_last_braces_idx(param_list, output->expr_type, output->token_cnt - 1);
      continue;
    }

    if (symbol->terminal) {
      if (!symbol_eq(symbol, next_token)) {
        syntax_error("Expression wrong format");
      }
      bool was_comma = (symbol->grammar_symbol.token_kw == TYPE_SEPERATOR);
      int rc = get_next_token_lookahead(next_token, lookahead_token);
      if (rc != EXIT_SUCCESS) { // TODO: new syntax_error func
        exit(rc);
      }
      // trailing comma needs a LF before ')'
      if (was_comma && next_token->type == TYPE_RPAREN && !next_token->nl_before) {
        syntax_error("Trailing comma requires a line break before ')'");
      }
    } else if (!symbol->terminal) {
      int rule =
          parse_table[symbol->grammar_symbol.non_terminal][next_token->type];
      if (rule == NO_RULE) {
        syntax_error("Expression wrong format");
      }

      apply_production(stack, rule, param_list);
    } else {
      syntax_error("Expression wrong format");
    }
  }

  // E size of this i: items added here (arguments, once they are written to
  // output) + 1 for the call / variable / literal item added in E -> i
  *subexpr_size = (output->token_cnt - start_cnt) + 1;

  stack_destroy(stack);
  return param_list;
}

// ---- reductions (semantic checks + postfix output + new E) ----

static void reduction_push_new_e_increment_token_cnt_helper(postfix_t *output, stack_t *stack, grammar_symbol_t *left_e, grammar_symbol_t *right_e) {
  val_type_t res_type = output->tokens[output->token_cnt].type;
  output->expr_type = res_type;
  output_increment_cnt_realloc_tokens(output);

  grammar_symbol_t *tmp = stack_pop(stack);
  if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
    syntax_error("Expression wrong format");
  }
  push_e(stack, res_type, left_e->subexpr_size + right_e->subexpr_size + 1);
}

static void binary_reduction_to_output(postfix_t *output, stack_t *stack, grammar_symbol_t *left_e, grammar_symbol_t *op, grammar_symbol_t *right_e) {
  bool op_known = true;
  // assume non UNKNOWN side by borrowing known side's type
  if (left_e->subexpr_type == UNKNOWN || right_e->subexpr_type == UNKNOWN) {
    op_known = false;
    if (left_e->subexpr_type != UNKNOWN) {
      right_e->subexpr_type = left_e->subexpr_type;
    } else if (right_e->subexpr_type != UNKNOWN) {
      left_e->subexpr_type = right_e->subexpr_type;
    }
  }

  // TODO: if both are UNKNOWN

  // add op if both sides compatible
  if (int_or_double(left_e->subexpr_type) && int_or_double(right_e->subexpr_type)) {
    output->tokens[output->token_cnt].token = op->token;

    if (left_e->subexpr_type == VAL_INT && right_e->subexpr_type == VAL_DOUBLE) {
      // Int: E op Double: E left position calculation
      output->tokens[output->token_cnt - right_e->subexpr_size - 1].impl_int_conversion = true;
    } else if (left_e->subexpr_type == VAL_DOUBLE && right_e->subexpr_type == VAL_INT) {
      // Double: E op Int: E right position -> just pushed, so at the end
      output->tokens[output->token_cnt - 1].impl_int_conversion = true;
    }
    output->tokens[output->token_cnt].impl_int_conversion = false; // never on the operator

    bool mixed = types_neq(left_e->subexpr_type, right_e->subexpr_type);
    if (op_known) {
      output->tokens[output->token_cnt].type = mixed ? VAL_DOUBLE : left_e->subexpr_type;
    } else {
      output->tokens[output->token_cnt].type = UNKNOWN;
    }

  } else if (left_e->subexpr_type == right_e->subexpr_type) {
    if (left_e->subexpr_type == VAL_STRING) {
      if (op->grammar_symbol.token_kw == TYPE_MINUS || op->grammar_symbol.token_kw == TYPE_DIV || op->grammar_symbol.token_kw == TYPE_MUL) {
        fprintf(stderr, "Expression wrong operator");
        exit(SEM_ERR_COMP);
      }
    }

    if (left_e->subexpr_type == VAL_UNIT || left_e->subexpr_type == VAL_BOOLEAN) {
      fprintf(stderr, "Cant do UNIT op UNIT\n");
      exit(SEM_ERR_COMP);
    }

    output->tokens[output->token_cnt].token = op->token;
    output->tokens[output->token_cnt].impl_int_conversion = false;
    if (op_known) {
      output->tokens[output->token_cnt].type = left_e->subexpr_type;
    } else {
      output->tokens[output->token_cnt].type = UNKNOWN;
    }
    } else {
    fprintf(stderr, "Not compatible types at reduction\n");
    exit(SEM_ERR_COMP);
  }

  reduction_push_new_e_increment_token_cnt_helper(output, stack, left_e, right_e);
}

static void uminus_reduction_to_output(postfix_t *output, stack_t *stack, grammar_symbol_t *left_uminus, grammar_symbol_t *right_e) {
  if (right_e->subexpr_type == VAL_STRING || right_e->subexpr_type == VAL_UNIT || right_e->subexpr_type == VAL_BOOLEAN) {
    fprintf(stderr, "Expression wrong operator");
    exit(SEM_ERR_COMP);
  }
  symtable_token_t *output_write = &output->tokens[output->token_cnt];
  output_write->token = left_uminus->token;
  output_write->identifier_type = LITERAL;
  output_write->type = right_e->subexpr_type;
  output_write->uminus = true;

  output_increment_cnt_realloc_tokens(output);
  push_e(stack, right_e->subexpr_type, right_e->subexpr_size + 1); // < UMINUS E -> E, operand items + -u
}

static void arith_logical_binary_reduction_to_output(postfix_t *output, stack_t *stack, grammar_symbol_t *left_e, grammar_symbol_t *op, grammar_symbol_t *right_e) {
  symtable_token_t *output_token = &output->tokens[output->token_cnt];

  // E = E | E != E
  if (op->token.type == TYPE_EQ || op->token.type == TYPE_NEQ) {
    if (!is_eq_comparable(left_e, right_e)) {
      fprintf(stderr, "Expressions not comparable\n");
      exit(SEM_ERR_COMP);
    }
  } else { // <, >, <=, >=
    if (!is_ineq_comparable(left_e, right_e)) {
      fprintf(stderr, "Expressions not comparable\n");
      exit(SEM_ERR_COMP);
    }
  }

  // write token info
  output_token->token = op->token;
  output_token->identifier_type = LITERAL;
  output_token->type = VAL_BOOLEAN;

  // implicit INT conversion
  if (left_e->subexpr_type == VAL_INT && right_e->subexpr_type == VAL_DOUBLE) {
    output->tokens[output->token_cnt - right_e->subexpr_size - 1].impl_int_conversion = true;
  } else if (left_e->subexpr_type == VAL_DOUBLE && right_e->subexpr_type == VAL_INT) {
    output->tokens[output->token_cnt - 1].impl_int_conversion = true;
  }

  reduction_push_new_e_increment_token_cnt_helper(output, stack, left_e, right_e);
}

static void logical_not_reduction_to_output(postfix_t *output, grammar_symbol_t *left_not, grammar_symbol_t *right_e) {
  symtable_token_t *output_token = &output->tokens[output->token_cnt];
  // semantic check
  if (right_e->subexpr_type != VAL_BOOLEAN) {
    if (right_e->subexpr_type == UNKNOWN) {
      output_token->identifier_type = LITERAL;
      output_token->impl_int_conversion = false;
      output_token->token = left_not->token;
      output_token->type = VAL_BOOLEAN;
      output_token->uminus = false;

      output->expr_type = VAL_BOOLEAN;
      output_increment_cnt_realloc_tokens(output);
      return;
    }
    fprintf(stderr, "Expression wrong format\n");
    exit(SEM_ERR_COMP);
  }

  // set !
  output_token->identifier_type = LITERAL;
  output_token->token = left_not->token;
  output_token->type = VAL_BOOLEAN;

  output_increment_cnt_realloc_tokens(output);
}

static void logical_binary_reduction_to_output(postfix_t *output, grammar_symbol_t *left_e, grammar_symbol_t *op, grammar_symbol_t *right_e) {
  symtable_token_t *output_token = &output->tokens[output->token_cnt];

  if (
    (left_e->subexpr_type == UNKNOWN && right_e->subexpr_type == VAL_BOOLEAN) ||
    (left_e->subexpr_type == VAL_BOOLEAN && right_e->subexpr_type == UNKNOWN) ||
    (left_e->subexpr_type == UNKNOWN && right_e->subexpr_type == UNKNOWN)
  ) {
    output_token->identifier_type = LITERAL;
    output_token->impl_int_conversion = false;
    output_token->token = op->token;
    output_token->type = VAL_BOOLEAN;
    output_token->uminus = false;

    output->expr_type = VAL_BOOLEAN;
    output_increment_cnt_realloc_tokens(output);

    return;
  }

  if (!(left_e->subexpr_type == VAL_BOOLEAN && right_e->subexpr_type == VAL_BOOLEAN)) {
    fprintf(stderr, "Subexpression not boolean with use of logical AND/OR\n");
    exit(SEM_ERR_COMP);
  }

  // set output token
  output_token->identifier_type = LITERAL;
  output_token->token = op->token;
  output_token->type = VAL_BOOLEAN;

  output_increment_cnt_realloc_tokens(output);
}

static bool valmem_member(const char* identifier) {
  if (
    strcmp(identifier, "toString") == 0 ||
    strcmp(identifier, "toInt") == 0 ||
    strcmp(identifier, "floor") == 0 ||
    strcmp(identifier, "length") == 0
  ) {
    return true;
  }
  return false;
}

static val_type_t dot_id_reduction_to_output(postfix_t *output, grammar_symbol_t *left_e, grammar_symbol_t *dot_id, const char *identifier, parameters_head_t *param_list) {
  symtable_token_t *output_token = &output->tokens[output->token_cnt];

  /// compute extkw key -> possible clash with func name
  char key[128];
  ext_method_key(key, sizeof key, left_e->subexpr_type, identifier);
  sym_data_t *sd = find_global(symtable, key);
  if (sd != NULL && sd->kind == SYM_EXT_METHOD) {
    check_args(&sd->details.func, param_list, identifier, output);

    // write to output
    // arguments are already in output -> recursion of expressions
    val_type_t ext_type = sd->details.func.ret_type;

    output_token->token = dot_id->token;          // member name, e.g. "twice"
    output_token->identifier_type = EXTKW;
    set_arg_lists(output_token, param_list);
    output_token->type = ext_type;
    output_token->impl_int_conversion = false;    // an outer reduction may set it
    output_token->uminus = false;

    output_increment_cnt_realloc_tokens(output);
    output->expr_type = ext_type;

    return ext_type;
  }

  val_type_t valmem_type;
  if (valmem_member(identifier)) {
    if (param_list->braces_cnt == 0) { // in fact a valmem, no braces after
      output_token->identifier_type = VALMEM;
      output_token->token = dot_id->token;
      
      // set output val_type
      if (strcmp(identifier, "toString") == 0) {
        output_token->type = VAL_STRING;
        valmem_type = VAL_STRING;
      } else if (strcmp(identifier, "toInt") == 0) {
        if (left_e->subexpr_type != VAL_DOUBLE) {
          output_token->identifier_type = EXTKW;
          set_arg_lists(output_token, param_list);
          output_token->impl_int_conversion = false;
          output_token->token = dot_id->token;
          output_token->type = UNKNOWN;
          output_token->uminus = false;

          output->expr_type = UNKNOWN;
          output_increment_cnt_realloc_tokens(output);

          return UNKNOWN;
        }
        output_token->type = VAL_INT;
        valmem_type = VAL_INT;
      } else if (strcmp(identifier, "floor") == 0) {
        if (left_e->subexpr_type != VAL_DOUBLE) {
          output_token->identifier_type = EXTKW;
          set_arg_lists(output_token, param_list);
          output_token->impl_int_conversion = false;
          output_token->token = dot_id->token;
          output_token->type = UNKNOWN;
          output_token->uminus = false;

          output->expr_type = UNKNOWN;
          output_increment_cnt_realloc_tokens(output);

          return UNKNOWN;
        }
        output_token->type = VAL_DOUBLE;
        valmem_type = VAL_DOUBLE;
      } else { // .length
        if (left_e->subexpr_type != VAL_STRING) {
          output_token->identifier_type = EXTKW;
          set_arg_lists(output_token, param_list);
          output_token->impl_int_conversion = false;
          output_token->token = dot_id->token;
          output_token->type = UNKNOWN;
          output_token->uminus = false;

          output->expr_type = UNKNOWN;
          output_increment_cnt_realloc_tokens(output);

          return UNKNOWN;
        }

        output_token->type = VAL_INT;
        valmem_type = VAL_INT;
      }
      output_increment_cnt_realloc_tokens(output);
      output->expr_type = valmem_type;
      return valmem_type;
    }
  }

  // neither an extension method nor a built-in member
  output_token->token = dot_id->token;
  output_token->identifier_type = EXTKW;
  set_arg_lists(output_token, param_list);
  output_token->type = UNKNOWN;
  output_token->impl_int_conversion = false;
  output_token->uminus = false;

  output->expr_type = UNKNOWN;
  valmem_type = UNKNOWN;

  output_increment_cnt_realloc_tokens(output);
  
  return UNKNOWN;
}


static void parens_pop_and_push_helper(stack_t *stack) {
  grammar_symbol_t *tmp = stack_pop(stack); // pop

  // ( E ) // tmp == E
  if (!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_E) {
    val_type_t inner_type = tmp->subexpr_type; // (E) has the type of E
    size_t inner_size = tmp->subexpr_size;     // ... and the size of E (parens are not output)
    tmp = stack_pop(stack);
    // tmp != (
    if (!(tmp->terminal && tmp->grammar_symbol.token_kw == TYPE_LPAREN)) {
      syntax_error("Expression wrong format");
    }
    tmp = stack_pop(stack);
    // tmp != '<'
    if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
      syntax_error("Expression wrong format");
    } // we cleared "<(E)>", now push E
    push_e(stack, inner_type, inner_size);

    // () Unit // tmp == (
  } else if (tmp->terminal &&
             (int)tmp->grammar_symbol.token_kw == TYPE_LPAREN) {
    tmp = stack_pop(stack);
    // tmp != '<'
    if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
      syntax_error("Expression wrong format");
    } // we cleared "<()>"
    push_e(stack, VAL_UNIT, 1); // one Unit item
  }
}

// ---- precedence parser ----

static void init_precedence_table() {
  // i
  precedence_table[EXTRA_I][EXTRA_DOT_ID] = '>';
  precedence_table[EXTRA_I][TYPE_RPAREN] = '>';
  precedence_table[EXTRA_I][TYPE_PLUS] = '>';
  precedence_table[EXTRA_I][TYPE_MINUS] = '>';
  precedence_table[EXTRA_I][TYPE_MUL] = '>';
  precedence_table[EXTRA_I][TYPE_DIV] = '>';
  precedence_table[EXTRA_I][TYPE_OR] = '>';
  precedence_table[EXTRA_I][TYPE_AND] = '>';
  precedence_table[EXTRA_I][TYPE_LT] = '>';
  precedence_table[EXTRA_I][TYPE_LEQ] = '>';
  precedence_table[EXTRA_I][TYPE_GT] = '>';
  precedence_table[EXTRA_I][TYPE_GEQ] = '>';
  precedence_table[EXTRA_I][TYPE_EQ] = '>';
  precedence_table[EXTRA_I][TYPE_NEQ] = '>';
  precedence_table[EXTRA_I][TYPE_NOT] = '>';
  precedence_table[EXTRA_I][EXTRA_DOLLAR] = '>';

  // .ID
  precedence_table[EXTRA_DOT_ID][EXTRA_DOT_ID] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_RPAREN] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_PLUS] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_MINUS] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_MUL] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_DIV] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_OR] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_AND] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_LT] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_LEQ] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_GT] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_GEQ] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_EQ] = '>';
  precedence_table[EXTRA_DOT_ID][TYPE_NEQ] = '>';
  precedence_table[EXTRA_DOT_ID][EXTRA_DOLLAR] = '>';

  // (
  precedence_table[TYPE_LPAREN][EXTRA_I] = '<';
  precedence_table[TYPE_LPAREN][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_LPAREN][TYPE_LPAREN] = '<';
  precedence_table[TYPE_LPAREN][TYPE_RPAREN] = '=';
  precedence_table[TYPE_LPAREN][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_LPAREN][TYPE_PLUS] = '<';
  precedence_table[TYPE_LPAREN][TYPE_MINUS] = '<';
  precedence_table[TYPE_LPAREN][TYPE_MUL] = '<';
  precedence_table[TYPE_LPAREN][TYPE_DIV] = '<';
  precedence_table[TYPE_LPAREN][TYPE_OR] = '<';
  precedence_table[TYPE_LPAREN][TYPE_AND] = '<';
  precedence_table[TYPE_LPAREN][TYPE_LT] = '<';
  precedence_table[TYPE_LPAREN][TYPE_LEQ] = '<';
  precedence_table[TYPE_LPAREN][TYPE_GT] = '<';
  precedence_table[TYPE_LPAREN][TYPE_GEQ] = '<';
  precedence_table[TYPE_LPAREN][TYPE_EQ] = '<';
  precedence_table[TYPE_LPAREN][TYPE_NEQ] = '<';
  precedence_table[TYPE_LPAREN][TYPE_NOT] = '<';

  // )
  precedence_table[TYPE_RPAREN][EXTRA_DOT_ID] = '>';
  precedence_table[TYPE_RPAREN][TYPE_RPAREN] = '>';
  precedence_table[TYPE_RPAREN][TYPE_PLUS] = '>';
  precedence_table[TYPE_RPAREN][TYPE_MINUS] = '>';
  precedence_table[TYPE_RPAREN][TYPE_MUL] = '>';
  precedence_table[TYPE_RPAREN][TYPE_DIV] = '>';
  precedence_table[TYPE_RPAREN][TYPE_OR] = '>';
  precedence_table[TYPE_RPAREN][TYPE_AND] = '>';
  precedence_table[TYPE_RPAREN][TYPE_LT] = '>';
  precedence_table[TYPE_RPAREN][TYPE_LEQ] = '>';
  precedence_table[TYPE_RPAREN][TYPE_GT] = '>';
  precedence_table[TYPE_RPAREN][TYPE_GEQ] = '>';
  precedence_table[TYPE_RPAREN][TYPE_EQ] = '>';
  precedence_table[TYPE_RPAREN][TYPE_NEQ] = '>';
  precedence_table[TYPE_RPAREN][EXTRA_DOLLAR] = '>';

  // u-
  precedence_table[EXTRA_UMINUS][EXTRA_I] = '<';
  precedence_table[EXTRA_UMINUS][EXTRA_DOT_ID] = '<';
  precedence_table[EXTRA_UMINUS][TYPE_LPAREN] = '<';
  precedence_table[EXTRA_UMINUS][TYPE_RPAREN] = '>';
  precedence_table[EXTRA_UMINUS][EXTRA_UMINUS] = '<';
  precedence_table[EXTRA_UMINUS][TYPE_PLUS] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_MINUS] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_MUL] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_DIV] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_OR] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_AND] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_LT] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_LEQ] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_GT] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_GEQ] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_EQ] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_NEQ] = '>';
  precedence_table[EXTRA_UMINUS][TYPE_NOT] = '<';
  precedence_table[EXTRA_UMINUS][EXTRA_DOLLAR] = '>';

  // +
  precedence_table[TYPE_PLUS][EXTRA_I] = '<';
  precedence_table[TYPE_PLUS][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_PLUS][TYPE_LPAREN] = '<';
  precedence_table[TYPE_PLUS][TYPE_RPAREN] = '>';
  precedence_table[TYPE_PLUS][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_PLUS][TYPE_PLUS] = '>';
  precedence_table[TYPE_PLUS][TYPE_MINUS] = '>';
  precedence_table[TYPE_PLUS][TYPE_MUL] = '<';
  precedence_table[TYPE_PLUS][TYPE_DIV] = '<';
  precedence_table[TYPE_PLUS][TYPE_OR] = '>';
  precedence_table[TYPE_PLUS][TYPE_AND] = '>';
  precedence_table[TYPE_PLUS][TYPE_LT] = '>';
  precedence_table[TYPE_PLUS][TYPE_LEQ] = '>';
  precedence_table[TYPE_PLUS][TYPE_GT] = '>';
  precedence_table[TYPE_PLUS][TYPE_GEQ] = '>';
  precedence_table[TYPE_PLUS][TYPE_EQ] = '>';
  precedence_table[TYPE_PLUS][TYPE_NEQ] = '>';
  precedence_table[TYPE_PLUS][TYPE_NOT] = '<';
  precedence_table[TYPE_PLUS][EXTRA_DOLLAR] = '>';

  // -
  precedence_table[TYPE_MINUS][EXTRA_I] = '<';
  precedence_table[TYPE_MINUS][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_MINUS][TYPE_LPAREN] = '<';
  precedence_table[TYPE_MINUS][TYPE_RPAREN] = '>';
  precedence_table[TYPE_MINUS][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_MINUS][TYPE_PLUS] = '>';
  precedence_table[TYPE_MINUS][TYPE_MINUS] = '>';
  precedence_table[TYPE_MINUS][TYPE_MUL] = '<';
  precedence_table[TYPE_MINUS][TYPE_DIV] = '<';
  precedence_table[TYPE_MINUS][TYPE_OR] = '>';
  precedence_table[TYPE_MINUS][TYPE_AND] = '>';
  precedence_table[TYPE_MINUS][TYPE_LT] = '>';
  precedence_table[TYPE_MINUS][TYPE_LEQ] = '>';
  precedence_table[TYPE_MINUS][TYPE_GT] = '>';
  precedence_table[TYPE_MINUS][TYPE_GEQ] = '>';
  precedence_table[TYPE_MINUS][TYPE_EQ] = '>';
  precedence_table[TYPE_MINUS][TYPE_NEQ] = '>';
  precedence_table[TYPE_MINUS][TYPE_NOT] = '<';
  precedence_table[TYPE_MINUS][EXTRA_DOLLAR] = '>';

  // *
  precedence_table[TYPE_MUL][EXTRA_I] = '<';
  precedence_table[TYPE_MUL][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_MUL][TYPE_LPAREN] = '<';
  precedence_table[TYPE_MUL][TYPE_RPAREN] = '>';
  precedence_table[TYPE_MUL][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_MUL][TYPE_PLUS] = '>';
  precedence_table[TYPE_MUL][TYPE_MINUS] = '>';
  precedence_table[TYPE_MUL][TYPE_MUL] = '>';
  precedence_table[TYPE_MUL][TYPE_DIV] = '>';
  precedence_table[TYPE_MUL][TYPE_OR] = '>';
  precedence_table[TYPE_MUL][TYPE_AND] = '>';
  precedence_table[TYPE_MUL][TYPE_LT] = '>';
  precedence_table[TYPE_MUL][TYPE_LEQ] = '>';
  precedence_table[TYPE_MUL][TYPE_GT] = '>';
  precedence_table[TYPE_MUL][TYPE_GEQ] = '>';
  precedence_table[TYPE_MUL][TYPE_EQ] = '>';
  precedence_table[TYPE_MUL][TYPE_NEQ] = '>';
  precedence_table[TYPE_MUL][TYPE_NOT] = '<';
  precedence_table[TYPE_MUL][EXTRA_DOLLAR] = '>';

  // /
  precedence_table[TYPE_DIV][EXTRA_I] = '<';
  precedence_table[TYPE_DIV][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_DIV][TYPE_LPAREN] = '<';
  precedence_table[TYPE_DIV][TYPE_RPAREN] = '>';
  precedence_table[TYPE_DIV][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_DIV][TYPE_PLUS] = '>';
  precedence_table[TYPE_DIV][TYPE_MINUS] = '>';
  precedence_table[TYPE_DIV][TYPE_MUL] = '>';
  precedence_table[TYPE_DIV][TYPE_DIV] = '>';
  precedence_table[TYPE_DIV][TYPE_OR] = '>';
  precedence_table[TYPE_DIV][TYPE_AND] = '>';
  precedence_table[TYPE_DIV][TYPE_LT] = '>';
  precedence_table[TYPE_DIV][TYPE_LEQ] = '>';
  precedence_table[TYPE_DIV][TYPE_GT] = '>';
  precedence_table[TYPE_DIV][TYPE_GEQ] = '>';
  precedence_table[TYPE_DIV][TYPE_EQ] = '>';
  precedence_table[TYPE_DIV][TYPE_NEQ] = '>';
  precedence_table[TYPE_DIV][TYPE_NOT] = '<';
  precedence_table[TYPE_DIV][EXTRA_DOLLAR] = '>';

  // ||
  precedence_table[TYPE_OR][EXTRA_I] = '<';
  precedence_table[TYPE_OR][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_OR][TYPE_LPAREN] = '<';
  precedence_table[TYPE_OR][TYPE_RPAREN] = '>';
  precedence_table[TYPE_OR][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_OR][TYPE_PLUS] = '<';
  precedence_table[TYPE_OR][TYPE_MINUS] = '<';
  precedence_table[TYPE_OR][TYPE_MUL] = '<';
  precedence_table[TYPE_OR][TYPE_DIV] = '<';
  precedence_table[TYPE_OR][TYPE_OR] = '>';
  precedence_table[TYPE_OR][TYPE_AND] = '<';
  precedence_table[TYPE_OR][TYPE_LT] = '<';
  precedence_table[TYPE_OR][TYPE_LEQ] = '<';
  precedence_table[TYPE_OR][TYPE_GT] = '<';
  precedence_table[TYPE_OR][TYPE_GEQ] = '<';
  precedence_table[TYPE_OR][TYPE_EQ] = '<';
  precedence_table[TYPE_OR][TYPE_NEQ] = '<';
  precedence_table[TYPE_OR][TYPE_NOT] = '<';
  precedence_table[TYPE_OR][EXTRA_DOLLAR] = '>';

  // &&
  precedence_table[TYPE_AND][EXTRA_I] = '<';
  precedence_table[TYPE_AND][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_AND][TYPE_LPAREN] = '<';
  precedence_table[TYPE_AND][TYPE_RPAREN] = '>';
  precedence_table[TYPE_AND][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_AND][TYPE_PLUS] = '<';
  precedence_table[TYPE_AND][TYPE_MINUS] = '<';
  precedence_table[TYPE_AND][TYPE_MUL] = '<';
  precedence_table[TYPE_AND][TYPE_DIV] = '<';
  precedence_table[TYPE_AND][TYPE_OR] = '>';
  precedence_table[TYPE_AND][TYPE_AND] = '>';
  precedence_table[TYPE_AND][TYPE_LT] = '<';
  precedence_table[TYPE_AND][TYPE_LEQ] = '<';
  precedence_table[TYPE_AND][TYPE_GT] = '<';
  precedence_table[TYPE_AND][TYPE_GEQ] = '<';
  precedence_table[TYPE_AND][TYPE_EQ] = '<';
  precedence_table[TYPE_AND][TYPE_NEQ] = '<';
  precedence_table[TYPE_AND][TYPE_NOT] = '<';
  precedence_table[TYPE_AND][EXTRA_DOLLAR] = '>';

  // <
  precedence_table[TYPE_LT][EXTRA_I] = '<';
  precedence_table[TYPE_LT][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_LT][TYPE_LPAREN] = '<';
  precedence_table[TYPE_LT][TYPE_RPAREN] = '>';
  precedence_table[TYPE_LT][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_LT][TYPE_PLUS] = '<';
  precedence_table[TYPE_LT][TYPE_MINUS] = '<';
  precedence_table[TYPE_LT][TYPE_MUL] = '<';
  precedence_table[TYPE_LT][TYPE_DIV] = '<';
  precedence_table[TYPE_LT][TYPE_OR] = '>';
  precedence_table[TYPE_LT][TYPE_AND] = '>';
  precedence_table[TYPE_LT][TYPE_EQ] = '>';
  precedence_table[TYPE_LT][TYPE_NEQ] = '>';
  precedence_table[TYPE_LT][TYPE_NOT] = '<';
  precedence_table[TYPE_LT][EXTRA_DOLLAR] = '>';

  // <=
  precedence_table[TYPE_LEQ][EXTRA_I] = '<';
  precedence_table[TYPE_LEQ][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_LEQ][TYPE_LPAREN] = '<';
  precedence_table[TYPE_LEQ][TYPE_RPAREN] = '>';
  precedence_table[TYPE_LEQ][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_LEQ][TYPE_PLUS] = '<';
  precedence_table[TYPE_LEQ][TYPE_MINUS] = '<';
  precedence_table[TYPE_LEQ][TYPE_MUL] = '<';
  precedence_table[TYPE_LEQ][TYPE_DIV] = '<';
  precedence_table[TYPE_LEQ][TYPE_OR] = '>';
  precedence_table[TYPE_LEQ][TYPE_AND] = '>';
  precedence_table[TYPE_LEQ][TYPE_EQ] = '>';
  precedence_table[TYPE_LEQ][TYPE_NEQ] = '>';
  precedence_table[TYPE_LEQ][TYPE_NOT] = '<';
  precedence_table[TYPE_LEQ][EXTRA_DOLLAR] = '>';

  // >
  precedence_table[TYPE_GT][EXTRA_I] = '<';
  precedence_table[TYPE_GT][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_GT][TYPE_LPAREN] = '<';
  precedence_table[TYPE_GT][TYPE_RPAREN] = '>';
  precedence_table[TYPE_GT][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_GT][TYPE_PLUS] = '<';
  precedence_table[TYPE_GT][TYPE_MINUS] = '<';
  precedence_table[TYPE_GT][TYPE_MUL] = '<';
  precedence_table[TYPE_GT][TYPE_DIV] = '<';
  precedence_table[TYPE_GT][TYPE_OR] = '>';
  precedence_table[TYPE_GT][TYPE_AND] = '>';
  precedence_table[TYPE_GT][TYPE_EQ] = '>';
  precedence_table[TYPE_GT][TYPE_NEQ] = '>';
  precedence_table[TYPE_GT][TYPE_NOT] = '<';
  precedence_table[TYPE_GT][EXTRA_DOLLAR] = '>';

  // >=
  precedence_table[TYPE_GEQ][EXTRA_I] = '<';
  precedence_table[TYPE_GEQ][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_GEQ][TYPE_LPAREN] = '<';
  precedence_table[TYPE_GEQ][TYPE_RPAREN] = '>';
  precedence_table[TYPE_GEQ][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_GEQ][TYPE_PLUS] = '<';
  precedence_table[TYPE_GEQ][TYPE_MINUS] = '<';
  precedence_table[TYPE_GEQ][TYPE_MUL] = '<';
  precedence_table[TYPE_GEQ][TYPE_DIV] = '<';
  precedence_table[TYPE_GEQ][TYPE_OR] = '>';
  precedence_table[TYPE_GEQ][TYPE_AND] = '>';
  precedence_table[TYPE_GEQ][TYPE_EQ] = '>';
  precedence_table[TYPE_GEQ][TYPE_NEQ] = '>';
  precedence_table[TYPE_GEQ][TYPE_NOT] = '<';
  precedence_table[TYPE_GEQ][EXTRA_DOLLAR] = '>';

  // eq
  precedence_table[TYPE_EQ][EXTRA_I] = '<';
  precedence_table[TYPE_EQ][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_EQ][TYPE_LPAREN] = '<';
  precedence_table[TYPE_EQ][TYPE_RPAREN] = '>';
  precedence_table[TYPE_EQ][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_EQ][TYPE_PLUS] = '<';
  precedence_table[TYPE_EQ][TYPE_MINUS] = '<';
  precedence_table[TYPE_EQ][TYPE_MUL] = '<';
  precedence_table[TYPE_EQ][TYPE_DIV] = '<';
  precedence_table[TYPE_EQ][TYPE_OR] = '>';
  precedence_table[TYPE_EQ][TYPE_AND] = '>';
  precedence_table[TYPE_EQ][TYPE_LT] = '<';
  precedence_table[TYPE_EQ][TYPE_LEQ] = '<';
  precedence_table[TYPE_EQ][TYPE_GT] = '<';
  precedence_table[TYPE_EQ][TYPE_GEQ] = '<';
  precedence_table[TYPE_EQ][TYPE_NOT] = '<';
  precedence_table[TYPE_EQ][EXTRA_DOLLAR] = '>';

  // !=
  precedence_table[TYPE_NEQ][EXTRA_I] = '<';
  precedence_table[TYPE_NEQ][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_NEQ][TYPE_LPAREN] = '<';
  precedence_table[TYPE_NEQ][TYPE_RPAREN] = '>';
  precedence_table[TYPE_NEQ][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_NEQ][TYPE_PLUS] = '<';
  precedence_table[TYPE_NEQ][TYPE_MINUS] = '<';
  precedence_table[TYPE_NEQ][TYPE_MUL] = '<';
  precedence_table[TYPE_NEQ][TYPE_DIV] = '<';
  precedence_table[TYPE_NEQ][TYPE_OR] = '>';
  precedence_table[TYPE_NEQ][TYPE_AND] = '>';
  precedence_table[TYPE_NEQ][TYPE_LT] = '<';
  precedence_table[TYPE_NEQ][TYPE_LEQ] = '<';
  precedence_table[TYPE_NEQ][TYPE_GT] = '<';
  precedence_table[TYPE_NEQ][TYPE_GEQ] = '<';
  precedence_table[TYPE_NEQ][TYPE_NOT] = '<';
  precedence_table[TYPE_NEQ][EXTRA_DOLLAR] = '>';

  // !
  precedence_table[TYPE_NOT][EXTRA_I] = '<';
  precedence_table[TYPE_NOT][EXTRA_DOT_ID] = '<';
  precedence_table[TYPE_NOT][TYPE_LPAREN] = '<';
  precedence_table[TYPE_NOT][TYPE_RPAREN] = '>';
  precedence_table[TYPE_NOT][EXTRA_UMINUS] = '<';
  precedence_table[TYPE_NOT][TYPE_PLUS] = '>';
  precedence_table[TYPE_NOT][TYPE_MINUS] = '>';
  precedence_table[TYPE_NOT][TYPE_MUL] = '>';
  precedence_table[TYPE_NOT][TYPE_DIV] = '>';
  precedence_table[TYPE_NOT][TYPE_OR] = '>';
  precedence_table[TYPE_NOT][TYPE_AND] = '>';
  precedence_table[TYPE_NOT][TYPE_LT] = '>';
  precedence_table[TYPE_NOT][TYPE_LEQ] = '>';
  precedence_table[TYPE_NOT][TYPE_GT] = '>';
  precedence_table[TYPE_NOT][TYPE_GEQ] = '>';
  precedence_table[TYPE_NOT][TYPE_EQ] = '>';
  precedence_table[TYPE_NOT][TYPE_NEQ] = '>';
  precedence_table[TYPE_NOT][TYPE_NOT] = '<';
  precedence_table[TYPE_NOT][EXTRA_DOLLAR] = '>';

  // $
  precedence_table[EXTRA_DOLLAR][EXTRA_I] = '<';
  precedence_table[EXTRA_DOLLAR][EXTRA_DOT_ID] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_LPAREN] = '<';
  precedence_table[EXTRA_DOLLAR][EXTRA_UMINUS] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_PLUS] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_MINUS] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_MUL] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_DIV] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_OR] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_AND] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_LT] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_LEQ] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_GT] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_GEQ] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_EQ] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_NEQ] = '<';
  precedence_table[EXTRA_DOLLAR][TYPE_NOT] = '<';
}

// TODO: {to, until, by} can be ID if not in for loop
static int remap_next_token(grammar_symbol_t *prev_symbol,
                            token_t *next_token) {
  if (next_token->type == TYPE_IDENTIFIER) {
    char *id_string = next_token->att.string;
    if (strcmp(id_string, "to") == 0 || strcmp(id_string, "until") == 0 ||
        strcmp(id_string, "by") == 0) {
      return (int)EXTRA_DOLLAR;
    } else {
      return (int)EXTRA_I;
    }
  }

  switch (next_token->type) {
  case TYPE_INT:
  case TYPE_STRING:
  case TYPE_DOUBLE:
  case KEYWORD_TRUE:
  case KEYWORD_FALSE:
    return (int)EXTRA_I;
  case TYPE_LF:
  case TYPE_EOF:
  case TYPE_SEMICOLON:
  case TYPE_DEDENT:
  case KEYWORD_DO:
  case KEYWORD_THEN:
  case KEYWORD_ELSE:
  case TYPE_SEPERATOR: // foo(foo()','foo())
    return (int)EXTRA_DOLLAR;
  case TYPE_MINUS:
    if (prev_symbol->terminal &&
        (prev_symbol->grammar_symbol.token_kw == TYPE_LPAREN ||
         prev_symbol->grammar_symbol.extra_token == EXTRA_DOLLAR ||
         prev_symbol->grammar_symbol.extra_token == EXTRA_UMINUS ||

         prev_symbol->grammar_symbol.token_kw == TYPE_MINUS ||
         prev_symbol->grammar_symbol.token_kw == TYPE_PLUS ||
         prev_symbol->grammar_symbol.token_kw == TYPE_MUL ||
         prev_symbol->grammar_symbol.token_kw == TYPE_DIV ||

         prev_symbol->grammar_symbol.token_kw == TYPE_OR ||
         prev_symbol->grammar_symbol.token_kw == TYPE_AND ||

         prev_symbol->grammar_symbol.token_kw == TYPE_LT ||
         prev_symbol->grammar_symbol.token_kw == TYPE_LEQ ||
         prev_symbol->grammar_symbol.token_kw == TYPE_GT ||
         prev_symbol->grammar_symbol.token_kw == TYPE_GEQ ||
         prev_symbol->grammar_symbol.token_kw == TYPE_EQ ||
         prev_symbol->grammar_symbol.token_kw == TYPE_NEQ ||
         prev_symbol->grammar_symbol.token_kw == TYPE_NOT)) {
      return (int)EXTRA_UMINUS;
    } else {
      return (int)TYPE_MINUS;
    }
  case TYPE_DOT:
    return (int)EXTRA_DOT_ID;
  default:
    return next_token->type;
  }
}

/**
 * subexpr_type, subexpr_size_add, param_list: what run_i_parser() returned for
 * the last 'i' / '.id'; used only by E -> i and E -> E .id ('i' and '.id' are
 * reduced right after they are shifted, so "the last one" is always theirs)
 */
static void apply_parsing_rule(stack_t *stack, postfix_t *output, val_type_t subexpr_type, size_t subexpr_size_add,
                               parameters_head_t *param_list) {
  grammar_symbol_t *symbol = stack_pop(stack);
  grammar_symbol_t *tmp;

  if (symbol->terminal) {
    switch ((int)symbol->grammar_symbol.token_kw) {
    case EXTRA_I: // E -> i
      // tmp == '<'
      tmp = stack_pop(stack);
      if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
        syntax_error("Expression wrong format");
      }
      if (symbol->token.type == TYPE_IDENTIFIER) { // variable / call, literal type is already known
        subexpr_type = function_semantic_check(symbol->token.att.string, param_list);
      }
      push_e(stack, subexpr_type, subexpr_size_add);

      add_token_to_output(output, symbol, param_list);
      break;
    case TYPE_RPAREN: // ( E ) | ()
      tmp = stack_get_top(stack);
      parens_pop_and_push_helper(stack);

      if (tmp->terminal && tmp->grammar_symbol.token_kw == TYPE_LPAREN) {
        add_token_to_output(output, symbol, param_list);
      }
      break;
    case EXTRA_DOT_ID: { // E -> E .id
      grammar_symbol_t *dot_id = symbol;
      grammar_symbol_t *left_e = stack_pop(stack);

      if (!(!left_e->terminal && left_e->grammar_symbol.extra_token == EXTRA_E)) {
        syntax_error("Expression wrong format");
      }

      tmp = stack_pop(stack); // '<' E .id
      if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
        syntax_error("Expression wrong format");
      }

      val_type_t valmem_type = dot_id_reduction_to_output(output, left_e, dot_id, dot_id->token.att.string, param_list);

      push_e(stack, valmem_type, left_e->subexpr_size + subexpr_size_add);
      break;
    }
    default:
      syntax_error("Expression wrong format");
    }
  } else { // !symbol->terminal
    // E -> E op E | uop E
    // if E op 'E' not on the top, error
    if (!((int)symbol->grammar_symbol.non_terminal == EXTRA_E)) {
      syntax_error("Expression wrong format");
    } else {                      // E on the top
      tmp = stack_pop(stack); // get op: E 'op' E

      if (!tmp->terminal) {
        syntax_error("Expression wrong format");
      } // we have a non-terminal E

      switch ((int)tmp->grammar_symbol.token_kw) // determine second symbol
      {
      // LOGICAL
      case TYPE_NOT: // !E
        grammar_symbol_t *left_not = tmp;
        grammar_symbol_t *right_e = symbol;

        logical_not_reduction_to_output(output, left_not, right_e);

        tmp = stack_pop(stack);
        if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
          syntax_error("Expression wrong format");
        }

        push_e(stack, VAL_BOOLEAN, symbol->subexpr_size + 1);
        break;
      // LOGICAL BINARY
      case TYPE_AND: // E && E
      case TYPE_OR: // E || E
        grammar_symbol_t *left_e = stack_pop(stack);
        grammar_symbol_t *op = tmp;
        right_e = symbol;  

        logical_binary_reduction_to_output(output, left_e, op, right_e);

        if (!(!left_e->terminal && left_e->grammar_symbol.extra_token == EXTRA_E)) {
          syntax_error("Expression wrong format");
        }

        tmp = stack_pop(stack);
        if (!(!tmp->terminal && tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
          syntax_error("Expression wrong format");
        }

        push_e(stack, VAL_BOOLEAN, left_e->subexpr_size + right_e->subexpr_size + 1);
        break;

      // ARITHMETIC LOGICAL
      case TYPE_LT: // E < E
      case TYPE_GT: // E > E
      case TYPE_LEQ: // E <= E
      case TYPE_GEQ: // E >= E
      case TYPE_EQ: // E == E
      case TYPE_NEQ: // E != E
        left_e = stack_pop(stack);
        op = tmp;
        right_e = symbol;

        if (!(!left_e->terminal && left_e->grammar_symbol.extra_token == EXTRA_E)) {
          syntax_error("Expression wrong format");
        }

        arith_logical_binary_reduction_to_output(output, stack, left_e, op, right_e);
        break;

      // ARITHMETIC
      case TYPE_MUL:
      case TYPE_DIV:
      case TYPE_PLUS:
      case TYPE_MINUS: // E - E
        left_e = stack_pop(stack);
        op = tmp;
        right_e = symbol;

        if (!(!left_e->terminal && left_e->grammar_symbol.extra_token == EXTRA_E)) {
          syntax_error("Expression wrong format");
        }

        binary_reduction_to_output(output, stack, left_e, op, right_e);
        break;
      case EXTRA_UMINUS:        // UMINUS E
        right_e = symbol;
        grammar_symbol_t *left_uminus = tmp; // pop UMINUS
        // left_uminus != UMINUS
        if (!(left_uminus->terminal &&
              left_uminus->grammar_symbol.extra_token == EXTRA_UMINUS)) {
          syntax_error("Expression wrong format");
        }

        tmp = stack_pop(stack); // pop <
        // tmp != <
        if (!(!tmp->terminal &&
              tmp->grammar_symbol.extra_token == EXTRA_LSTOP)) {
          syntax_error("Expression wrong format");
        }
        uminus_reduction_to_output(output, stack, left_uminus, right_e);
        break;
      default:
        syntax_error("Expression wrong format");
        break;
      }
    }
  }
}

static void push_precedence_symbol(stack_t *stack, int prec_symbol) {
  stack_t *tmp_stack = stack_init(STACK_INIT_CAPACITY);

  if (prec_symbol == '=') { // we don't push '<' on stack
    return;
  } else if (prec_symbol == '<') { // push '<' after last terminal
    grammar_symbol_t *cur_symbol = stack_get_top(stack);
    // push until terminal or $ on top
    while (stack_stored_cnt(stack) != 0 && !cur_symbol->terminal) {
      stack_push(tmp_stack, stack_pop(stack));
      cur_symbol = stack_get_top(stack);
    }
    push_symbol(stack, EXTRA_LSTOP, false); // push to *stack
    while (stack_stored_cnt(tmp_stack) != 0) {
      stack_push(stack, stack_pop(tmp_stack));
    }
  }
}

static int get_top_terminal_token(stack_t *stack) {
  stack_t *tmp_stack = stack_init(STACK_INIT_CAPACITY);
  int to_return = EXTRA_DOLLAR;

  while (stack_stored_cnt(stack) != 0) {
    grammar_symbol_t *gs = stack_get_top(stack);
    if (gs->terminal) {
      to_return = gs->grammar_symbol.token_kw;
      break;
    }
    stack_push(tmp_stack, stack_pop(stack));
  }
  while (stack_stored_cnt(tmp_stack) != 0) {
    stack_push(stack, stack_pop(tmp_stack));
  }

  return to_return;
}

static int parse_check(stack_t *stack) {
  if (stack_stored_cnt(stack) != 1) {
    return EXIT_FAILURE;
  }

  grammar_symbol_t *tmp = stack_pop(stack);
  if (!(!tmp->terminal && (int)tmp->grammar_symbol.non_terminal == EXTRA_E)) {
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}

// TODO: syntax_error function reformat
static int run_precedence_parser(stack_t *stack, token_t *next_token, token_t **lookahead_token, postfix_t *output) {
  grammar_symbol_t prev_symbol = {
      // used for determining UMINUS / MINUS
      .terminal = true, // UMINUS if prev_symbol == $ | ) |
      .grammar_symbol.extra_token =
          EXTRA_DOLLAR, // remap_next_token() function handles it
  };
  int precedence_symbol =
      precedence_table[get_top_terminal_token(stack)]
                      [remap_next_token(&prev_symbol, next_token)];

  
  // while Parsing Rule exists ('<' || '=' || '>')
  val_type_t subexpr_type = UNKNOWN;
  size_t subexpr_size_add = 0;          // E size of the last i (run_i_parser)
  parameters_head_t *param_list = NULL; // argument lists of the last i (run_i_parser)
  while (precedence_symbol != 0) {
    if (precedence_symbol == '<' || precedence_symbol == '=') {
      push_precedence_symbol(stack, precedence_symbol);
      push_symbol_stack_and_token(stack, remap_next_token(&prev_symbol, next_token), true, next_token);

      // next token == foo() || id &&
      // next token != "to" | "until" | "by"
      if (remap_next_token(&prev_symbol, next_token) == EXTRA_I) {
        free_all(param_list); // previous i is already reduced
        param_list = run_i_parser(next_token, lookahead_token, output, &subexpr_type, &subexpr_size_add); // LL parsing for id

        prev_symbol.terminal = true; // save prev_symbol after run_i_parser()
        prev_symbol.grammar_symbol.extra_token = EXTRA_I;
      } else if (remap_next_token(&prev_symbol, next_token) == EXTRA_DOT_ID) {
        int rc;
        if ((rc = get_next_token_lookahead(next_token, lookahead_token)) != EXIT_SUCCESS) {
          exit(rc);
        } // next token loaded, check if it is ID
        if (next_token->type != TYPE_IDENTIFIER) {
          syntax_error("Expression wrong format");
        } // it is ID, we can call i_parser normally
        // keep the member name for E -> E .id (the pushed token is the '.')
        ((grammar_symbol_t *)stack_get_top(stack))->token = *next_token;
        free_all(param_list); // previous i is already reduced
        param_list = run_i_parser(next_token, lookahead_token, output, &subexpr_type, &subexpr_size_add);

        prev_symbol.terminal = true;
        prev_symbol.grammar_symbol.extra_token = EXTRA_DOT_ID;
      } else {                       // get next token without LL parsing for id
        prev_symbol.terminal = true; // save prev_symbol before get_next_token_lookahead()
        prev_symbol.grammar_symbol.token_kw =
            remap_next_token(&prev_symbol, next_token);

        int rc = get_next_token_lookahead(next_token, lookahead_token);
        if (rc != EXIT_SUCCESS) {
          if (rc == SYNTAX_ERR) {
            syntax_error("Expression wrong format");
          }
          exit(rc);
        }
      }
    } else { // '>'
      apply_parsing_rule(stack, output, subexpr_type, subexpr_size_add, param_list);

      prev_symbol.terminal = false; // prev_symbol must be E - reduction
      prev_symbol.grammar_symbol.extra_token = EXTRA_E;
    }

    precedence_symbol =
        precedence_table[get_top_terminal_token(stack)]
                        [remap_next_token(&prev_symbol, next_token)];
  }
  free_all(param_list);

  int rc = parse_check(stack);
  if (rc != EXIT_SUCCESS) {
    syntax_error("Expression wrong format");
  }
  return rc;
}

// ---- public API ----

int parse_expression(token_t *next_token, token_t *lookahead_token, postfix_t *output) {
  init_parse_table();
  init_precedence_table();
  stack_t *stack = stack_init(STACK_INIT_CAPACITY);

  postfix_t *tokens_postfix = init_postfix_tokens(INIT_POSTFIX_TOKEN_COUNT);

  int rc = run_precedence_parser(stack, next_token, &lookahead_token, tokens_postfix);

  add_tokens_to_output(tokens_postfix, output);

  free(tokens_postfix);

  return rc;
}

void postfix_destroy(postfix_t *pf) {
  if (pf == NULL) {
    return;
  }
  for (size_t i = 0; i < pf->token_cnt; i++) {
    free(pf->tokens[i].brace_sizes);
  }
  free(pf->tokens);
  pf->tokens = NULL;
  pf->token_cnt = 0;
  pf->token_cap = 0;
}

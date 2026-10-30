#include "../global_utils/safe_alloc_utils.h"
#include "../stack/include/stack.h"
#include "expression_p.h"
#include "parser_p.h"

static int parse_table[NON_TERMINAL_CNT][TERMINAL_CNT];

// these are global, because one expression uses
static stack_t *stack;
// caller's lookahead token, set by parse_expression(_after_id)
static token_t *token;

static bool symbol_eq(grammar_symbol_t s1, grammar_symbol_t s2) {
  if (s1.terminal && s2.terminal) {
    if (s1.grammar_symbol.token_kw == s2.grammar_symbol.token_kw) {
      return true;
    }
  }

  if (!s1.terminal && !s2.terminal) {
    if (s1.grammar_symbol.non_terminal == s2.grammar_symbol.non_terminal) {
      return true;
    }
  }

  return false;
}

static int match_grammar_symbol(grammar_symbol_t match_symbol) {
  grammar_symbol_t *stack_symbol = stack_pop(stack);
  if (stack_symbol == NULL) {
    exit(SYNTAX_ERR);
  }

  if (symbol_eq(match_symbol, *stack_symbol)) {
    free(stack_symbol);

    // todo: don't exit right away, write out every error
    if (get_next_token(token) != EXIT_SUCCESS) {
      exit(SCANNER_ERR);
    };

    grammar_symbol_t to_push = {.grammar_symbol.token_kw = token->type,
                                .terminal = false};
    stack_push(stack, allocate_grammar_symbol(to_push));

    return EXIT_SUCCESS;
  }
  exit(SYNTAX_ERR);
}

bool is_terminal(grammar_symbol_t grammar_symbol) {
  return grammar_symbol.terminal;
}

static grammar_symbol_t *allocate_grammar_symbol(grammar_symbol_t gs) {
  grammar_symbol_t *gs_ptr;
  SAFE_MALLOC(gs_ptr, sizeof(grammar_symbol_t));
  *gs_ptr = gs;

  return gs_ptr;
}

/**
 * Parsing rules:
 * multiple_rel_exprs       -> rel_expr multiple_rel_exprs_tail
 * multiple_rel_exprs_tail  -> log_ops rel_expr multiple_rel_exprs_tail | eps
 * rel_expr                 -> expr rel_expr_tail
 * rel_expr_tail            -> rel_ops expr | eps
 *
 * log_ops                  -> TYPE_AND | TYPE_OR
 * rel_ops                  -> TYPE_AND | TYPE_LEQ | TYPE_GT | TYPE_GEQ |
 * TYPE_EQ | TYPE_NEQ
 *
 * expr                     -> term term_tail
 * term_tail                -> TYPE_PLUS term term_tail | TYPE_MINUS term
 * term_tail | eps term                     -> unary factor factor_tail
 * factor_tail              -> mult_op factor factor_tail | eps
 * mult_op                  -> TYPE_MUL | TYPE_DIV
 * unary                    -> TYPE_MINUS unary | eps
 * factor                   -> TYPE_LPAREN expr TYPE_RPAREN | TYPE_IDENTIFIER
 * id_or_func | TYPE_INT | TYPE_DOUBLE
 *
 * id_or_func               -> func | eps
 * func                     -> TYPE_LPAREN args TYPE_RPAREN
 * args                     -> id args_tail | eps
 * args_tail                -> TYPE_SEPERATOR TYPE_IDENTIFIER args_tail | eps
 */

static void init_parse_table() {
  // expr -> term term_tail
  parse_table[NT_EXPR][TYPE_LPAREN] = 1;
  parse_table[NT_EXPR][TYPE_IDENTIFIER] = 1;
  parse_table[NT_EXPR][TYPE_MINUS] = 1;
  parse_table[NT_EXPR][TYPE_INT] = 1;
  parse_table[NT_EXPR][TYPE_DOUBLE] = 1;

  // term_tail -> TYPE_PLUS term term_tail
  parse_table[NT_TERM_TAIL][TYPE_PLUS] = 2;

  // term_tail -> TYPE_MINUS term term_tail
  parse_table[NT_TERM_TAIL][TYPE_MINUS] = 3;

  // term_tail -> eps
  parse_table[NT_TERM_TAIL][TYPE_RPAREN] = 4;
  parse_table[NT_TERM_TAIL][TYPE_LF] = 4;
  parse_table[NT_TERM_TAIL][TYPE_SEMICOLON] = 4;

  // term -> unary factor factor_tail
  parse_table[NT_TERM][TYPE_LPAREN] = 5;
  parse_table[NT_TERM][TYPE_IDENTIFIER] = 5;
  parse_table[NT_TERM][TYPE_MINUS] = 5;
  parse_table[NT_TERM][TYPE_INT] = 5;
  parse_table[NT_TERM][TYPE_DOUBLE] = 5;

  // factor_tail -> mult_op factor factor_tail
  parse_table[NT_FACTOR_TAIL][TYPE_MUL] = 6;
  parse_table[NT_FACTOR_TAIL][TYPE_DIV] = 6;

  // factor_tail -> eps
  parse_table[NT_FACTOR_TAIL][TYPE_PLUS] = 7;
  parse_table[NT_FACTOR_TAIL][TYPE_MINUS] = 7;
  parse_table[NT_FACTOR_TAIL][TYPE_RPAREN] = 7;
  parse_table[NT_FACTOR_TAIL][TYPE_LF] = 7;
  parse_table[NT_FACTOR_TAIL][TYPE_SEMICOLON] = 7;

  // mult_op -> TYPE_MUL | TYPE_DIV
  parse_table[NT_MULT_OP][TYPE_MUL] = 8;
  parse_table[NT_MULT_OP][TYPE_DIV] = 9;

  // unary -> TYPE_MINUS unary
  parse_table[NT_UNARY][TYPE_MINUS] = 10;

  // unary -> epsilon
  parse_table[NT_UNARY][TYPE_LPAREN] = 11;
  parse_table[NT_UNARY][TYPE_IDENTIFIER] = 11;
  parse_table[NT_UNARY][TYPE_DOUBLE] = 11;
  parse_table[NT_UNARY][TYPE_INT] = 11;

  // id_or_func -> func
  parse_table[NT_ID_OR_FUNC][TYPE_LPAREN] = 12;

  // id_or_func -> eps
  parse_table[NT_ID_OR_FUNC][TYPE_MUL] = 13;
  parse_table[NT_ID_OR_FUNC][TYPE_DIV] = 13;
  parse_table[NT_ID_OR_FUNC][TYPE_PLUS] = 13;
  parse_table[NT_ID_OR_FUNC][TYPE_MINUS] = 13;
  parse_table[NT_ID_OR_FUNC][TYPE_RPAREN] = 13;
  parse_table[NT_ID_OR_FUNC][TYPE_LF] = 13;
  parse_table[NT_ID_OR_FUNC][TYPE_SEMICOLON] = 13;

  // func -> TYPE_LPAREN args TYPE_RPAREN
  parse_table[NT_FUNC][TYPE_LPAREN] = 14;

  // args -> TYPE_IDENTIFIER args_tail
  parse_table[NT_ARGS][TYPE_IDENTIFIER] = 15;

  // args -> eps
  parse_table[NT_ARGS][TYPE_RPAREN] = 16;

  // args_tail -> TYPE_SEPERATOR TYPE_IDENTIFIER args_tail
  parse_table[NT_ARGS_TAIL][TYPE_SEPERATOR] = 17;

  // args_tail -> eps
  parse_table[NT_ARGS_TAIL][TYPE_RPAREN] = 18;

  // factor -> TYPE_LPAREN expr TYPE_RPAREN
  parse_table[NT_FACTOR][TYPE_LPAREN] = 19;
  // factor -> TYPE_IDENTIFIER id_or_func
  parse_table[NT_FACTOR][TYPE_IDENTIFIER] = 20;
  // factor -> TYPE_INT | TYPE_DOUBLE
  parse_table[NT_FACTOR][TYPE_INT] = 21;
  parse_table[NT_FACTOR][TYPE_DOUBLE] = 22;
}

static void apply_production(int production) {
  switch (production) {
  case 1: // expr -> term term_tail
    PUSH_SYMBOL(NT_TERM_TAIL, false);
    PUSH_SYMBOL(NT_TERM, false);
    break;
  case 2: // term_tail -> TYPE_PLUS term term_tail
    PUSH_SYMBOL(NT_TERM_TAIL, false);
    PUSH_SYMBOL(NT_TERM, false);
    PUSH_SYMBOL(TYPE_PLUS, true);
    break;
  case 3: // term_tail -> TYPE_MINUS term term_tail
    PUSH_SYMBOL(NT_TERM_TAIL, false);
    PUSH_SYMBOL(NT_TERM, false);
    PUSH_SYMBOL(TYPE_MINUS, true);
    break;
  case 4: // term_tail -> eps
    break;
  case 5: // term -> unary factor factor_tail
    PUSH_SYMBOL(NT_FACTOR_TAIL, false);
    PUSH_SYMBOL(NT_FACTOR, false);
    PUSH_SYMBOL(NT_UNARY, false);
    break;
  case 6: // factor_tail -> mult_op factor factor_tail
    PUSH_SYMBOL(NT_FACTOR_TAIL, false);
    PUSH_SYMBOL(NT_FACTOR, false);
    PUSH_SYMBOL(NT_MULT_OP, false);
    break;
  case 7: // factor_tail -> eps
    break;
  case 8: // mult_op -> TYPE_MUL
    PUSH_SYMBOL(TYPE_MUL, true);
    break;
  case 9: // mult_op -> TYPE_DIV
    PUSH_SYMBOL(TYPE_DIV, true);
    break;
  case 10: // unary -> TYPE_MINUS unary
    PUSH_SYMBOL(NT_UNARY, false);
    PUSH_SYMBOL(TYPE_MINUS, true);
    break;
  case 11: // unary -> eps
    break;
  case 12: // id_or_func -> func
    PUSH_SYMBOL(NT_FUNC, false);
    break;
  case 13: // id_or_func -> eps
    break;
  case 14: // func -> TYPE_LPAREN args TYPE_RPAREN
    PUSH_SYMBOL(TYPE_RPAREN, true);
    PUSH_SYMBOL(NT_ARGS, false);
    PUSH_SYMBOL(TYPE_LPAREN, true);
    break;
  case 15: // args -> TYPE_IDENTIFIER args_tail
    PUSH_SYMBOL(NT_ARGS_TAIL, false);
    PUSH_SYMBOL(TYPE_IDENTIFIER, true);
    break;
  case 16: // args -> eps
    break;
  case 17: // args_tail -> TYPE_SEPERATOR TYPE_IDENTIFIER args_tail
    PUSH_SYMBOL(NT_ARGS_TAIL, false);
    PUSH_SYMBOL(TYPE_IDENTIFIER, true);
    PUSH_SYMBOL(TYPE_SEPERATOR, true);
    break;
  case 18: // args_tail -> eps
    break;
  case 19: // factor -> TYPE_LPAREN expr TYPE_RPAREN
    PUSH_SYMBOL(TYPE_RPAREN, true);
    PUSH_SYMBOL(NT_EXPR, false);
    PUSH_SYMBOL(TYPE_LPAREN, true);
    break;
  case 20: // factor -> TYPE_IDENTIFIER id_or_func
    PUSH_SYMBOL(NT_ID_OR_FUNC, false);
    PUSH_SYMBOL(TYPE_IDENTIFIER, true);
    break;
  case 21: // factor -> TYPE_INT
    PUSH_SYMBOL(TYPE_INT, true);
    break;
  case 22: // factor -> TYPE_DOUBLE
    PUSH_SYMBOL(TYPE_DOUBLE, true);
    break;
  default:
    exit(SYNTAX_ERR);
    break;
  }
}

// main loop of the predictive parser: runs until the stack is empty
static int run_parser(void) {
  while (stack_stored_cnt(stack) != 0) {
    grammar_symbol_t *symbol = stack_get_top(stack);

    if (symbol->terminal) {
      match_grammar_symbol(*symbol);
    } else if (!symbol->terminal) {
      int rule =
          parse_table[symbol->grammar_symbol.non_terminal][token->type];

      if (rule == NO_RULE) {
        exit(SYNTAX_ERR);
      }
      stack_pop(stack);
      apply_production(rule);
    } else {
      exit(SYNTAX_ERR);
      // syntax error message
    }
  }

  stack_destroy(stack);
  return EXIT_SUCCESS;
}

int parse_expression(token_t *next_token) {
  token = next_token;
  init_parse_table();
  stack = stack_init(STACK_INIT_CAPACITY);

  grammar_symbol_t expression = {.grammar_symbol.non_terminal = NT_EXPR,
                                 .terminal = false};
  // TODO
  // make stack that copies grammar_symbol_t, not pointers
  stack_push(stack, allocate_grammar_symbol(expression));

  return run_parser();
}
// Same as parse_expression(), but the caller (parser.c) has already consumed
// the first token of the expression, which was a TYPE_IDENTIFIER; *next_token
// is the token after it.
//
// Instead of NT_EXPR, the stack gets what is left of
//   expr -> term term_tail  ->  unary factor factor_tail term_tail
//   factor -> TYPE_IDENTIFIER id_or_func
// after the identifier: id_or_func factor_tail term_tail
// (pushed in reverse order, id_or_func is on top).
// Whenever a nonterminal is added above term_tail in the grammar (relational
// operators ...), its tail belongs here under NT_TERM_TAIL.
int parse_expression_after_id(token_t *next_token) {
  token = next_token;
  init_parse_table();
  stack = stack_init(STACK_INIT_CAPACITY);

  PUSH_SYMBOL(NT_TERM_TAIL, false);
  PUSH_SYMBOL(NT_FACTOR_TAIL, false);
  PUSH_SYMBOL(NT_ID_OR_FUNC, false);

  return run_parser();
}
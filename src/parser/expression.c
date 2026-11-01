#include "../global_utils/safe_alloc_utils.h"
#include "../stack/include/stack.h"
#include "expression_p.h"
#include "parser_p.h"

static int parse_table[NON_TERMINAL_CNT][TERMINAL_CNT];
static int precedence_table[TERMINAL_CNT][TERMINAL_CNT];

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
 *
 * i                -> ID func_call_or_id
 * // ID can still be a func_call with no '( params )'
 * func_call_or_id  -> func_call | eps
 * func_call        -> ( args )
 * args             -> ID args_tail | eps
 * args_tail        -> , ID args_tail | eps
 */

// used for 'i' NT in Parsing Rules
static void init_parse_table() {
  // i -> ID func_call_or_id
  parse_table[NT_I][TYPE_IDENTIFIER] = 1;

  // func_call_or_id -> func_call
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LPAREN] = 2;

  // func_call_or_id -> eps
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_RPAREN] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_PLUS] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_MINUS] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_MUL] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_DIV] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_OR] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_AND] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LT] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_LEQ] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_GT] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_GEQ] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_EQ] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_NEQ] = 3;
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_NOT] = 3;
  // $

  // func_call -> ( args )
  parse_table[NT_FUNC_CALL][TYPE_LPAREN] = 4;

  // args -> ID args_tail
  parse_table[NT_ARGS][TYPE_IDENTIFIER] = 5;

  // args -> eps
  parse_table[NT_FUNC_CALL_OR_ID][TYPE_RPAREN] = 6;

  // args_tail -> , ID args_tail
  parse_table[NT_ARGS_TAIL][TYPE_SEPERATOR] = 7;

  // args_tail -> eps
  parse_table[NT_ARGS_TAIL][TYPE_RPAREN] = 8;
}

// used for 'i' NT in Parsing Rules
static void apply_production(int production) {
  switch (production) {
  case 1: // i -> ID func_call_or_id
    PUSH_SYMBOL(NT_FUNC_CALL_OR_ID, false);
    PUSH_SYMBOL(TYPE_IDENTIFIER, true);
    break;
  case 2: // func_call_or_id -> func_call
    PUSH_SYMBOL(NT_FUNC_CALL, false);
  case 3: // func_call_or_id -> eps
    break;
  case 4: // func_call -> ( args )
    PUSH_SYMBOL(TYPE_RPAREN, true);
    PUSH_SYMBOL(NT_ARGS, false);
    PUSH_SYMBOL(TYPE_LPAREN, true);
    break;
  case 5: // args -> ID args_tail
    PUSH_SYMBOL(NT_ARGS_TAIL, false);
    PUSH_SYMBOL(TYPE_IDENTIFIER, true);
    break;
  case 6: // args -> eps
    break;
  case 7: // args_tail -> , ID args_tail
    PUSH_SYMBOL(NT_ARGS_TAIL, false);
    PUSH_SYMBOL(TYPE_IDENTIFIER, true);
    PUSH_SYMBOL(TYPE_SEPERATOR, true);
    break;
  case 8: // args_tail -> eps
    break;
  default:
    syntax_error("Expression with wrong format");
    break;
  }
}

static void init_precedence_table() {
  // i
  precedence_table[TYPE_IDENTIFIER][TYPE_RPAREN] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_PLUS] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_MINUS] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_MUL] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_DIV] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_OR] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_AND] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_LT] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_LEQ] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_GT] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_GEQ] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_EQ] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_NEQ] = '>';
  precedence_table[TYPE_IDENTIFIER][TYPE_NOT] = '>';
  precedence_table[TYPE_IDENTIFIER][EXTRA_DOLLAR] = '>';

  // (
  precedence_table[TYPE_LPAREN][TYPE_IDENTIFIER] = '<';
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
  precedence_table[EXTRA_UMINUS][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_PLUS][TYPE_IDENTIFIER] = '<';
  precedence_table[TYPE_PLUS][TYPE_LPAREN] = '<';
  precedence_table[TYPE_PLUS][TYPE_RPAREN] = '>';
  precedence_table[TYPE_PLUS][EXTRA_UMINUS] = '<';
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
  precedence_table[TYPE_MINUS][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_MUL][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_DIV][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_OR][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_AND][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_LT][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_LEQ][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_GT][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_GEQ][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_EQ][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_NEQ][TYPE_IDENTIFIER] = '<';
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
  precedence_table[TYPE_NOT][TYPE_IDENTIFIER] = '<';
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
  precedence_table[EXTRA_DOLLAR][TYPE_IDENTIFIER] = '<';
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

// main loop of the predictive 'i' parser: runs until the stack is empty
static int run_parser(void) {
  while (stack_stored_cnt(stack) != 0) {
    grammar_symbol_t *symbol = stack_get_top(stack);

    if (symbol->terminal) {
      match_grammar_symbol(*symbol);
    } else if (!symbol->terminal) {
      int rule = parse_table[symbol->grammar_symbol.non_terminal][token->type];

      if (rule == NO_RULE) {
        syntax_error("Expression wrong format");
      }
      stack_pop(stack);
      apply_production(rule);
    } else {
      syntax_error("Expression wrong format");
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
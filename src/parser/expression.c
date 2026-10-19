#include "../global_utils/allocator/allocator.h"
#include "../global_utils/safe_alloc_utils.h"
#include "../stack/include/stack.h"
#include "expression_p.h"
#include "parser_p.h"

static int parse_table[NON_TERMINAL_CNT][TERMINAL_CNT];
token_t next_token; // extern global var

// these are global, because one expression uses
// always only one stack and one allocator
static stack_t *stack;
static alloc_list_t *allocator;

static int match(TokenTypeKeyword token) {
  if (token == stack_pop(stack)) {

    // todo: don't exit right away, write out every error
    if (get_next_token(&next_token) != EXIT_SUCCESS) {
      exit(SCANNER_ERR);
    };

    stack_push(stack, &next_token);

    return EXIT_SUCCESS;
  }
  exit(SYNTAX_ERR);
}

bool is_terminal(grammar_symbol_t grammar_symbol) {
  return grammar_symbol.terminal;
}

static grammar_symbol_t *allocate_grammar_symbol(grammar_symbol_t gs) {
  grammar_symbol_t *gs_ptr;
  SAFE_MALLOC(gs_ptr, sizeof(non_terminal_t));
  *gs_ptr = gs;

  allocator_insert(allocator, gs_ptr);

  return gs_ptr;
}

/**
 * Parsing rules:
 *
 * expr         -> term term_tail
 * term_tail    -> TYPE_PLUS term term_tail | TYPE_MINUS term term_tail | eps
 * term         -> unary factor factor_tail
 * factor_tail  -> mult_op factor factor_tail | eps
 * mult_op      -> TYPE_MUL | TYPE_DIV
 * unary        -> TYPE_MINUS unary | factor
 * factor       -> TYPE_LPAREN expr TYPE_RPAREN | id_or_func | num
 * 
 * id_or_func   -> func | eps
 * func         -> TYPE_LPAREN args TYPE_RPAREN
 * args         -> id args_tail | eps
 * args_tail    -> TYPE_COLON TYPE_IDENTIFIER args_tail | eps
 */

static void init_parse_table() {
  // expr -> term term_tail
  parse_table[NT_EXPR][TYPE_LPAREN] = 1;
  parse_table[NT_EXPR][TYPE_IDENTIFIER] = 1;
  parse_table[NT_EXPR][TYPE_MINUS] = 1;

  // term_tail -> TYPE_PLUS term term_tail
  parse_table[NT_TERM_TAIL][TYPE_PLUS] = 2;

  // term_tail -> TYPE_MINUS term term_tail
  parse_table[NT_TERM_TAIL][TYPE_MINUS] = 3;

  // term_tail -> eps
  parse_table[NT_TERM_TAIL][TYPE_LPAREN] = 4;
  parse_table[NT_TERM_TAIL][TYPE_LF] = 4;
  parse_table[NT_TERM_TAIL][TYPE_SEMICOLON] = 4;

  // term -> factor factor_tail
  parse_table[NT_TERM][TYPE_LPAREN] = 5;
  parse_table[NT_TERM][TYPE_IDENTIFIER] = 5;
  parse_table[NT_TERM][TYPE_MINUS] = 5;

}

static void apply_rule(size_t rule) {
  switch (rule) {
  case 1:
    break;

  default:
    exit(SYNTAX_ERR);
  }
}

int parse_expression(void) {
  stack = stack_init(STACK_INIT_CAPACITY);
  allocator = allocator_init();

  grammar_symbol_t expression = {.grammar_symbol = NT_EXPRESSION,
                                 .terminal = false};

  stack_push(stack, allocate_grammar_symbol(expression));

  while (stack_stored_cnt(stack) != 0) {
    grammar_symbol_t *symbol = stack_get_top(stack);

    if (symbol->terminal) {
      match(symbol->grammar_symbol.token.type);
    } else if (!symbol->terminal) {
      int rule =
          parse_table[symbol->grammar_symbol.non_terminal][next_token.type];

      if (rule = NO_RULE) {
        exit(SYNTAX_ERR);
      }
      apply_rule(rule);
    } else {
      exit(SYNTAX_ERR);
      // syntax error message
    }
  }

  allocator_free_all(allocator);
  stack_destroy(stack);
}
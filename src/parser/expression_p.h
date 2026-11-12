#ifndef EXPRESSION_P_H__
#define EXPRESSION_P_H__

#include "../scanner.h"
#include "../stack/include/stack.h"
#include "parser_expr_shared.h"

#define STACK_INIT_CAPACITY 100
#define NON_TERMINAL_CNT 8
#define TERMINAL_CNT 55

#define PTAB_SIZE 100
typedef enum extra_tokens {
  EXTRA_UMINUS = 55,
  EXTRA_DOLLAR,
  EXTRA_I,
  EXTRA_LSTOP,
  EXTRA_E,
  EXTRA_DOT_ID,
} EXTRA_TOKENS_T;

typedef enum non_terminal {
  NO_RULE,
  NT_I,
  NT_FUNC_CALL_OR_ID,
  NT_ARGS_CALL,
  NT_ARGS,
  NT_ARGS_TAIL,
  NT_ARG,
  NT_LITERAL,
} NON_TERMINAL_T;

// TODO: add extra_tokens
typedef union token_or_nonterminal {
  TokenTypeKeyword token_kw;
  NON_TERMINAL_T non_terminal;
  EXTRA_TOKENS_T extra_token;
} token_or_nonterminal_t;

// todo: change bool terminal for enum (extra, nt, t)
typedef struct grammar_symbol {
  token_or_nonterminal_t grammar_symbol;
  bool terminal; // true = terminal, false = nonterminal
} grammar_symbol_t;

static bool symbol_eq(grammar_symbol_t *symbol, token_t *token);

bool is_terminal(grammar_symbol_t grammar_symbol);

static grammar_symbol_t *allocate_grammar_symbol(grammar_symbol_t gs);

static void init_parse_table();

static void apply_production(stack_t *stack, int production);

static int run_i_parser(token_t *next_token, token_t **lookahead_token);

static int run_precedence_parser(stack_t *stack, token_t *next_token, token_t **lookahead_token);

static void parens_pop_and_push_helper(stack_t *stack);

static void not_pop_and_push_helper(stack_t *stack);

static int parse_check(stack_t *stack);

static int remap_next_token(grammar_symbol_t *prev_symbol, token_t *next_token);

#define PUSH_SYMBOL(SYMBOL, is_terminal)                                       \
  do {                                                                         \
    grammar_symbol_t gs;                                                       \
    if ((is_terminal)) {                                                       \
      gs.grammar_symbol.token_kw = ((int)SYMBOL);                              \
    } else {                                                                   \
      if ((int)SYMBOL < (int)EXTRA_UMINUS) {                                   \
        gs.grammar_symbol.non_terminal = ((int)SYMBOL);                        \
      } else {                                                                 \
        gs.grammar_symbol.extra_token = ((int)SYMBOL);                         \
      }                                                                        \
    }                                                                          \
    gs.terminal = (is_terminal);                                               \
    stack_push(stack, allocate_grammar_symbol(gs));                            \
  } while (0)

#endif
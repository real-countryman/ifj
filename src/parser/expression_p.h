#ifndef EXPRESSION_P_H__
#define EXPRESSION_P_H__

#include "../scanner.h"
#include "../stack/include/stack.h"

#define STACK_INIT_CAPACITY 100
#define NON_TERMINAL_CNT 12
#define TERMINAL_CNT 55

typedef enum non_terminal {
  NO_RULE,
  NT_EXPR,
  NT_TERM_TAIL,
  NT_TERM,
  NT_FACTOR_TAIL,
  NT_MULT_OP,
  NT_ID_OR_FUNC,
  NT_FUNC,
  NT_ARGS,
  NT_ARGS_TAIL,
  NT_UNARY,
  NT_FACTOR,
} NON_TERMINAL_T;

typedef union token_or_nonterminal {
  TokenTypeKeyword token_kw;
  NON_TERMINAL_T non_terminal;
} token_or_nonterminal_t;

typedef struct grammar_symbol {
  token_or_nonterminal_t grammar_symbol;
  bool terminal; // true = terminal, false = nonterminal
} grammar_symbol_t;

static bool symbol_eq(grammar_symbol_t s1, grammar_symbol_t s2);

bool is_terminal(grammar_symbol_t grammar_symbol);

static grammar_symbol_t *allocate_grammar_symbol(grammar_symbol_t gs);

static int match_grammar_symbol(grammar_symbol_t gs);

static void init_parse_table();

static void apply_production(int production);

#define PUSH_SYMBOL(SYMBOL, is_terminal)                                       \
  do {                                                                         \
    grammar_symbol_t gs;                                                       \
    if ((is_terminal)) {                                                       \
      gs.grammar_symbol.token_kw = ((TokenTypeKeyword)SYMBOL);                                   \
    } else {                                                                   \
      gs.grammar_symbol.non_terminal = ((NON_TERMINAL_T)SYMBOL);                               \
    }                                                                          \
    gs.terminal = (is_terminal);                                               \
    stack_push(stack, allocate_grammar_symbol(gs));                            \
  } while (0)

#endif
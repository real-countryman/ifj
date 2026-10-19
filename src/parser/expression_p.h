#ifndef EXPRESSION_P_H__
#define EXPRESSION_P_H__

#include "../stack/include/stack.h"

#define STACK_INIT_CAPACITY 100
#define NON_TERMINAL_CNT 5
#define TERMINAL_CNT 55

typedef enum non_terminal {
  NO_RULE,
  NT_EXPR,
  NT_TERM_TAIL,
  NT_TERM,
} non_terminal_t;

typedef union token_or_nonterminal {
  token_t token;
  non_terminal_t non_terminal;
} token_or_nonterminal_t;

typedef struct grammar_symbol {
  token_or_nonterminal_t grammar_symbol;
  bool terminal; // true = terminal, false = nonterminal
} grammar_symbol_t;

#endif
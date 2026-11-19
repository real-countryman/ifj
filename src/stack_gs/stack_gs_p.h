// Authors: Dávid Novák, Marek Ivan

#ifndef STACK_P_H__
#define STACK_P_H__

#include "./stack_gs.h"
#include "../parser/expression_p.h"

struct stack {
  size_t max_capacity;
  size_t top;
  grammar_symbol_t *val; // pole hodnôt
};

/**
 * @brief Doubles the stack value capacity and increases stack->max_capacity.
 *
 * @param stack Pointer to stack
 */
void gs_stack_double_capacity(stack_t *stack);

#endif
// Authors: Dávid Novák, Marek Ivan

#ifndef STACK_GS_P_H__
#define STACK_GS_P_H__

#include "expression_p.h"
#include "stack_gs.h"

struct gs_stack {
  size_t max_capacity;
  size_t top;
  grammar_symbol_t *val; // pole hodnôt
};

/**
 * @brief Doubles the stack value capacity and increases stack->max_capacity.
 *
 * @param stack Pointer to stack
 */
void gs_stack_double_capacity(gs_stack_t *stack);

#endif
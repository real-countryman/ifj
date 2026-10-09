// Author: Dávid Novák

#include "./stack.h"

#ifndef STACK_P_H__
#define STACK_P_H__

struct stack {
  size_t max_capacity;
  size_t top;
  stack_val_ptr_t *val_ptr[]; // void **
};

/**
 * @brief Doubles the stack value capacity and increases stack->max_capacity.
 *
 * @param stack Pointer to stack
 * @return Pointer to reallocated stack
 */
stack_val_ptr_t *stack_double_capacity(stack_t *stack);

#endif
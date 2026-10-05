// Author: Dávid Novák

#include "./stack.h"

#ifndef STACK_P_H__
#define STACK_P_H__

struct stack {
    size_t max_capacity;
    size_t top;
    htab_t *htab_ptr[];
};

/**
 * @brief Increases capacity if stack is full and another element is pushed.
 * 
 * @param stack Pointer to stack
 */
void stack_increase_capacity(stack_t *stack);

#endif
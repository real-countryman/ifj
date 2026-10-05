// Author: Dávid Novák

#ifndef STACK_H__
#define STACK_H__

#include <string.h> // size_t
#include <stdbool.h> // bool
#include "../../hashtable/include/htab.h"

typedef struct stack stack_t; // stack_t type

/**
 * @brief Initializes stack with initial capacity. Will be increased automatically when full.
 * 
 * @param max_capacity Initial maximum capacity.
 * @return stack_t* Returns a stack pointer.
 */
stack_t *stack_init(size_t max_capacity);

/**
 * @brief Push htab_t* on top of the stack.
 * 
 * @param stack Pointer to stack.
 * @param htab_ptr Pointer to htab_t to push.
 */
void stack_push(stack_t* stack, htab_t *htab_ptr);

/**
 * @brief Get top value without pop.
 * 
 * @param stack Pointer to stack.
 * @return htab_t* Returns a pointer to htab_t on top
 */
htab_t *stack_get_top(stack_t* stack);

/**
 * @brief Get top value and pop top of the stack.
 * 
 * @param stack Pointer to stack.
 * @return htab_t* Returns htab_t* on top. Returns NULL if stack is empty.
 */
htab_t *stack_pop(stack_t* stack);

#endif
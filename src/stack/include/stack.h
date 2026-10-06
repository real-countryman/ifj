// Author: Dávid Novák

#ifndef STACK_H__
#define STACK_H__

#include "../../hashtable/include/htab.h"
#include <stdbool.h> // bool
#include <string.h>  // size_t

typedef struct stack stack_t; // stack_t type

/**
 * @brief Initializes stack with initial capacity. Will be doubled
 * automatically when full.
 *
 * @param max_capacity Initial maximum capacity.
 * @return stack_t* Returns a stack pointer.
 */
stack_t *stack_init(size_t max_capacity);

/**
 * @brief Push htab_t* on top of the stack. Automatically doubles the size if
 * full.
 *
 * @param stack Pointer to stack.
 * @param htab_ptr Pointer to htab_t to push.
 * @return NULL if stack == NULL. Else return pointer to
 * stack.
 */
stack_t *stack_push(stack_t *stack, htab_t *htab_ptr);

/**
 * @brief Get top value without pop.
 *
 * @param stack Pointer to stack.
 * @return htab_t* Returns a pointer to htab_t on top. If stack is empty,
 * returns NULL
 */
htab_t *stack_get_top(stack_t *stack);

/**
 * @brief Get top value and pop top of the stack.
 *
 * @param stack Pointer to stack.
 * @return htab_t* Returns htab_t* on top. Returns NULL if stack is empty or if
 * NULL is at the top of the stack.
 */
htab_t *stack_pop(stack_t *stack);

/**
 * @brief Returns number of stored elements inside the stack.
 *
 * @param stack Pointer to stack.
 * @return size_t Number of stored elements.
 */
size_t stack_stored_cnt(stack_t *stack);

/**
 * @brief Destroys and frees stack. Doesn't free elements inside the stack.
 *
 * @param stack Pointer to stack.
 */
void stack_destroy(stack_t *stack);

#endif
// Author: Dávid Novák

#ifndef STACK_H__
#define STACK_H__

#include <stdbool.h> // bool
#include <string.h>  // size_t

typedef struct stack stack_t; // stack_t type
typedef void *stack_val_ptr_t;

/**
 * @brief Initializes stack with initial capacity. Will be doubled
 * automatically when full.
 *
 * @param max_capacity Initial maximum capacity. Cannot be zero.
 * @return stack_t* Returns a stack pointer. Returns NULL if max_capacity is
 * zero
 */
stack_t *stack_init(size_t max_capacity);

/**
 * @brief Push stack_val_ptr_t on top of the stack. Automatically doubles the
 * size if full.
 *
 * @param stack Pointer to stack.
 * @param  val_ptr Value pointer to push.
 */
void stack_push(stack_t *stack, stack_val_ptr_t val_ptr);

/**
 * @brief Get top value without pop.
 *
 * @param stack Pointer to stack.
 * @return stack_val_ptr_t Returns a pointer to value on top. If stack is empty,
 * or NULL is at the top, returns NULL
 */
stack_val_ptr_t stack_get_top(stack_t *stack);

/**
 * @brief Get top value and pop top of the stack.
 *
 * @param stack Pointer to stack.
 * @return stack_val_ptr_t Returns stack_val_ptr_t on top. Returns NULL if stack
 * is empty or if NULL is at the top of the stack.
 */
stack_val_ptr_t stack_pop(stack_t *stack);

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
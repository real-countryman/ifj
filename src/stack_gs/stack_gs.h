// Authors: Dávid Novák, Marek Ivan

#ifndef STACK_GS_H__
#define STACK_GS_H__

#include <stdbool.h> // bool
#include <string.h>  // size_t

#include "../parser/expression_p.h" 

typedef struct stack stack_t; // stack_t type

/**
 * @brief Initializes stack with initial capacity. Will be doubled
 * automatically when full.
 *
 * @param max_capacity Initial maximum capacity. Cannot be zero.
 * @return stack_t* Returns a stack pointer. Returns NULL if max_capacity is
 * zero.
 */
stack_t *gs_stack_init(size_t max_capacity);

/**
 * @brief Push grammar symbol on top of the stack (by value, the symbol is
 * copied). Automatically doubles the size if full.
 *
 * @param stack Pointer to stack.
 * @param symbol Symbol to push.
 */
void gs_stack_push(stack_t *stack, grammar_symbol_t symbol);

/**
 * @brief Get top value without pop.
 *
 * @param stack Pointer to stack.
 * @param out Where the top symbol is copied to. Cannot be NULL.
 * @return true if a symbol was written to out, false if the stack is NULL or
 * empty (out is left untouched).
 */
bool gs_stack_get_top(stack_t *stack, grammar_symbol_t *out);

/**
 * @brief Get top value and pop top of the stack.
 *
 * @param stack Pointer to stack.
 * @param out Where the popped symbol is copied to. May be NULL if the value
 * is not needed.
 * @return true if a symbol was popped, false if the stack is NULL or empty
 * (out is left untouched).
 */
bool gs_stack_pop(stack_t *stack, grammar_symbol_t *out);

/**
 * @brief Returns number of stored elements inside the stack.
 *
 * @param stack Pointer to stack.
 * @return size_t Number of stored elements.
 */
size_t gs_stack_stored_cnt(stack_t *stack);

/**
 * @brief Destroys and frees stack.
 *
 * @param stack Pointer to stack.
 */
void gs_stack_destroy(stack_t *stack);

#endif
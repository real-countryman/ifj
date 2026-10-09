// Author: Dávid Novák

#include "../../global_utils/safe_alloc_utils.h"
#include "../include/stack_p.h"

stack_t *stack_init(size_t max_capacity) {
  stack_t *s;
  SAFE_CALLOC(s, 1, sizeof(stack_t));
  SAFE_CALLOC(*(s->val_ptr), 1, s->max_capacity * sizeof(stack_val_ptr_t));

  s->max_capacity = max_capacity;

  return s;
}

void stack_push(stack_t *stack, htab_t *htab_ptr) {
  if (stack == NULL) {
    return NULL;
  }

  stack_t *tmp;
  if (stack->top >= stack->max_capacity) {
    tmp = stack_double_capacity(stack);

    stack = tmp;
  }

  stack->htab_ptr[stack->top] = htab_ptr;
  stack->top++;

  return stack;
}

htab_t *stack_get_top(stack_t *stack) {
  if (stack == NULL || stack->top == 0) {
    return NULL;
  }

  return stack->htab_ptr[stack->top - 1];
}

htab_t *stack_pop(stack_t *stack) {
  if (stack == NULL || stack->top == 0) {
    return NULL;
  }

  stack->top--;
  return stack->htab_ptr[stack->top];
}

stack_t *stack_double_capacity(stack_t *stack) {
  stack_t *new_ptr;
  SAFE_REALLOC(new_ptr, stack,
               sizeof(stack_t) + stack->max_capacity * 2 * sizeof(htab_t *));

  new_ptr->max_capacity = new_ptr->max_capacity * 2;
  return new_ptr;
}

size_t stack_stored_cnt(stack_t *stack) {
  if (stack == NULL) {
    return 0;
  }

  return stack->top;
}

void stack_destroy(stack_t *stack) { free(stack); }

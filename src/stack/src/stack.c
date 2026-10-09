// Author: Dávid Novák

#include "../../global_utils/safe_alloc_utils.h"
#include "../include/stack_p.h"

stack_t *stack_init(size_t max_capacity) {
  if (max_capacity == 0) {
    return NULL;
  }

  stack_t *s;
  SAFE_CALLOC(s, 1, sizeof(stack_t));
  SAFE_CALLOC(s->val_ptr, max_capacity, sizeof(stack_val_ptr_t));

  s->max_capacity = max_capacity;

  return s;
}

void stack_push(stack_t *stack, stack_val_ptr_t val_ptr) {
  if (stack == NULL) {
    return;
  }

  if (stack->top >= stack->max_capacity) {
    stack_double_capacity(stack);
  }

  stack->val_ptr[stack->top] = val_ptr;
  stack->top++;
}

stack_val_ptr_t stack_get_top(stack_t *stack) {
  if (stack == NULL || stack->top == 0) {
    return NULL;
  }

  return stack->val_ptr[stack->top - 1];
}

stack_val_ptr_t stack_pop(stack_t *stack) {
  if (stack == NULL || stack->top == 0) {
    return NULL;
  }

  stack->top--;
  return stack->val_ptr[stack->top];
}

void stack_double_capacity(stack_t *stack) {
  stack_val_ptr_t new_val_ptr;
  SAFE_REALLOC(new_val_ptr, stack->val_ptr,
               stack->max_capacity * 2 * sizeof(stack_val_ptr_t));

  stack->val_ptr = new_val_ptr;
  stack->max_capacity = stack->max_capacity * 2;
}

size_t stack_stored_cnt(stack_t *stack) {
  if (stack == NULL) {
    return 0;
  }

  return stack->top;
}

void stack_destroy(stack_t *stack) {
  if (stack == NULL) {
    return;
  }

  free(stack->val_ptr);
  free(stack);
}

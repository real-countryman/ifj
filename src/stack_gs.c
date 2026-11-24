// Authors: Dávid Novák, Marek Ivan

#include "safe_alloc_utils.h"
#include "stack_gs_p.h"

gs_stack_t *gs_stack_init(size_t max_capacity) {
  if (max_capacity == 0) {
    return NULL;
  }

  gs_stack_t *s;
  SAFE_CALLOC(s, 1, sizeof(gs_stack_t));
  SAFE_CALLOC(s->val, max_capacity, sizeof(grammar_symbol_t));

  s->max_capacity = max_capacity;

  return s;
}

void gs_stack_push(gs_stack_t *stack, grammar_symbol_t symbol) {
  if (stack == NULL) {
    return;
  }

  if (stack->top >= stack->max_capacity) {
    gs_stack_double_capacity(stack);
  }

  stack->val[stack->top] = symbol;
  stack->top++;
}

bool gs_stack_get_top(gs_stack_t *stack, grammar_symbol_t *out) {
  if (stack == NULL || out == NULL || stack->top == 0) {
    return false;
  }

  *out = stack->val[stack->top - 1];
  return true;
}

bool gs_stack_pop(gs_stack_t *stack, grammar_symbol_t *out) {
  if (stack == NULL || stack->top == 0) {
    return false;
  }

  stack->top--;
  if (out != NULL) {
    *out = stack->val[stack->top];
  }
  return true;
}

void gs_stack_double_capacity(gs_stack_t *stack) {
  grammar_symbol_t *new_val;
  SAFE_REALLOC(new_val, stack->val,
               stack->max_capacity * 2 * sizeof(grammar_symbol_t));

  stack->val = new_val;
  stack->max_capacity = stack->max_capacity * 2;
}

size_t gs_stack_stored_cnt(gs_stack_t *stack) {
  if (stack == NULL) {
    return 0;
  }

  return stack->top;
}

void gs_stack_destroy(gs_stack_t *stack) {
  if (stack == NULL) {
    return;
  }

  free(stack->val);
  free(stack);
}
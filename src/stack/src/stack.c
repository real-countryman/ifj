// Author: Dávid Novák

#include "../../global_utils/safe_alloc_utils.h"
#include "../include/stack_p.h"

stack_t *stack_init(size_t max_capacity) {
  stack_t *s;
  SAFE_CALLOC(s, 1, sizeof(stack_t) + max_capacity * sizeof(htab_t *));

  s->max_capacity = max_capacity;

  return s;
}

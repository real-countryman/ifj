#include "linked_list_params.h"
#include "../global_utils/safe_alloc_utils.h"

parameters_head_t *init_parameters_list(void) {
  parameters_head_t *parameters;
  SAFE_CALLOC(parameters, 1, sizeof(parameters_head_t));

  return parameters;
}

void insert_braces_last(parameters_head_t *param_list) {
  if (param_list == NULL) {
    return;
  }

  param_brace_t *braces_ptr;
  SAFE_CALLOC(braces_ptr, 1, sizeof(param_brace_t));

  if (param_list->first == NULL) {
    param_list->first = braces_ptr;
  } else {
    param_list->last->next = braces_ptr;
  }
  param_list->last = braces_ptr;
  param_list->braces_cnt++;
}

void insert_parameter_last_braces(parameters_head_t *param_list, val_type_t ptype) {
  insert_parameter_last_braces_idx(param_list, ptype, 0);
}

void insert_parameter_last_braces_idx(parameters_head_t *param_list, val_type_t ptype, size_t last_item_idx) {
  if (param_list == NULL || param_list->last == NULL) {
    return;
  }
  param_brace_t *braces = param_list->last;

  param_node_t *param_ptr;
  SAFE_CALLOC(param_ptr, 1, sizeof(param_node_t));
  param_ptr->param_type = ptype;
  param_ptr->last_item_idx = last_item_idx;

  if (braces->parameters == NULL) {
    braces->parameters = param_ptr;
  } else {
    braces->last->next = param_ptr;
  }
  braces->last = param_ptr;
  braces->param_cnt++;
}

val_type_t get_param_at_idxs(parameters_head_t *param_list, size_t pbraces_idx, size_t pidx, bool *exists) {
  if (param_list == NULL) {
    *exists = false;
    return UNKNOWN;
  }

  // out of bounds check
  if (pbraces_idx >= param_list->braces_cnt) {
    *exists = false;
    return UNKNOWN;
  }

  param_brace_t *brace_cur = param_list->first;
  for (size_t i = 0; i < pbraces_idx; i++) {
    brace_cur = brace_cur->next;
  }

  // out of bounds check
  if (pidx >= brace_cur->param_cnt) {
    *exists = false;
    return UNKNOWN;
  }

  param_node_t *param_cur = brace_cur->parameters;
  for (size_t i = 0; i < pidx; i++) {
    param_cur = param_cur->next;
  }

  *exists = true;
  return param_cur->param_type;
}

int get_all_params_count(parameters_head_t *param_list) {
  if (param_list == NULL) {
    return 0;
  }

  int count = 0;
  for (param_brace_t *brace_cur = param_list->first; brace_cur != NULL; brace_cur = brace_cur->next) {
    count += (int)brace_cur->param_cnt;
  }

  return count;
}

void free_all(parameters_head_t *param_list) {
  if (param_list == NULL) {
    return;
  }

  param_brace_t *brace_cur = param_list->first;
  while (brace_cur != NULL) {
    param_node_t *param_cur = brace_cur->parameters;
    while (param_cur != NULL) {
      param_node_t *param_next = param_cur->next;
      free(param_cur);
      param_cur = param_next;
    }

    param_brace_t *brace_next = brace_cur->next;
    free(brace_cur);
    brace_cur = brace_next;
  }

  free(param_list);
}

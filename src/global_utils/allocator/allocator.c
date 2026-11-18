/**
 * @file allocator.c
 * @brief Implementation for memory management
 * @authors Ha Pham <xphamha00> & Michal Holeša <xholesm00>
 */

#include "allocator.h"

alloc_list_t *allocator_init() {
  alloc_list_t *ret_ptr;
  SAFE_MALLOC(ret_ptr, sizeof(alloc_list_t));

  ret_ptr->first = NULL;
  return ret_ptr;
}

// File-scope so allocator_free_all() can reset it
static alloc_list_t *global_alloc_list = NULL;

alloc_list_t *get_alloc_list() {
  if (global_alloc_list == NULL) {
    global_alloc_list = allocator_init();
  }
  return global_alloc_list;
}

node_t *allocator_insert(void *ptr_to_insert, alloc_list_t *list_ptr) {
  if (list_ptr == NULL) {
    fprintf(stderr, "list_ptr must not be NULL [insert_alloc_list()]\n");
    return NULL;
  }

  node_t *new_node_ptr;
  SAFE_MALLOC(new_node_ptr, sizeof(node_t));

  new_node_ptr->ptr = ptr_to_insert;
  new_node_ptr->next_ptr = list_ptr->first;
  list_ptr->first = new_node_ptr;
  return new_node_ptr;
}

int allocator_free_all(alloc_list_t *list_ptr) {
  if (list_ptr == NULL) {
    fprintf(stderr, "list_ptr must not be NULL [free_all()]\n");
    return EXIT_FAILURE;
  }

  node_t *current_node = list_ptr->first;

  while (current_node != NULL) {
    node_t *next_node = current_node->next_ptr;
    free(current_node->ptr);
    free(current_node);
    current_node = next_node;
  }
  if (list_ptr == global_alloc_list) {
    global_alloc_list = NULL;
  }
  free(list_ptr);
  return EXIT_SUCCESS;
}

int allocator_update_ptr(alloc_list_t *list_ptr, void *old_ptr, void *new_ptr) {
  if (list_ptr == NULL) {
    fprintf(stderr, "list_ptr must not be NULL [update_alloc_ptr()]\n");
    return EXIT_FAILURE;
  }

  node_t *current_node = list_ptr->first;

  while (current_node != NULL) {
    if (current_node->ptr == old_ptr) {
      current_node->ptr = new_ptr;
      return EXIT_SUCCESS;
    }
    current_node = current_node->next_ptr;
  }
  return EXIT_FAILURE;
}

int allocator_remove_ptr(alloc_list_t *list_ptr, void *ptr_to_remove) {

  if (list_ptr == NULL) {
    fprintf(stderr, "list_ptr must not be NULL [update_alloc_ptr()]\n");
    return EXIT_FAILURE;
  }

  node_t *current_node = list_ptr->first;
  node_t *previous_node = NULL;
  while (current_node != NULL) {
    if (current_node->ptr == ptr_to_remove) {
      if (previous_node != NULL) {
        previous_node->next_ptr = current_node->next_ptr;
        free(current_node);
        return EXIT_SUCCESS;
      } else {
        list_ptr->first = current_node->next_ptr;
        free(current_node);
        return EXIT_SUCCESS;
      }
    }

    previous_node = current_node;
    current_node = current_node->next_ptr;
  }
  return EXIT_FAILURE;
}

/*char *strdup_safe(const char *str_ptr, alloc_list_t *alloc_list_ptr) {
  if (str_ptr == NULL || alloc_list_ptr == NULL) {
    fprintf(stderr, "Passed NULL into strdup_safe()\n");
    return NULL;
  }

  char *malloc_ret_ptr;
  SAFE_MALLOC(malloc_ret_ptr, strlen(str_ptr) + 1);

  strcpy(malloc_ret_ptr, str_ptr);

  if (allocator_insert(malloc_ret_ptr, alloc_list_ptr) == NULL) {
    fprintf(stderr, "Failed insert in strdup_safe()\n");
    free(malloc_ret_ptr);
    return NULL;
  }

  return malloc_ret_ptr;
}*/
// End allocator.c

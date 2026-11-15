/**
 * @file allocator.h
 * @brief Definition of allocation management
 * @authors Ha Pham xphamha00, Dávid Novák xnovakd00
 */

#ifndef _ALLOCATOR_H_
#define _ALLOCATOR_H_
#include "../../error.h"
#include "../safe_alloc_utils.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct node {
  void *ptr;
  struct node *next_ptr;
} node_t;

typedef struct {
  node_t *first;
} alloc_list_t;

/**
 * @brief Initializes list structure for memory allocation management
 *
 * @return Pointer to alloc_list_t structure, will exit on failure
 */
alloc_list_t *allocator_init();

/**
 * @brief Get the alloc list object
 *
 * @return alloc_list_t* static alloc_list_t pointer
 */
alloc_list_t *get_alloc_list();

/**
 * @brief Inserts a new node containing data into list
 * @note Always inserted before first node
 * @param ptr_to_insert Pointer to be inserted into the list
 * @param list_ptr Pointer to the list which the pointer will be inserted into
 * @return Pointer to the new node if successful, will exit on failure
 */
node_t *allocator_insert(void *ptr_to_insert, alloc_list_t *list_ptr);

/**
 * @brief Free all the pointers, nodes and the alloc_list_t structure itself
 *
 * @param list_ptr Pointer to the list
 * @return EXIT_SUCCESS on success, EXIT_FAILURE otherwise
 */
int allocator_free_all(alloc_list_t *list_ptr);

/**
 * @brief Overwrites old pointer to new pointer
 *
 * @param list_ptr Pointer to the list structure
 * @param old_ptr Old pointer to be overwrited
 * @param new_ptr New pointer to overwrite with
 * @return EXIT_SUCCESS on success, EXIT_FAILURE otherwise
 */
int allocator_update_ptr(alloc_list_t *list_ptr, void *old_ptr, void *new_ptr);

/**
 * @brief Removes the node containing a specific pointer
 *
 * @param list_ptr Pointer to the list structure
 * @param ptr_to_remove Pointer to be removed from the list
 * @return EXIT_SUCCESS on success, EXIT_FAILURE otherwise
 */
int allocator_remove_ptr(alloc_list_t *list_ptr, void *ptr_to_remove);

/**
 * @brief Equivalent to strdup from C23 (duplicates a string onto heap)
 *
 * @param str_ptr Pointer to string to be duplicated
 * @param alloc_list_ptr Pointer to alloc_list_t structure
 * @return char* Returns a pointer to the newly duplicated string, NULL if
 * passing a NULL or failed insertion, exit on failed allocation
 */
char *strdup_safe(const char *str_ptr, alloc_list_t *alloc_list_ptr);
#endif

// End allocator.h

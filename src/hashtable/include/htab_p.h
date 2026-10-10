// Author: Dávid Novák

#ifndef HTAB_P__
#define HTAB_P__

#include "../../global_utils/allocator/allocator.h"
#include "htab.h"

typedef enum state_flag { EMPTY, DELETED, OCCUPIED } H_ITEM_STATE;

/**
 * @brief Item of the hash table
 *
 */
typedef struct htab_item {
  H_ITEM_STATE STATE;
  htab_pair_t key_val;
} htab_item_t;

/**
 * @brief Hash table private definition
 *
 */
struct htab {
  size_t bucket_cnt;        // capacity
  size_t stored_cnt;        // cur stored elements
  alloc_list_t *alloc_list; // pointer to allocator
  htab_item_t item[];       // pointers to different data types of the table
};

/**
 * @brief Hash function of a hash table
 *
 * @param key Key value
 * @return size_t Hash table index
 */
size_t htab_hash_function(htab_key_t key);

htab_value_ptr_t realloc_and_memcpy_helper(htab_t *tab,
                                           htab_value_ptr_t old_ptr,
                                           htab_value_ptr_t data_to_cpy,
                                           size_t val_size_bytes);

#endif
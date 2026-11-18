// Author: Dávid Novák

#ifndef HTAB_P__
#define HTAB_P__

#include "../../global_utils/allocator/allocator.h"
#include "htab.h"

typedef enum state_flag { EMPTY, OCCUPIED } H_ITEM_STATE;

/**
 * @brief Item of the hash table
 *
 */
typedef struct htab_item {
  H_ITEM_STATE STATE;
  htab_pair_t key_val;
  bool owned;          // used to determine wheter to free at the end
} htab_item_t;

/**
 * @brief Hash table private definition
 *
 */
struct htab {
  size_t bucket_cnt;        // capacity
  size_t stored_cnt;        // cur stored elements
  size_t item_cnt;          // current stored item cnt
  htab_item_t *items;       // pointers to different data types of the table
};

/**
 * @brief Hash function of a hash table
 *
 * @param key Key value
 * @return size_t Hash table index
 */
size_t htab_hash_function(htab_key_t key);

/**
 * @brief Rehash the table key:value pairs, double the bucket count
 * 
 * @param tab Hashtable pointer
 * 
 * @note Function calls exit(INTERN_ERR) in case of reallocation failure
 */
void htab_rehash(htab_t *tab);

#endif
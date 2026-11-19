// Author: Dávid Novák
// Some parts of the documentation written by Claude AI

#ifndef HASHTABLE_H__
#define HASHTABLE_H__

#include <stdbool.h> // bool
#include <string.h>  // size_t

typedef struct htab htab_t; // hash table type

typedef const char *htab_key_t; // string value
typedef void *htab_value_ptr_t; // void pointer to data

typedef struct htab_pair // key value pair
{
  htab_key_t key;
  htab_value_ptr_t value;

} htab_pair_t;

/**
 * @brief Initializer of hash table, allocates the memory for the table
 *
 * @param size Initial capacity (number of elements). The table grows by
 * itself when it runs out of space
 * @return htab_t* Returns a pointer to the table
 */
htab_t *htab_init(size_t size);

/**
 * @brief Inserts data into hash table. Can automatically allocate the value
 * pointer memory if val_size_bytes != 0.
 *
 * @param tab Hash table pointer
 * @param key_val Key:Value pair to insert
 * @param val_size_bytes Size of Value data type in bytes. Doesn't allocate the
 * memory if equal to zero
 * @return bool True - the key was inserted or its value overwritten (the
 * table grows and rehashes if needed). False - invalid arguments
 * (tab == NULL or key_val.key == NULL)
 *
 * @note If an allocation fails (growing / rehashing the table or allocating
 * the value), the program exits with INTERN_ERR.
 *
 * @note Growing reallocates only the items array, so the htab_t * handle
 * stays valid, but a htab_pair_t * from htab_find() is invalid after
 * inserting a new key. Value buffers (pair->value) never move.
 */
bool htab_insert(htab_t *tab, htab_pair_t key_val, size_t val_size_bytes);

/**
 * @brief Finds a value in a table by key
 *
 * @param tab Hash table pointer
 * @param key Used for finding the value from key:value pair
 * @return htab_pair_t* Returns a pointer to key:value pair, returns NULL if
 * it's not found
 */
htab_pair_t *htab_find(htab_t *tab, htab_key_t key);

/**
 * @brief Destructor of hash table, destroys the table and frees all the memory
 *
 * @param tab Table to destroy
 * @return void
 */
void htab_destroy(htab_t *tab);

#endif
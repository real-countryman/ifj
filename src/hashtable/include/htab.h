// Author: Dávid Novák

#ifndef HTAB_H__
#define HTAB_H__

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
 * @brief Initializer of hash table
 *
 * @param size Maximum number of elements
 * @return htab_t* Returns a pointer to the table
 */
htab_t *htab_init(size_t size);

/**
 * @brief Inserts data into hash table
 *
 * @param tab Hash table
 * @param value Value to insert
 * @param val_size_bytes Size of data type in bytes
 * @return bool True - success, False - unsuccessful
 */
bool htab_insert(htab_t *tab, htab_pair_t key_val, size_t val_size_bytes);

/**
 * @brief Finds a value in a table by key
 *
 * @param tab Hash table
 * @param key Used for finding the value from key:value pair.
 * @return htab_pair_t* Returns a pointer to key:value pair.
 */
htab_pair_t *htab_find(htab_t *tab, htab_key_t key);

/**
 * @brief Deletes an element inside the table
 *
 * @param tab Hash table
 * @param key Used for finding the value to delete.
 * @return true Successfully deleted the value.
 * @return false Couldn't delete the value. Key not found.
 */
bool htab_delete(htab_t *tab, htab_key_t key);

/**
 * @brief Destructor of hash table
 *
 * @param tab Table to destroy
 * @return void
 */
void htab_destroy(htab_t *tab);

#endif
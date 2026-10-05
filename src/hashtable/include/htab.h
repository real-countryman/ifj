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
 * @brief Initializer of hash table, allocates the memory for the table
 *
 * @param size Maximum number of elements
 * @return htab_t* Returns a pointer to the table
 */
htab_t *htab_init(size_t size);

/**
 * @brief Inserts data into hash table and automatically allocates the value
 * pointer memory
 *
 * @param tab Hash table pointer
 * @param key_val Key:Value pair to insert
 * @param val_size_bytes Size of Value data type in bytes.
 * @return bool True - success, False - unsuccessful (*tab == NULL)
 * @todo If table is full, returns false. If val_size_bytes == 0 || tab == NULL,
 * then returns false. Returns true on successful insertion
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
 * @brief Deletes an element inside the hash table if found
 *
 * @param tab Hash table pointer
 * @param key Used for finding the value to delete.
 * @return true Successfully deleted the value.
 * @return false Couldn't delete the value, key not found or tab == NULL
 */
bool htab_delete(htab_t *tab, htab_key_t key);

/**
 * @brief Destructor of hash table, destroys the table and frees all the memory
 *
 * @param tab Table to destroy
 * @return void
 */
void htab_destroy(htab_t *tab);

#endif
// Author: Dávid Novák

#include "../../global_utils/safe_alloc_utils.h"
#include "../include/htab_p.h"
#include "../include/htab_utils.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// source: IJC
size_t htab_hash_function(htab_key_t str) {
  uint32_t h = 0; // musí mít 32 bitů
  const unsigned char *p;
  for (p = (const unsigned char *)str; *p != '\0'; p++)
    h = 65599 * h + *p;
  return h;
}

htab_t *htab_init(size_t size) {
  if (size <= 0) {
    return NULL;
  }

  size_t bucket_cnt = 2 * size; // load factor 0.5

  while (!is_prime(bucket_cnt)) { // nearest prime for better hashing
    bucket_cnt++;
  }

  // dynamically allocate table and flexible array member
  htab_t *tab;
  SAFE_CALLOC(tab, 1, sizeof(htab_t) + bucket_cnt * sizeof(htab_item_t));

  tab->bucket_cnt = bucket_cnt;

  return tab;
}

htab_value_ptr_t realloc_and_memcpy_helper(htab_value_ptr_t old_ptr,
                                           htab_value_ptr_t data_to_cpy,
                                           size_t val_size_bytes) {

  htab_value_ptr_t new_value;

  SAFE_REALLOC(new_value, old_ptr, val_size_bytes);
  memcpy(new_value, data_to_cpy, val_size_bytes);

  return new_value;
}

bool htab_insert(htab_t *tab, htab_pair_t key_val, size_t val_size_bytes) {
  if (tab == NULL ||
      tab->bucket_cnt == 0) { // can't insert into empty or full table
    return false;
  }

  htab_key_t key = key_val.key;
  htab_value_ptr_t value = key_val.value;

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  htab_item_t *deleted_item_candidate = NULL;
  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->item[idx];

    if (cur_item->STATE == EMPTY) { // there is no item initialized
      if (deleted_item_candidate == NULL) { // there is no deleted item at idx

        cur_item->key_val.key = key;

        if (val_size_bytes != 0) { // alloc if val_size_bytes != 0
          SAFE_CALLOC(cur_item->key_val.value, 1,
                      val_size_bytes); // allocate value
          cur_item->owned = true;

          memcpy(cur_item->key_val.value, value,
                 val_size_bytes); // copy bytes to *value from value parameter
        } else {                  // save pointer without allocation
          cur_item->key_val.value = value;
        }

        cur_item->STATE = OCCUPIED;

        tab->stored_cnt++;
        return true;
      } else { // there is a deleted item at idx, save item there
        deleted_item_candidate->key_val.key = key;

        if (val_size_bytes != 0) { // allocate if val_size_bytes == 0
          deleted_item_candidate->key_val.value =
              realloc_and_memcpy_helper(deleted_item_candidate->key_val.value,
                                        key_val.value, val_size_bytes);
          deleted_item_candidate->owned = true;
        } else { // don't allocate the pointer
          deleted_item_candidate->key_val.value = value;
        }

        deleted_item_candidate->STATE = OCCUPIED;
        tab->stored_cnt++;

        return true;
      }
    }

    else if (cur_item->STATE == DELETED && deleted_item_candidate == NULL) {
      deleted_item_candidate = &tab->item[idx]; // try next bucket
    }

    else if (cur_item->STATE == OCCUPIED &&
             strcmp(cur_item->key_val.key, key) == 0) { // we found the key!
      if (val_size_bytes != 0) { // realloc if owned, malloc if not owned (realloc with NULL)
        cur_item->key_val.value = realloc_and_memcpy_helper(
            cur_item->owned ? cur_item->key_val.value : NULL, key_val.value,
            val_size_bytes);
        cur_item->owned = true;
      } else {
        if (cur_item->owned) { // free if previously owned
          free(cur_item->key_val.value);
        } // rewrite the value
        cur_item->key_val.value = value;
        cur_item->owned = false;
      }
      return true;
    }

    idx = (idx + 1) % tab->bucket_cnt; // different key -> try next bucket
  }

  if (deleted_item_candidate !=
      NULL) { // if every bucket is allocated (no NULL)
    deleted_item_candidate->key_val.key = key;
    if (val_size_bytes != 0) {
      deleted_item_candidate->key_val.value = realloc_and_memcpy_helper(
          deleted_item_candidate->key_val.value, key_val.value, val_size_bytes);
      deleted_item_candidate->owned = true;
    } else {
      deleted_item_candidate->key_val.value = value;
    }
    deleted_item_candidate->STATE = OCCUPIED;
    tab->stored_cnt++;
    return true;
  }

  return false;
}

htab_pair_t *htab_find(htab_t *tab, htab_key_t key) {
  // nothing to find
  if (tab == NULL || tab->bucket_cnt == 0 || tab->stored_cnt == 0) {
    return NULL;
  }

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->item[idx];
    if (cur_item == NULL) { // no item at idx -> isn't in the table
      return NULL;
    }

    if (cur_item->STATE ==
        DELETED) { // deleted item -> possible collision, try next bucket
      idx = (idx + 1) % tab->bucket_cnt;
    }

    if (cur_item->STATE == EMPTY) { // no item at idx -> isn't in the table
      return NULL;
    }

    if (cur_item->STATE == OCCUPIED) { // possible match
      if (strcmp(cur_item->key_val.key, key) ==
          0) {                     // same tab key, func parameter key
        return &cur_item->key_val; // return the pointer
      }

      idx = (idx + 1) % tab->bucket_cnt; // else, try next bucket, COLLISION!
    }
  }

  return NULL;
}

bool htab_delete(htab_t *tab, htab_key_t key) {
  if (tab == NULL || tab->stored_cnt == 0) {
    return false;
  } // nothing to delete

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->item[idx];
    if (cur_item == NULL) { // no item at idx
      return false;         // nothing to delete
    }

    else if (cur_item->STATE == EMPTY) { // empty item at idx
      return false;                      // nothing to delete
    }

    else if (cur_item->STATE == OCCUPIED &&
             strcmp(cur_item->key_val.key, key) ==
                 0) {            // occupied item && same key
      cur_item->STATE = DELETED; // same keys -> change STATE
      if (cur_item->owned) {
        free(cur_item->key_val.value);
      }
      cur_item->key_val.value = NULL;
      cur_item->owned = false;

      tab->stored_cnt--;
      return true;
    }

    idx =
        (idx + 1) % tab->bucket_cnt; // DELETED || OCCUPIED && key not the same
  }

  return false; // didn't find the item
}

void htab_destroy(htab_t *tab) {
  if (tab == NULL) {
    return;
  }

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->item[i];
    if (cur_item != NULL) {
      if (cur_item->owned && cur_item->STATE == OCCUPIED) {
        free(cur_item->key_val.value);
      }
    }
  }

  free(tab);
}
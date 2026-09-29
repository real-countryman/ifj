// Author: Dávid Novák

#include "../../error.h"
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
  htab_t *tab = calloc(1, sizeof(htab_t) + bucket_cnt * sizeof(htab_value_ptr_t));
  tab->bucket_cnt = bucket_cnt;

  return tab;
}

bool htab_insert(htab_t *tab, htab_pair_t key_val, size_t val_size_bytes) {
  if (tab == NULL || tab->bucket_cnt == 0) { // can't insert into empty table
    return false;
  }

  htab_key_t key = key_val.key;
  htab_value_ptr_t value = key_val.value;

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  htab_item_t *deleted_item_candidate = NULL;
  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item[idx];
    if (cur_item == NULL) { // there is no item initialized
      if (deleted_item_candidate == NULL) {
        SAFE_CALLOC(cur_item, 1, sizeof(htab_item_t));
        SAFE_CALLOC(cur_item->key_val.value, 1, val_size_bytes);

        cur_item->key_val.key = key;
        memcpy(cur_item->key_val.value, value,
              val_size_bytes); // copy bytes to *value from value parameter

        cur_item->STATE = OCCUPIED;
        tab->item[idx] = cur_item;

        tab->stored_cnt++;
        return true;
      } else {
        htab_value_ptr_t new_value;
        SAFE_REALLOC(new_value, deleted_item_candidate->key_val.value, val_size_bytes);
        memcpy(new_value, key_val.value, val_size_bytes);

        deleted_item_candidate->key_val.key = key;
        deleted_item_candidate->key_val.value = new_value;

        deleted_item_candidate->STATE = OCCUPIED;
        tab->stored_cnt++;
        return true;
      }
    }

    if (cur_item->STATE == DELETED) {
      if (deleted_item_candidate == NULL) {
        deleted_item_candidate = tab->item[idx];
      }
    }

    if (
      cur_item->STATE == OCCUPIED &&
      strcmp(cur_item->key_val.key, key) == 0
    ) {
      htab_value_ptr_t new_value;
      SAFE_REALLOC(new_value, cur_item->key_val.value, val_size_bytes);
      memcpy(new_value, key_val.value, val_size_bytes);

      cur_item->key_val.value = new_value;
      tab->item[idx] = cur_item;

      return true;
    } else if (
      cur_item->STATE == OCCUPIED &&
      strcmp(cur_item->key_val.key, key) != 0
    )
    {
      ;/* do nothing, try next bucket */
    }
    

    idx = (idx + 1) % tab->bucket_cnt; // different key -> try next bucket
  }

  if (deleted_item_candidate != NULL) {
    htab_value_ptr_t new_value;
    SAFE_REALLOC(new_value, deleted_item_candidate->key_val.value, val_size_bytes);
    memcpy(new_value, key_val.value, val_size_bytes);

    deleted_item_candidate->key_val.key = key;
    deleted_item_candidate->key_val.value = new_value;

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
    htab_item_t *cur_item = tab->item[idx];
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
  if (tab == NULL || tab->bucket_cnt == 0 || tab->stored_cnt == 0) {
    return false;
  } // nothing to delete

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item[idx];
    if (cur_item == NULL) { // no item at idx
      return false;         // nothing to delete
    }

    if (cur_item->STATE == EMPTY) { // empty item at idx
      return false;                 // nothing to delete
    }

    if (cur_item->STATE == DELETED) { // deleted -> possible previous collision!
      idx = (idx + 1) % tab->bucket_cnt; // try next bucket
    }

    if (cur_item->STATE == OCCUPIED) {               // occupied item
      if (strcmp(cur_item->key_val.key, key) == 0) { // compare keys
        cur_item->STATE = DELETED; // same keys -> change STATE

        tab->item[idx] = cur_item;
        tab->stored_cnt--;
        return true;
      }

      idx = (idx + 1) % tab->bucket_cnt; // else try next bucket
    }
  }

  return false; // didn't find the item
}

void htab_destroy(htab_t *tab) {
  if (tab == NULL) {
    return;
  }

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item[i]; // for every item

    if (cur_item != NULL) { // free value and item
      free(cur_item->key_val.value);
      free(cur_item);
    }
  }
  free(tab);
}
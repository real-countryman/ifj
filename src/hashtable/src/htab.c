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

  size_t bucket_cnt = 2 * size;

  while (!is_prime(bucket_cnt)) {
    bucket_cnt++;
  }

  htab_t *tab = calloc(1, sizeof(htab_t) + bucket_cnt * sizeof(void *));
  tab->bucket_cnt = bucket_cnt; // load factor = 0.5

  return tab;
}

bool htab_insert(htab_t *tab, htab_pair_t key_val, size_t val_size_bytes) {
  if (tab == NULL || tab->bucket_cnt == 0 || tab->stored_cnt == 0) {
    return false;
  }

  htab_key_t key = key_val.key;
  htab_value_ptr_t value = key_val.value;

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item[idx];
    if (cur_item == NULL) { // there is no item initialized
      SAFE_CALLOC(cur_item, 1, sizeof(htab_item_t));
      SAFE_CALLOC(cur_item->key_val.value, 1, val_size_bytes);

      cur_item->key_val.key = key;
      memcpy(cur_item->key_val.value, value, val_size_bytes);

      cur_item->STATE = OCCUPIED;
      tab->item[idx] = cur_item;

      tab->stored_cnt++;
      return true;
    }

    if (cur_item->STATE == DELETED) { // there is a deleted item
      cur_item->key_val.key = key;

      void *new_value;
      SAFE_REALLOC(new_value, cur_item->key_val.value, val_size_bytes);

      cur_item->key_val.value = new_value;
      memcpy(cur_item->key_val.value, value, val_size_bytes);

      cur_item->STATE = OCCUPIED;

      tab->item[idx] = cur_item;
      tab->stored_cnt++;
      return true;
    }

    if (cur_item->STATE == OCCUPIED) { // there is an item
      if (strcmp(cur_item->key_val.key, key) ==
          0) { // same key -> rewrite value
        void *new_value;
        SAFE_REALLOC(new_value, cur_item->key_val.value, val_size_bytes);

        cur_item->key_val.value = new_value;
        memcpy(cur_item->key_val.value, value, val_size_bytes);

        // state is the same OCCUPIED

        tab->item[idx] = cur_item;
        return true;
      }

      idx = (idx + 1) % tab->bucket_cnt; // different key -> try next bucket
    }
  }

  return false;
}

htab_pair_t *htab_find(htab_t *tab, htab_key_t key) {
  if (tab == NULL || tab->bucket_cnt == 0 || tab->stored_cnt == 0) {
    return NULL;
  }

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item[idx];
    if (cur_item == NULL) {
      return NULL;
    }

    if (cur_item->STATE == DELETED) {
      idx = (idx + 1) % tab->bucket_cnt;
    }

    if (cur_item->STATE == EMPTY) {
      return NULL;
    }

    if (cur_item->STATE == OCCUPIED) {
      if (strcmp(cur_item->key_val.key, key) == 0) {
        return &cur_item->key_val;
      }

      idx = (idx + 1) % tab->bucket_cnt;
    }
  }

  return NULL;
}

bool htab_delete(htab_t *tab, htab_key_t key) {
  if (tab == NULL || tab->bucket_cnt == 0 || tab->stored_cnt == 0) {
    return false;
  }

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item[idx];
    if (cur_item == NULL) {
      return false;
    }

    if (cur_item->STATE == EMPTY) {
      return false;
    }

    if (cur_item->STATE == DELETED) {
      idx = (idx + 1) % tab->bucket_cnt;
    }

    if (cur_item->STATE == OCCUPIED) {
      if (strcmp(cur_item->key_val.key, key) == 0) {
        cur_item->STATE = DELETED;

        tab->item[idx] = cur_item;
        tab->stored_cnt--;
        return true;
      }

      idx = (idx + 1) % tab->bucket_cnt;
    }
  }

  return false;
}

void htab_destroy(htab_t *tab) {
  if (tab == NULL) {
    return;
  }

  if (tab->stored_cnt == 0) {
    return;
  }

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = tab->item;

    if (cur_item == NULL) {
      continue; // nothing to free
    }

    if (cur_item->STATE != EMPTY) {
      free(cur_item->key_val.value);
      free(cur_item);
    }
  }
}
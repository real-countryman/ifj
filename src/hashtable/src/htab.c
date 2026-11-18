// Author: Dávid Novák

#include "../../error.h"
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

  // dynamically allocate table and its' items
  htab_t *tab;
  SAFE_CALLOC(tab, 1, sizeof(htab_t));

  htab_item_t *items;
  SAFE_CALLOC(items, bucket_cnt, sizeof(htab_item_t));

  tab->bucket_cnt = bucket_cnt;
  tab->items = items;

  return tab;
}

bool htab_insert(htab_t *tab, htab_pair_t key_val, size_t val_size_bytes) {
  if (tab == NULL || key_val.key == NULL ||
      tab->bucket_cnt == 0) { // can't insert into empty or full table
    return false;
  }

  htab_key_t key = key_val.key;

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->items[idx];

    if (cur_item->STATE == EMPTY) {
      cur_item->key_val.key = key_val.key;
      cur_item->STATE = OCCUPIED;

      if (val_size_bytes == 0) { // don't malloc
        cur_item->key_val.value = key_val.value;
        cur_item->owned = false;
      } else { // malloc
        SAFE_MALLOC(cur_item->key_val.value, val_size_bytes);
        memcpy(cur_item->key_val.value, key_val.value, val_size_bytes);
        cur_item->owned = true;
      }

      tab->stored_cnt++;
      return true; // sucsessfully written the key:val pair
    } else {
      // differnet key -> try next bucket
      if (strcmp(key_val.key, cur_item->key_val.key) != 0) {
        idx = (idx + 1) % tab->bucket_cnt;
      } else {                 // same key -> rewrite
        if (cur_item->owned) { // free before rewrite if owned
          free(cur_item->key_val.value);
        }

        if (val_size_bytes == 0) { // don't malloc
          cur_item->key_val.value = key_val.value;
          cur_item->owned = false;
        } else {
          SAFE_MALLOC(cur_item->key_val.value, val_size_bytes);
          memcpy(cur_item->key_val.value, key_val.value, val_size_bytes);
          cur_item->owned = true;
        }

        tab->stored_cnt++;
        return true;
      }
    }
  }

  // no more space -> rehash and insert
  htab_rehash(tab);
  htab_insert(tab, key_val, val_size_bytes);
  return true;
}

htab_pair_t *htab_find(htab_t *tab, htab_key_t key) {
  // nothing to find
  if (tab == NULL || tab->bucket_cnt == 0 || tab->stored_cnt == 0) {
    return NULL;
  }

  size_t hash = htab_hash_function(key);
  size_t idx = hash % tab->bucket_cnt;

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->items[idx];
    if (cur_item == NULL ||
        cur_item->STATE == EMPTY) { // no item at idx -> isn't in the table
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

  return NULL; // not in the table
}

void htab_destroy(htab_t *tab) {
  if (tab == NULL) {
    return;
  }

  for (size_t i = 0; i < tab->bucket_cnt; i++) {
    htab_item_t *cur_item = &tab->items[i];

    if (cur_item->owned) {
      free(cur_item->key_val.value);
    }
  }

  free(tab->items);
  free(tab);
}

void htab_rehash(htab_t *tab) {
  size_t old_cap = tab->bucket_cnt;
  size_t new_cap = old_cap * 2;

  // calloc new items, save ptr to old items
  htab_item_t *old_items = tab->items;
  htab_item_t *new_items;
  SAFE_CALLOC(new_items, new_cap, sizeof(htab_item_t));

  tab->bucket_cnt = new_cap;

  size_t non_rehashed_cnt = tab->stored_cnt;
  for (size_t i = 0; i < old_cap; i++) {
    if (non_rehashed_cnt == 0) { // no more to rehash
      break;
    }

    htab_item_t *old_item = &old_items[i];

    // no item saved at pos
    if (old_item == NULL || old_items[i].STATE == EMPTY) {
      continue;
    }

    if (old_items[i].STATE == OCCUPIED) {
      htab_key_t cur_key = old_items[i].key_val.key;
      size_t hash = htab_hash_function(cur_key);
      size_t idx = hash % tab->bucket_cnt;

      // collision -> save to next index
      while (new_items[idx].STATE == OCCUPIED) {
        idx = (idx + 1) % new_cap;
      }

      new_items[idx] = old_items[i]; // save item
    }

    non_rehashed_cnt--;
  }

  free(old_items);
  tab->items = new_items;
}
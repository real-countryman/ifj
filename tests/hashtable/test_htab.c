/*
 * Unit tests for the open-addressing hash table (htab).
 * Framework: Check.  Standard: C11.
 *
 * Only the public API from htab.h is exercised, plus is_prime() from
 * htab_utils.h (declared locally so the tests don't need error.h).
 *
 * NOTE: htab_insert() stores the key POINTER, not a copy of the string, so
 * every key used below lives in static storage for the whole test run.
 *
 * Tests marked "REGRESSION" describe behaviour a correct table must have.
 * Some of them fail against the current implementation on purpose - see the
 * comments on each one.
 */

#include <check.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "htab.h"

bool is_prime(size_t n); /* from htab_utils.c */

#define MAX_KEYS 512
#define TEST_TIMEOUT_S 10 /* guards against accidental infinite loops */

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

static char keybuf[MAX_KEYS][24];

/* Fill keybuf with "key0", "key1", ... and return pointer to key i. */
static const char *key_at(size_t i) {
  static bool filled = false;
  if (!filled) {
    for (size_t k = 0; k < MAX_KEYS; k++) {
      snprintf(keybuf[k], sizeof keybuf[k], "key%zu", k);
    }
    filled = true;
  }
  return keybuf[i];
}

static bool put_int(htab_t *t, const char *key, int v) {
  htab_pair_t p = {.key = key, .value = &v};
  return htab_insert(t, p, sizeof v);
}

/* Returns the stored int for key, or fails the test if absent. */
static int get_int(htab_t *t, const char *key) {
  htab_pair_t *p = htab_find(t, key);
  ck_assert_msg(p != NULL, "key '%s' not found", key);
  return *(int *)p->value;
}

static htab_t *tab;

static void setup(void) {
  tab = htab_init(16);
  ck_assert_ptr_nonnull(tab);
}

static void teardown(void) {
  htab_destroy(tab);
  tab = NULL;
}

/* ------------------------------------------------------------------ */
/* is_prime                                                           */
/* ------------------------------------------------------------------ */

START_TEST(test_is_prime_small_non_primes) {
  ck_assert(!is_prime(0));
  ck_assert(!is_prime(1));
  ck_assert(!is_prime(4));
  ck_assert(!is_prime(9));
  ck_assert(!is_prime(15));
}
END_TEST

START_TEST(test_is_prime_small_primes) {
  ck_assert(is_prime(2));
  ck_assert(is_prime(3));
  ck_assert(is_prime(5));
  ck_assert(is_prime(7));
  ck_assert(is_prime(11));
}
END_TEST

START_TEST(test_is_prime_even_numbers_above_two) {
  for (size_t n = 4; n < 200; n += 2) {
    ck_assert_msg(!is_prime(n), "%zu is even and > 2", n);
  }
}
END_TEST

START_TEST(test_is_prime_composite_of_odd_primes) {
  ck_assert(!is_prime(91));   /* 7 * 13 */
  ck_assert(!is_prime(121));  /* 11 * 11, perfect square */
  ck_assert(!is_prime(7921)); /* 89 * 89 */
}
END_TEST

START_TEST(test_is_prime_larger_primes) {
  ck_assert(is_prime(97));
  ck_assert(is_prime(7919));
  ck_assert(is_prime(104729));
}
END_TEST

/* ------------------------------------------------------------------ */
/* htab_init                                                          */
/* ------------------------------------------------------------------ */

START_TEST(test_init_zero_size_returns_null) {
  ck_assert_ptr_null(htab_init(0));
}
END_TEST

START_TEST(test_init_size_one_returns_table) {
  htab_t *t = htab_init(1);
  ck_assert_ptr_nonnull(t);
  htab_destroy(t);
}
END_TEST

START_TEST(test_init_large_size_returns_table) {
  htab_t *t = htab_init(100000);
  ck_assert_ptr_nonnull(t);
  htab_destroy(t);
}
END_TEST

START_TEST(test_init_returns_independent_tables) {
  htab_t *a = htab_init(8);
  htab_t *b = htab_init(8);
  ck_assert_ptr_nonnull(a);
  ck_assert_ptr_nonnull(b);
  ck_assert_ptr_ne(a, b);

  ck_assert(put_int(a, "only-in-a", 1));
  ck_assert_ptr_nonnull(htab_find(a, "only-in-a"));
  ck_assert_ptr_null(htab_find(b, "only-in-a"));

  htab_destroy(a);
  htab_destroy(b);
}
END_TEST

START_TEST(test_init_new_table_is_empty) {
  ck_assert_ptr_null(htab_find(tab, "anything"));
  ck_assert_ptr_null(htab_find(tab, ""));
}
END_TEST

/* ------------------------------------------------------------------ */
/* htab_insert                                                        */
/* ------------------------------------------------------------------ */

START_TEST(test_insert_null_table_returns_false) {
  int v = 1;
  htab_pair_t p = {.key = "k", .value = &v};
  ck_assert(!htab_insert(NULL, p, sizeof v));
}
END_TEST

START_TEST(test_insert_single_then_find) {
  ck_assert(put_int(tab, "alpha", 42));

  htab_pair_t *p = htab_find(tab, "alpha");
  ck_assert_ptr_nonnull(p);
  ck_assert_str_eq(p->key, "alpha");
  ck_assert_ptr_nonnull(p->value);
  ck_assert_int_eq(*(int *)p->value, 42);
}
END_TEST

START_TEST(test_insert_multiple_distinct_keys) {
  ck_assert(put_int(tab, "one", 1));
  ck_assert(put_int(tab, "two", 2));
  ck_assert(put_int(tab, "three", 3));

  ck_assert_int_eq(get_int(tab, "one"), 1);
  ck_assert_int_eq(get_int(tab, "two"), 2);
  ck_assert_int_eq(get_int(tab, "three"), 3);
}
END_TEST

START_TEST(test_insert_same_key_overwrites_value) {
  ck_assert(put_int(tab, "k", 1));
  ck_assert(put_int(tab, "k", 2));
  ck_assert_int_eq(get_int(tab, "k"), 2);
}
END_TEST

START_TEST(test_insert_overwrite_many_times_keeps_latest) {
  for (int i = 0; i < 100; i++) {
    ck_assert(put_int(tab, "k", i));
  }
  ck_assert_int_eq(get_int(tab, "k"), 99);
}
END_TEST

START_TEST(test_insert_overwrite_does_not_touch_other_keys) {
  ck_assert(put_int(tab, "a", 1));
  ck_assert(put_int(tab, "b", 2));
  ck_assert(put_int(tab, "a", 10));
  ck_assert_int_eq(get_int(tab, "a"), 10);
  ck_assert_int_eq(get_int(tab, "b"), 2);
}
END_TEST

START_TEST(test_insert_copies_value_bytes) {
  int v = 7;
  htab_pair_t p = {.key = "k", .value = &v};
  ck_assert(htab_insert(tab, p, sizeof v));

  v = 999; /* changing the caller's variable must not affect the table */

  htab_pair_t *found = htab_find(tab, "k");
  ck_assert_ptr_nonnull(found);
  ck_assert_ptr_ne(found->value, &v);
  ck_assert_int_eq(*(int *)found->value, 7);
}
END_TEST

START_TEST(test_insert_struct_value) {
  struct point {
    double x, y;
    char tag[8];
  } in = {1.5, -2.5, "pt"};

  htab_pair_t p = {.key = "point", .value = &in};
  ck_assert(htab_insert(tab, p, sizeof in));

  htab_pair_t *f = htab_find(tab, "point");
  ck_assert_ptr_nonnull(f);
  ck_assert_int_eq(memcmp(f->value, &in, sizeof in), 0);
}
END_TEST

START_TEST(test_insert_overwrite_with_larger_value) {
  int small = 5;
  long long big[4] = {11, 22, 33, 44};

  ck_assert(htab_insert(tab, (htab_pair_t){"k", &small}, sizeof small));
  ck_assert(htab_insert(tab, (htab_pair_t){"k", big}, sizeof big));

  htab_pair_t *f = htab_find(tab, "k");
  ck_assert_ptr_nonnull(f);
  ck_assert_int_eq(memcmp(f->value, big, sizeof big), 0);
}
END_TEST

START_TEST(test_insert_overwrite_with_smaller_value) {
  long long big[4] = {11, 22, 33, 44};
  int small = 5;

  ck_assert(htab_insert(tab, (htab_pair_t){"k", big}, sizeof big));
  ck_assert(htab_insert(tab, (htab_pair_t){"k", &small}, sizeof small));

  ck_assert_int_eq(get_int(tab, "k"), 5);
}
END_TEST

START_TEST(test_insert_empty_string_key) {
  ck_assert(put_int(tab, "", 123));
  ck_assert_int_eq(get_int(tab, ""), 123);
}
END_TEST

START_TEST(test_insert_keys_are_case_sensitive) {
  ck_assert(put_int(tab, "Key", 1));
  ck_assert(put_int(tab, "key", 2));
  ck_assert_int_eq(get_int(tab, "Key"), 1);
  ck_assert_int_eq(get_int(tab, "key"), 2);
}
END_TEST

START_TEST(test_insert_keys_sharing_prefix_are_distinct) {
  ck_assert(put_int(tab, "abc", 1));
  ck_assert(put_int(tab, "abcd", 2));
  ck_assert(put_int(tab, "ab", 3));
  ck_assert_int_eq(get_int(tab, "abc"), 1);
  ck_assert_int_eq(get_int(tab, "abcd"), 2);
  ck_assert_int_eq(get_int(tab, "ab"), 3);
}
END_TEST

START_TEST(test_insert_long_key) {
  static char longkey[4096];
  memset(longkey, 'x', sizeof longkey - 1);
  longkey[sizeof longkey - 1] = '\0';

  ck_assert(put_int(tab, longkey, 77));
  ck_assert_int_eq(get_int(tab, longkey), 77);
}
END_TEST

START_TEST(test_insert_non_ascii_key) {
  ck_assert(put_int(tab, "p\xC5\x99\xC3\xADli\xC5\xA1", 5)); /* UTF-8 bytes */
  ck_assert_int_eq(get_int(tab, "p\xC5\x99\xC3\xADli\xC5\xA1"), 5);
}
END_TEST

START_TEST(test_insert_capacity_size_one) {
  htab_t *t = htab_init(1);
  ck_assert_ptr_nonnull(t);
  ck_assert(put_int(t, "only", 1));
  ck_assert_int_eq(get_int(t, "only"), 1);
  htab_destroy(t);
}
END_TEST

/* htab_init(size) documents "maximum number of elements": inserting exactly
 * `size` distinct keys must succeed and all of them must be retrievable.
 * With this many keys, hash collisions are effectively guaranteed. */
START_TEST(test_insert_fill_to_documented_capacity) {
  const size_t n = 200;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert_msg(put_int(t, key_at(i), (int)i), "insert %zu failed", i);
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
  }
  htab_destroy(t);
}
END_TEST

START_TEST(test_insert_capacity_small_tables) {
  for (size_t cap = 1; cap <= 8; cap++) {
    htab_t *t = htab_init(cap);
    ck_assert_ptr_nonnull(t);
    for (size_t i = 0; i < cap; i++) {
      ck_assert_msg(put_int(t, key_at(i), (int)i), "cap=%zu insert %zu", cap,
                    i);
    }
    for (size_t i = 0; i < cap; i++) {
      ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
    }
    htab_destroy(t);
  }
}
END_TEST

/* ------------------------------------------------------------------ */
/* htab_find                                                          */
/* ------------------------------------------------------------------ */

START_TEST(test_find_null_table_returns_null) {
  ck_assert_ptr_null(htab_find(NULL, "k"));
}
END_TEST

START_TEST(test_find_missing_key_in_empty_table) {
  ck_assert_ptr_null(htab_find(tab, "missing"));
}
END_TEST

START_TEST(test_find_missing_key_in_populated_table) {
  for (size_t i = 0; i < 10; i++) {
    ck_assert(put_int(tab, key_at(i), (int)i));
  }
  ck_assert_ptr_null(htab_find(tab, "not-there"));
  ck_assert_ptr_null(htab_find(tab, key_at(100)));
}
END_TEST

START_TEST(test_find_returns_pair_with_matching_key) {
  ck_assert(put_int(tab, "needle", 9));
  htab_pair_t *p = htab_find(tab, "needle");
  ck_assert_ptr_nonnull(p);
  ck_assert_str_eq(p->key, "needle");
}
END_TEST

START_TEST(test_find_is_repeatable) {
  ck_assert(put_int(tab, "k", 5));
  for (int i = 0; i < 5; i++) {
    ck_assert_int_eq(get_int(tab, "k"), 5);
  }
}
END_TEST

START_TEST(test_find_does_not_match_prefix_or_extension) {
  ck_assert(put_int(tab, "abc", 1));
  ck_assert_ptr_null(htab_find(tab, "ab"));
  ck_assert_ptr_null(htab_find(tab, "abcd"));
}
END_TEST

START_TEST(test_find_on_full_table_missing_key_terminates) {
  /* Fill to the documented capacity, then look for absent keys. */
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);
  for (size_t i = 0; i < 4; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  ck_assert_ptr_null(htab_find(t, "absent-1"));
  ck_assert_ptr_null(htab_find(t, "absent-2"));
  htab_destroy(t);
}
END_TEST

/* ------------------------------------------------------------------ */
/* htab_delete                                                        */
/* ------------------------------------------------------------------ */

START_TEST(test_delete_null_table_returns_false) {
  ck_assert(!htab_delete(NULL, "k"));
}
END_TEST

START_TEST(test_delete_from_empty_table_returns_false) {
  ck_assert(!htab_delete(tab, "k"));
}
END_TEST

START_TEST(test_delete_missing_key_returns_false) {
  ck_assert(put_int(tab, "present", 1));
  ck_assert(!htab_delete(tab, "absent"));
  ck_assert_int_eq(get_int(tab, "present"), 1);
}
END_TEST

START_TEST(test_delete_existing_key_removes_it) {
  ck_assert(put_int(tab, "k", 1));
  ck_assert(htab_delete(tab, "k"));
  ck_assert_ptr_null(htab_find(tab, "k"));
}
END_TEST

START_TEST(test_delete_twice_second_returns_false) {
  ck_assert(put_int(tab, "k", 1));
  ck_assert(htab_delete(tab, "k"));
  ck_assert(!htab_delete(tab, "k"));
}
END_TEST

START_TEST(test_delete_keeps_other_keys) {
  ck_assert(put_int(tab, "a", 1));
  ck_assert(put_int(tab, "b", 2));
  ck_assert(put_int(tab, "c", 3));

  ck_assert(htab_delete(tab, "b"));

  ck_assert_int_eq(get_int(tab, "a"), 1);
  ck_assert_ptr_null(htab_find(tab, "b"));
  ck_assert_int_eq(get_int(tab, "c"), 3);
}
END_TEST

/* Deleting some keys must not make remaining keys unreachable, even when
 * they were placed after the deleted ones by collision probing. */
START_TEST(test_delete_half_leaves_other_half_findable) {
  const size_t n = 100;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  for (size_t i = 0; i < n; i += 2) {
    ck_assert_msg(htab_delete(t, key_at(i)), "delete %zu failed", i);
  }
  for (size_t i = 0; i < n; i++) {
    if (i % 2 == 0) {
      ck_assert_msg(htab_find(t, key_at(i)) == NULL, "key %zu still found", i);
    } else {
      ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
    }
  }
  htab_destroy(t);
}
END_TEST

START_TEST(test_delete_then_reinsert_same_key) {
  ck_assert(put_int(tab, "k", 1));
  ck_assert(htab_delete(tab, "k"));
  ck_assert(put_int(tab, "k", 2));
  ck_assert_int_eq(get_int(tab, "k"), 2);
}
END_TEST

START_TEST(test_delete_all_then_reinsert_all) {
  const size_t n = 50;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert_ptr_null(htab_find(t, key_at(i)));
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)(i + 1000)));
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)(i + 1000));
  }
  htab_destroy(t);
}
END_TEST

/* ------------------------------------------------------------------ */
/* Regression tests                                                   */
/* ------------------------------------------------------------------ */

/* REGRESSION (fails on current implementation):
 * htab_insert() reuses the FIRST deleted slot it meets on the probe path
 * without checking whether the key already exists further along the path.
 * Updating a still-present key after some other key was deleted can then
 * create a duplicate entry. After deleting the key once, the stale duplicate
 * becomes visible again ("ghost" key).
 *
 * A correct table must report the key as gone after a successful delete. */
START_TEST(test_regression_no_ghost_key_after_update_and_delete) {
  const size_t n = 50;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  /* Free up slots on many probe paths. */
  for (size_t i = 0; i < n; i += 2) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  /* Update the survivors; values must be the new ones. */
  for (size_t i = 1; i < n; i += 2) {
    ck_assert(put_int(t, key_at(i), (int)i + 1000));
  }
  for (size_t i = 1; i < n; i += 2) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i + 1000);
  }
  /* Delete the survivors: nothing may remain findable. */
  for (size_t i = 1; i < n; i += 2) {
    ck_assert_msg(htab_delete(t, key_at(i)), "delete %zu failed", i);
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert_msg(htab_find(t, key_at(i)) == NULL,
                  "key '%s' is still found after being deleted", key_at(i));
  }
  htab_destroy(t);
}
END_TEST

/* REGRESSION (same root cause): a key updated after a delete must be
 * deletable exactly once - a second delete must report false. */
START_TEST(test_regression_update_after_delete_needs_single_delete) {
  const size_t n = 50;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  for (size_t i = 0; i < n; i += 2) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  for (size_t i = 1; i < n; i += 2) {
    ck_assert(put_int(t, key_at(i), -1));
    ck_assert(htab_delete(t, key_at(i)));
    ck_assert_msg(!htab_delete(t, key_at(i)),
                  "key '%s' could be deleted twice", key_at(i));
  }
  htab_destroy(t);
}
END_TEST

/* Repeated insert/delete of the same key must keep working. */
START_TEST(test_regression_insert_delete_cycles_same_key) {
  for (int i = 0; i < 1000; i++) {
    ck_assert(put_int(tab, "cycle", i));
    ck_assert_int_eq(get_int(tab, "cycle"), i);
    ck_assert(htab_delete(tab, "cycle"));
    ck_assert_ptr_null(htab_find(tab, "cycle"));
  }
}
END_TEST

/* Repeated insert/delete in a minimal table must not exhaust it. */
START_TEST(test_regression_insert_delete_cycles_minimal_table) {
  htab_t *t = htab_init(1);
  ck_assert_ptr_nonnull(t);
  for (int i = 0; i < 100; i++) {
    ck_assert_msg(put_int(t, "a", i), "insert a, round %d", i);
    ck_assert_msg(put_int(t, "b", -i), "insert b, round %d", i);
    ck_assert(htab_delete(t, "a"));
    ck_assert(htab_delete(t, "b"));
  }
  htab_destroy(t);
}
END_TEST

/* Slots freed by delete must be reusable by different keys. */
START_TEST(test_regression_deleted_slot_reused_by_new_key) {
  htab_t *t = htab_init(2);
  ck_assert_ptr_nonnull(t);
  ck_assert(put_int(t, "a", 1));
  ck_assert(put_int(t, "b", 2));
  ck_assert(htab_delete(t, "a"));
  ck_assert(put_int(t, "c", 3));
  ck_assert_int_eq(get_int(t, "b"), 2);
  ck_assert_int_eq(get_int(t, "c"), 3);
  ck_assert_ptr_null(htab_find(t, "a"));
  htab_destroy(t);
}
END_TEST

/* Deleting a key must not leave it findable via a stale pair pointer's key. */
START_TEST(test_regression_delete_missing_key_does_not_change_table) {
  ck_assert(put_int(tab, "a", 1));
  ck_assert(!htab_delete(tab, "zzz"));
  ck_assert(!htab_delete(tab, ""));
  ck_assert_int_eq(get_int(tab, "a"), 1);
}
END_TEST


/* ------------------------------------------------------------------ */
/* Tombstone / probe-chain tests                                      */
/* ------------------------------------------------------------------ */

/* Every bucket has been used and then freed again. Lookups and deletes of
 * absent keys must terminate and report "not found", and the table must stay
 * usable. htab_init(1) gives a very small table, so this saturates it. */
START_TEST(test_tombstones_every_bucket_used_then_deleted) {
  htab_t *t = htab_init(1);
  ck_assert_ptr_nonnull(t);

  /* Fill the table completely: keep inserting until it refuses. */
  size_t n = 0;
  while (n < MAX_KEYS && put_int(t, key_at(n), (int)n)) {
    n++;
  }
  ck_assert_int_ge(n, 1);
  for (size_t i = 0; i < n; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }

  ck_assert_ptr_null(htab_find(t, "absent"));
  ck_assert(!htab_delete(t, "absent"));
  for (size_t i = 0; i < n; i++) {
    ck_assert_ptr_null(htab_find(t, key_at(i)));
  }

  ck_assert(put_int(t, "fresh", 1));
  ck_assert_int_eq(get_int(t, "fresh"), 1);
  htab_destroy(t);
}
END_TEST

/* A key stored behind a deleted key on the same probe chain must stay
 * reachable: find/delete must skip deleted entries, not stop at them.
 * Keys are brute-forced so that at least some of them collide. */
START_TEST(test_tombstones_find_continues_past_deleted_entries) {
  const size_t n = 60;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  /* Delete the first 2/3 of the keys; the rest may sit behind them. */
  for (size_t i = 0; i < 40; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  for (size_t i = 40; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
  }
  for (size_t i = 40; i < n; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  htab_destroy(t);
}
END_TEST

/* Deleting and re-inserting a different key into a crowded table must never
 * make another existing key disappear or change its value. */
START_TEST(test_tombstones_reuse_does_not_corrupt_neighbours) {
  const size_t n = 40;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  for (size_t round = 0; round < 5; round++) {
    for (size_t i = 0; i < n; i += 4) {
      ck_assert(htab_delete(t, key_at(i)));
    }
    for (size_t i = 0; i < n; i += 4) {
      ck_assert(put_int(t, key_at(i), (int)(i + 100 * (round + 1))));
    }
    for (size_t i = 0; i < n; i++) {
      int expect = (i % 4 == 0) ? (int)(i + 100 * (round + 1)) : (int)i;
      ck_assert_int_eq(get_int(t, key_at(i)), expect);
    }
  }
  htab_destroy(t);
}
END_TEST

/* After the table refuses an insert (full), existing data must be intact. */
START_TEST(test_full_table_rejects_new_key_and_keeps_data) {
  htab_t *t = htab_init(1);
  ck_assert_ptr_nonnull(t);

  size_t n = 0;
  while (n < MAX_KEYS && put_int(t, key_at(n), (int)n)) {
    n++;
  }
  ck_assert_int_lt(n, MAX_KEYS); /* the table must eventually refuse */
  ck_assert(!put_int(t, "one-too-many", 0));
  ck_assert_ptr_null(htab_find(t, "one-too-many"));
  for (size_t i = 0; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
  }
  /* Overwriting an existing key in a full table is still allowed. */
  ck_assert(put_int(t, key_at(0), 12345));
  ck_assert_int_eq(get_int(t, key_at(0)), 12345);
  htab_destroy(t);
}
END_TEST


/* ------------------------------------------------------------------ */
/* htab_insert: documented value allocation (val_size_bytes)          */
/* ------------------------------------------------------------------ */

/* val_size_bytes != 0: the table allocates its own buffer and copies the
 * caller's bytes into it, for any size. */
START_TEST(test_insert_value_sizes_are_copied) {
  static unsigned char src[4096];
  const size_t sizes[] = {1, 2, 7, 64, 1000, sizeof src};

  for (size_t i = 0; i < sizeof src; i++) {
    src[i] = (unsigned char)(i * 31 + 7);
  }
  for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
    htab_pair_t in = {.key = key_at(s), .value = src};
    ck_assert_msg(htab_insert(tab, in, sizes[s]), "size %zu", sizes[s]);

    htab_pair_t *f = htab_find(tab, key_at(s));
    ck_assert_ptr_nonnull(f);
    ck_assert_ptr_nonnull(f->value);
    ck_assert_ptr_ne(f->value, src); /* table owns its own buffer */
    ck_assert_int_eq(memcmp(f->value, src, sizes[s]), 0);
  }
}
END_TEST

/* Each stored value is a separate buffer: writing through one entry's value
 * pointer must not change another entry. */
START_TEST(test_insert_values_of_different_keys_do_not_alias) {
  ck_assert(put_int(tab, "a", 1));
  ck_assert(put_int(tab, "b", 2));

  htab_pair_t *pa = htab_find(tab, "a");
  htab_pair_t *pb = htab_find(tab, "b");
  ck_assert_ptr_nonnull(pa);
  ck_assert_ptr_nonnull(pb);
  ck_assert_ptr_ne(pa->value, pb->value);

  *(int *)pa->value = 100;
  ck_assert_int_eq(get_int(tab, "b"), 2);
  ck_assert_int_eq(get_int(tab, "a"), 100);
}
END_TEST

/* Inserting the same source buffer under two keys gives two copies. */
START_TEST(test_insert_same_source_under_two_keys_gives_two_copies) {
  int v = 5;
  ck_assert(htab_insert(tab, (htab_pair_t){"x", &v}, sizeof v));
  ck_assert(htab_insert(tab, (htab_pair_t){"y", &v}, sizeof v));

  htab_pair_t *px = htab_find(tab, "x");
  htab_pair_t *py = htab_find(tab, "y");
  ck_assert_ptr_nonnull(px);
  ck_assert_ptr_nonnull(py);
  ck_assert_ptr_ne(px->value, py->value);
  ck_assert_int_eq(*(int *)px->value, 5);
  ck_assert_int_eq(*(int *)py->value, 5);
}
END_TEST

/* val_size_bytes == 0: the table does not allocate a value. The caller
 * passes value == NULL here, so the test does not depend on who owns the
 * pointer in that mode (only the key is observable). Per the documented
 * contract the insert still reports success. */
START_TEST(test_insert_zero_size_stores_key_without_allocating) {
  ck_assert(htab_insert(tab, (htab_pair_t){"nokv", NULL}, 0));

  htab_pair_t *f = htab_find(tab, "nokv");
  ck_assert_ptr_nonnull(f);
  ck_assert_str_eq(f->key, "nokv");
}
END_TEST

START_TEST(test_insert_zero_size_entry_can_be_deleted) {
  ck_assert(htab_insert(tab, (htab_pair_t){"nokv", NULL}, 0));
  ck_assert(htab_delete(tab, "nokv"));
  ck_assert_ptr_null(htab_find(tab, "nokv"));
  ck_assert(!htab_delete(tab, "nokv"));
}
END_TEST

START_TEST(test_insert_zero_size_coexists_with_sized_entries) {
  ck_assert(put_int(tab, "with-value", 9));
  ck_assert(htab_insert(tab, (htab_pair_t){"no-value", NULL}, 0));
  ck_assert(put_int(tab, "with-value-2", 10));

  ck_assert_int_eq(get_int(tab, "with-value"), 9);
  ck_assert_ptr_nonnull(htab_find(tab, "no-value"));
  ck_assert_int_eq(get_int(tab, "with-value-2"), 10);
}
END_TEST

/* Documented failure: tab == NULL, with or without a value size. */
START_TEST(test_insert_null_table_zero_size_returns_false) {
  ck_assert(!htab_insert(NULL, (htab_pair_t){"k", NULL}, 0));
}
END_TEST

/* ------------------------------------------------------------------ */
/* htab_insert: documented failure when the table is full             */
/* ------------------------------------------------------------------ */

/* Inserts key0, key1, ... until htab_insert refuses. Returns how many
 * succeeded. Fails the test if the table never refuses. */
static size_t fill_until_refused(htab_t *t) {
  size_t n = 0;
  while (n < MAX_KEYS && put_int(t, key_at(n), (int)n)) {
    n++;
  }
  ck_assert_msg(n < MAX_KEYS, "table never reported being full");
  return n;
}

/* A table created for `cap` elements accepts at least `cap`, then reports
 * failure instead of crashing, hanging or corrupting existing entries. */
START_TEST(test_full_table_accepts_at_least_init_size_then_refuses) {
  for (size_t cap = 1; cap <= 16; cap++) {
    htab_t *t = htab_init(cap);
    ck_assert_ptr_nonnull(t);

    size_t n = fill_until_refused(t);
    ck_assert_msg(n >= cap, "cap=%zu accepted only %zu", cap, n);

    ck_assert(!put_int(t, "extra-key", -1));
    ck_assert_ptr_null(htab_find(t, "extra-key"));
    for (size_t i = 0; i < n; i++) {
      ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
    }
    htab_destroy(t);
  }
}
END_TEST

/* Repeated refused inserts keep failing and change nothing (also exercises
 * leak detection: a refused insert must not leave allocations behind). */
START_TEST(test_full_table_repeated_refusals_change_nothing) {
  htab_t *t = htab_init(3);
  ck_assert_ptr_nonnull(t);
  size_t n = fill_until_refused(t);

  for (int round = 0; round < 50; round++) {
    ck_assert(!put_int(t, "extra-1", round));
    ck_assert(!put_int(t, "extra-2", round));
  }
  ck_assert_ptr_null(htab_find(t, "extra-1"));
  ck_assert_ptr_null(htab_find(t, "extra-2"));
  for (size_t i = 0; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
  }
  htab_destroy(t);
}
END_TEST

/* Full applies regardless of value size mode. */
START_TEST(test_full_table_zero_size_insert_also_refused) {
  htab_t *t = htab_init(2);
  ck_assert_ptr_nonnull(t);
  fill_until_refused(t);

  ck_assert(!htab_insert(t, (htab_pair_t){"extra", NULL}, 0));
  ck_assert_ptr_null(htab_find(t, "extra"));
  htab_destroy(t);
}
END_TEST

/* A full table is no longer full once an entry has been deleted. */
START_TEST(test_full_table_delete_makes_room_again) {
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);
  size_t n = fill_until_refused(t);

  ck_assert(htab_delete(t, key_at(0)));
  ck_assert(put_int(t, "replacement", 777));
  ck_assert_int_eq(get_int(t, "replacement"), 777);
  ck_assert_ptr_null(htab_find(t, key_at(0)));
  for (size_t i = 1; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i);
  }

  /* Full again: one slot was freed, one slot was taken. */
  ck_assert(!put_int(t, "extra-key", 0));
  htab_destroy(t);
}
END_TEST

/* Overwriting an existing key must still work on a full table. */
START_TEST(test_full_table_overwrite_existing_key_succeeds) {
  htab_t *t = htab_init(5);
  ck_assert_ptr_nonnull(t);
  size_t n = fill_until_refused(t);

  for (size_t i = 0; i < n; i++) {
    ck_assert_msg(put_int(t, key_at(i), (int)i + 500), "overwrite %zu", i);
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert_int_eq(get_int(t, key_at(i)), (int)i + 500);
  }
  htab_destroy(t);
}
END_TEST

/* ------------------------------------------------------------------ */
/* htab_destroy                                                       */
/* ------------------------------------------------------------------ */

START_TEST(test_destroy_null_is_safe) {
  htab_destroy(NULL);
}
END_TEST

START_TEST(test_destroy_empty_table_is_safe) {
  htab_t *t = htab_init(8);
  ck_assert_ptr_nonnull(t);
  htab_destroy(t);
}
END_TEST

/* Run under ASan/LeakSanitizer or valgrind: a table whose entries were all
 * deleted must still release its value buffers and the table itself. Check
 * cannot observe a leak, the sanitizer will (use CK_FORK=no). */
START_TEST(test_destroy_table_after_deleting_everything) {
  htab_t *t = htab_init(8);
  ck_assert_ptr_nonnull(t);
  for (size_t i = 0; i < 8; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  for (size_t i = 0; i < 8; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  htab_destroy(t);
}
END_TEST

START_TEST(test_destroy_populated_table_with_deleted_entries) {
  htab_t *t = htab_init(20);
  ck_assert_ptr_nonnull(t);
  for (size_t i = 0; i < 20; i++) {
    ck_assert(put_int(t, key_at(i), (int)i));
  }
  for (size_t i = 0; i < 20; i += 3) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  htab_destroy(t);
}
END_TEST

START_TEST(test_destroy_table_with_overwritten_values) {
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);
  for (int round = 0; round < 10; round++) {
    for (size_t i = 0; i < 4; i++) {
      ck_assert(put_int(t, key_at(i), round));
    }
  }
  htab_destroy(t);
}
END_TEST

/* ------------------------------------------------------------------ */
/* Suite wiring                                                       */
/* ------------------------------------------------------------------ */

static TCase *make_case(const char *name, bool with_fixture) {
  TCase *tc = tcase_create(name);
  tcase_set_timeout(tc, TEST_TIMEOUT_S);
  if (with_fixture) {
    tcase_add_checked_fixture(tc, setup, teardown);
  }
  return tc;
}

static Suite *htab_suite(void) {
  Suite *s = suite_create("htab");

  TCase *tc_prime = make_case("is_prime", false);
  tcase_add_test(tc_prime, test_is_prime_small_non_primes);
  tcase_add_test(tc_prime, test_is_prime_small_primes);
  tcase_add_test(tc_prime, test_is_prime_even_numbers_above_two);
  tcase_add_test(tc_prime, test_is_prime_composite_of_odd_primes);
  tcase_add_test(tc_prime, test_is_prime_larger_primes);
  suite_add_tcase(s, tc_prime);

  TCase *tc_init = make_case("init", true);
  tcase_add_test(tc_init, test_init_zero_size_returns_null);
  tcase_add_test(tc_init, test_init_size_one_returns_table);
  tcase_add_test(tc_init, test_init_large_size_returns_table);
  tcase_add_test(tc_init, test_init_returns_independent_tables);
  tcase_add_test(tc_init, test_init_new_table_is_empty);
  suite_add_tcase(s, tc_init);

  TCase *tc_ins = make_case("insert", true);
  tcase_add_test(tc_ins, test_insert_null_table_returns_false);
  tcase_add_test(tc_ins, test_insert_single_then_find);
  tcase_add_test(tc_ins, test_insert_multiple_distinct_keys);
  tcase_add_test(tc_ins, test_insert_same_key_overwrites_value);
  tcase_add_test(tc_ins, test_insert_overwrite_many_times_keeps_latest);
  tcase_add_test(tc_ins, test_insert_overwrite_does_not_touch_other_keys);
  tcase_add_test(tc_ins, test_insert_copies_value_bytes);
  tcase_add_test(tc_ins, test_insert_struct_value);
  tcase_add_test(tc_ins, test_insert_overwrite_with_larger_value);
  tcase_add_test(tc_ins, test_insert_overwrite_with_smaller_value);
  tcase_add_test(tc_ins, test_insert_empty_string_key);
  tcase_add_test(tc_ins, test_insert_keys_are_case_sensitive);
  tcase_add_test(tc_ins, test_insert_keys_sharing_prefix_are_distinct);
  tcase_add_test(tc_ins, test_insert_long_key);
  tcase_add_test(tc_ins, test_insert_non_ascii_key);
  tcase_add_test(tc_ins, test_insert_capacity_size_one);
  tcase_add_test(tc_ins, test_insert_fill_to_documented_capacity);
  tcase_add_test(tc_ins, test_insert_capacity_small_tables);
  suite_add_tcase(s, tc_ins);

  TCase *tc_find = make_case("find", true);
  tcase_add_test(tc_find, test_find_null_table_returns_null);
  tcase_add_test(tc_find, test_find_missing_key_in_empty_table);
  tcase_add_test(tc_find, test_find_missing_key_in_populated_table);
  tcase_add_test(tc_find, test_find_returns_pair_with_matching_key);
  tcase_add_test(tc_find, test_find_is_repeatable);
  tcase_add_test(tc_find, test_find_does_not_match_prefix_or_extension);
  tcase_add_test(tc_find, test_find_on_full_table_missing_key_terminates);
  suite_add_tcase(s, tc_find);

  TCase *tc_del = make_case("delete", true);
  tcase_add_test(tc_del, test_delete_null_table_returns_false);
  tcase_add_test(tc_del, test_delete_from_empty_table_returns_false);
  tcase_add_test(tc_del, test_delete_missing_key_returns_false);
  tcase_add_test(tc_del, test_delete_existing_key_removes_it);
  tcase_add_test(tc_del, test_delete_twice_second_returns_false);
  tcase_add_test(tc_del, test_delete_keeps_other_keys);
  tcase_add_test(tc_del, test_delete_half_leaves_other_half_findable);
  tcase_add_test(tc_del, test_delete_then_reinsert_same_key);
  tcase_add_test(tc_del, test_delete_all_then_reinsert_all);
  suite_add_tcase(s, tc_del);

  TCase *tc_reg = make_case("regression", true);
  tcase_add_test(tc_reg, test_regression_no_ghost_key_after_update_and_delete);
  tcase_add_test(tc_reg,
                 test_regression_update_after_delete_needs_single_delete);
  tcase_add_test(tc_reg, test_regression_insert_delete_cycles_same_key);
  tcase_add_test(tc_reg, test_regression_insert_delete_cycles_minimal_table);
  tcase_add_test(tc_reg, test_regression_deleted_slot_reused_by_new_key);
  tcase_add_test(tc_reg,
                 test_regression_delete_missing_key_does_not_change_table);
  suite_add_tcase(s, tc_reg);

  TCase *tc_tomb = make_case("tombstones", true);
  tcase_add_test(tc_tomb, test_tombstones_every_bucket_used_then_deleted);
  tcase_add_test(tc_tomb,
                 test_tombstones_find_continues_past_deleted_entries);
  tcase_add_test(tc_tomb,
                 test_tombstones_reuse_does_not_corrupt_neighbours);
  tcase_add_test(tc_tomb, test_full_table_rejects_new_key_and_keeps_data);
  suite_add_tcase(s, tc_tomb);

  TCase *tc_doc = make_case("insert_contract", true);
  tcase_add_test(tc_doc, test_insert_value_sizes_are_copied);
  tcase_add_test(tc_doc, test_insert_values_of_different_keys_do_not_alias);
  tcase_add_test(tc_doc,
                 test_insert_same_source_under_two_keys_gives_two_copies);
  tcase_add_test(tc_doc, test_insert_zero_size_stores_key_without_allocating);
  tcase_add_test(tc_doc, test_insert_zero_size_entry_can_be_deleted);
  tcase_add_test(tc_doc, test_insert_zero_size_coexists_with_sized_entries);
  tcase_add_test(tc_doc, test_insert_null_table_zero_size_returns_false);
  tcase_add_test(tc_doc,
                 test_full_table_accepts_at_least_init_size_then_refuses);
  tcase_add_test(tc_doc, test_full_table_repeated_refusals_change_nothing);
  tcase_add_test(tc_doc, test_full_table_zero_size_insert_also_refused);
  tcase_add_test(tc_doc, test_full_table_delete_makes_room_again);
  tcase_add_test(tc_doc, test_full_table_overwrite_existing_key_succeeds);
  suite_add_tcase(s, tc_doc);

  TCase *tc_destroy = make_case("destroy", false);
  tcase_add_test(tc_destroy, test_destroy_null_is_safe);
  tcase_add_test(tc_destroy, test_destroy_empty_table_is_safe);
  tcase_add_test(tc_destroy, test_destroy_table_after_deleting_everything);
  tcase_add_test(tc_destroy,
                 test_destroy_populated_table_with_deleted_entries);
  tcase_add_test(tc_destroy, test_destroy_table_with_overwritten_values);
  suite_add_tcase(s, tc_destroy);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(htab_suite());
  srunner_run_all(sr, CK_NORMAL);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

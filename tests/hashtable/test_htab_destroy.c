/*
 * Ownership tests for htab_destroy() and for overwrite / delete / slot reuse.
 * Framework: Check.  Standard: C11.
 *
 * Checks that the table frees every value buffer it allocated itself
 * (val_size_bytes != 0) and never frees, reallocs or modifies a pointer the
 * caller supplied (val_size_bytes == 0).
 *
 * Caller-owned pointers point to static variables: if the table wrongly
 * frees or reallocs one, glibc aborts the test, so that bug shows up even
 * without a sanitizer. Leaks of table-owned buffers are only visible under
 * ASan / valgrind - run with CK_FORK=no.
 *
 * Only the public API from htab.h is used.
 */

#include <check.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "htab.h"

#define MAX_KEYS 512
#define TEST_TIMEOUT_S 10

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

/* The table stores key POINTERS, so keys must outlive the table. */
static char keybuf[MAX_KEYS][24];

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

/* Sized insert: the table allocates and copies the int. */
static bool put_int(htab_t *t, const char *key, int v) {
  htab_pair_t p = {.key = key, .value = &v};
  return htab_insert(t, p, sizeof v);
}

static int get_int(htab_t *t, const char *key) {
  htab_pair_t *p = htab_find(t, key);
  ck_assert_msg(p != NULL, "key '%s' not found", key);
  return *(int *)p->value;
}

/* ------------------------------------------------------------------ */
/* htab_destroy: table-owned vs caller-owned values                   */
/* ------------------------------------------------------------------ */
/*
 * Ownership rule these tests check:
 *   - val_size_bytes != 0 -> the table allocates the value, so the table
 *     must free it (also when the entry is overwritten, deleted or its slot
 *     is reused).
 *   - val_size_bytes == 0 -> the table stores the caller's pointer as given
 *     and must NEVER free, realloc or modify it.
 *
 * "Caller-owned" pointers below point to static variables. If the table
 * wrongly frees or reallocs one, glibc aborts the test ("free(): invalid
 * pointer"), so such bugs show up even without a sanitizer. Leaks of
 * table-owned buffers are only visible under ASan/valgrind (CK_FORK=no).
 */

static int borrowed_a;
static int borrowed_b;

static bool put_borrowed(htab_t *t, const char *key, void *ptr) {
  return htab_insert(t, (htab_pair_t){.key = key, .value = ptr}, 0);
}

START_TEST(test_destroy_mixed_owned_and_borrowed_values) {
  borrowed_a = 111;
  htab_t *t = htab_init(16);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < 10; i++) {
    if (i % 2 == 0) {
      ck_assert(put_int(t, key_at(i), (int)i));
    } else {
      ck_assert(put_borrowed(t, key_at(i), &borrowed_a));
    }
  }
  for (size_t i = 0; i < 10; i++) {
    htab_pair_t *f = htab_find(t, key_at(i));
    ck_assert_ptr_nonnull(f);
    if (i % 2 == 0) {
      ck_assert_ptr_ne(f->value, &borrowed_a);
      ck_assert_int_eq(*(int *)f->value, (int)i);
    } else {
      ck_assert_ptr_eq(f->value, &borrowed_a);
    }
  }

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 111); /* caller's data untouched */
}
END_TEST

/* table-owned value overwritten by a caller-owned pointer:
 * the old table-owned buffer must be freed (leak check), the new pointer
 * must not be. */
START_TEST(test_destroy_owned_overwritten_by_borrowed) {
  borrowed_a = 222;
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);

  ck_assert(put_int(t, "k", 1));
  ck_assert(put_borrowed(t, "k", &borrowed_a));

  htab_pair_t *f = htab_find(t, "k");
  ck_assert_ptr_nonnull(f);
  ck_assert_ptr_eq(f->value, &borrowed_a);

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 222);
}
END_TEST

/* caller-owned pointer overwritten by a sized insert: the table must
 * allocate a NEW buffer, never realloc the caller's pointer. */
START_TEST(test_destroy_borrowed_overwritten_by_owned) {
  borrowed_a = 333;
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);

  ck_assert(put_borrowed(t, "k", &borrowed_a));
  ck_assert(put_int(t, "k", 5));

  htab_pair_t *f = htab_find(t, "k");
  ck_assert_ptr_nonnull(f);
  ck_assert_ptr_ne(f->value, &borrowed_a);
  ck_assert_int_eq(*(int *)f->value, 5);

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 333);
}
END_TEST

/* deleted table-owned entry whose slot is then reused by a caller-owned
 * pointer: the leftover buffer in the deleted slot must be released. */
START_TEST(test_destroy_deleted_owned_slot_reused_by_borrowed) {
  borrowed_a = 444;
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);

  ck_assert(put_int(t, "k", 1));
  ck_assert(htab_delete(t, "k"));
  ck_assert(put_borrowed(t, "k", &borrowed_a));

  htab_pair_t *f = htab_find(t, "k");
  ck_assert_ptr_nonnull(f);
  ck_assert_ptr_eq(f->value, &borrowed_a);

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 444);
}
END_TEST

/* deleted caller-owned entry whose slot is then reused by a sized insert:
 * the table must not realloc/free the caller's pointer left in the slot. */
START_TEST(test_destroy_deleted_borrowed_slot_reused_by_owned) {
  borrowed_a = 555;
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);

  ck_assert(put_borrowed(t, "k", &borrowed_a));
  ck_assert(htab_delete(t, "k"));
  ck_assert(put_int(t, "k", 9));

  ck_assert_int_eq(get_int(t, "k"), 9);
  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 555);
}
END_TEST

/* deleted caller-owned entries that are never reused: destroy must skip
 * them. Same for deleted table-owned entries (must be freed). */
START_TEST(test_destroy_deleted_entries_of_both_kinds) {
  borrowed_a = 666;
  htab_t *t = htab_init(16);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < 10; i++) {
    if (i % 2 == 0) {
      ck_assert(put_int(t, key_at(i), (int)i));
    } else {
      ck_assert(put_borrowed(t, key_at(i), &borrowed_a));
    }
  }
  for (size_t i = 0; i < 10; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 666);
}
END_TEST

/* Same key flipped between the two modes many times. */
START_TEST(test_destroy_after_alternating_owned_and_borrowed_overwrites) {
  borrowed_a = 777;
  htab_t *t = htab_init(4);
  ck_assert_ptr_nonnull(t);

  for (int round = 0; round < 51; round++) {
    if (round % 2 == 0) {
      ck_assert(put_int(t, "k", round));
      ck_assert_int_eq(get_int(t, "k"), round);
    } else {
      ck_assert(put_borrowed(t, "k", &borrowed_a));
      ck_assert_ptr_eq(htab_find(t, "k")->value, &borrowed_a);
    }
  }
  /* last round (50) was owned */
  ck_assert_int_eq(get_int(t, "k"), 50);

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 777);
}
END_TEST

/* Full table with both kinds of entries. */
START_TEST(test_destroy_full_table_with_both_kinds) {
  borrowed_a = 888;
  htab_t *t = htab_init(5);
  ck_assert_ptr_nonnull(t);

  size_t n = 0;
  for (;;) {
    bool ok = (n % 2 == 0) ? put_int(t, key_at(n), (int)n)
                           : put_borrowed(t, key_at(n), &borrowed_a);
    if (!ok || n + 1 >= MAX_KEYS) {
      break;
    }
    n++;
  }
  ck_assert_int_ge(n, 5);
  ck_assert_int_lt(n, MAX_KEYS - 1);

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 888);
}
END_TEST

/* Fill, delete everything, refill with the OPPOSITE mode per key, destroy.
 * Every reused slot switches ownership. */
START_TEST(test_destroy_refilled_table_with_flipped_ownership) {
  borrowed_a = 1;
  borrowed_b = 2;
  const size_t n = 20;
  htab_t *t = htab_init(n);
  ck_assert_ptr_nonnull(t);

  for (size_t i = 0; i < n; i++) {
    if (i % 2 == 0) {
      ck_assert(put_int(t, key_at(i), (int)i));
    } else {
      ck_assert(put_borrowed(t, key_at(i), &borrowed_a));
    }
  }
  for (size_t i = 0; i < n; i++) {
    ck_assert(htab_delete(t, key_at(i)));
  }
  for (size_t i = 0; i < n; i++) {
    if (i % 2 == 0) {
      ck_assert(put_borrowed(t, key_at(i), &borrowed_b));
    } else {
      ck_assert(put_int(t, key_at(i), (int)i + 100));
    }
  }
  for (size_t i = 0; i < n; i++) {
    htab_pair_t *f = htab_find(t, key_at(i));
    ck_assert_ptr_nonnull(f);
    if (i % 2 == 0) {
      ck_assert_ptr_eq(f->value, &borrowed_b);
    } else {
      ck_assert_int_eq(*(int *)f->value, (int)i + 100);
    }
  }

  htab_destroy(t);
  ck_assert_int_eq(borrowed_a, 1);
  ck_assert_int_eq(borrowed_b, 2);
}
END_TEST

/* ------------------------------------------------------------------ */
/* Suite wiring                                                       */
/* ------------------------------------------------------------------ */

static Suite *destroy_suite(void) {
  Suite *s = suite_create("htab_destroy_ownership");

  TCase *tc = tcase_create("ownership");
  tcase_set_timeout(tc, TEST_TIMEOUT_S);
  tcase_add_test(tc, test_destroy_mixed_owned_and_borrowed_values);
  tcase_add_test(tc, test_destroy_owned_overwritten_by_borrowed);
  tcase_add_test(tc, test_destroy_borrowed_overwritten_by_owned);
  tcase_add_test(tc, test_destroy_deleted_owned_slot_reused_by_borrowed);
  tcase_add_test(tc, test_destroy_deleted_borrowed_slot_reused_by_owned);
  tcase_add_test(tc, test_destroy_deleted_entries_of_both_kinds);
  tcase_add_test(tc,
                 test_destroy_after_alternating_owned_and_borrowed_overwrites);
  tcase_add_test(tc, test_destroy_full_table_with_both_kinds);
  tcase_add_test(tc, test_destroy_refilled_table_with_flipped_ownership);
  suite_add_tcase(s, tc);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(destroy_suite());
  srunner_run_all(sr, CK_NORMAL);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

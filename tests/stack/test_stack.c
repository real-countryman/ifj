// Tests for the public API of the stack module (stack.h only).
// stack_p.h is deliberately NOT included: only documented behavior is tested.

#include <check.h>
#include <stddef.h>
#include <stdlib.h>

#include "stack.h"

/* ------------------------------------------------------------------ */
/* Helpers                                                            */
/* ------------------------------------------------------------------ */

/* The stack never dereferences its elements, so we use distinct, properly
 * aligned dummy addresses as htab_t* handles instead of mocking htab. */
static struct {
  _Alignas(max_align_t) char c;
} dummy[8192];

#define H(i) ((htab_t *)&dummy[(i)])

#define INIT_CAP 4

static stack_t *s;

static void setup(void) {
  s = stack_init(INIT_CAP);
  ck_assert_ptr_ne(s, NULL);
}

static void teardown(void) {
  if (s != NULL) {
    stack_destroy(s);
    s = NULL;
  }
}

/* Re-create the fixture stack with a different initial capacity. */
static void reset(size_t cap) {
  stack_destroy(s);
  s = stack_init(cap);
  ck_assert_ptr_ne(s, NULL);
}

/* Push H(0)..H(n-1). The stack may be reallocated, so always keep the
 * returned pointer, as the API documents. */
static void push_n(size_t n) {
  for (size_t i = 0; i < n; i++) {
    stack_t *r = stack_push(s, H(i));
    ck_assert_ptr_ne(r, NULL);
    s = r;
  }
}

/* ------------------------------------------------------------------ */
/* stack_init                                                         */
/* ------------------------------------------------------------------ */

START_TEST(test_init_returns_stack) {
  ck_assert_ptr_ne(s, NULL);
}
END_TEST

START_TEST(test_init_new_stack_is_empty) {
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_init_various_capacities) {
  const size_t caps[] = {1, 2, 16, 1000};
  for (size_t i = 0; i < sizeof caps / sizeof caps[0]; i++) {
    stack_t *t = stack_init(caps[i]);
    ck_assert_ptr_ne(t, NULL);
    ck_assert_uint_eq(stack_stored_cnt(t), 0);
    stack_destroy(t);
  }
}
END_TEST

/* ------------------------------------------------------------------ */
/* stack_push                                                         */
/* ------------------------------------------------------------------ */

START_TEST(test_push_null_stack_returns_null) {
  ck_assert_ptr_eq(stack_push(NULL, H(0)), NULL);
}
END_TEST

START_TEST(test_push_null_htab_is_stored) {
  /* A NULL htab_t* is a valid element. */
  stack_t *r = stack_push(s, NULL);
  ck_assert_ptr_ne(r, NULL);
  s = r;
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_eq(stack_get_top(s), NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 1); /* get_top did not pop */
  /* Popping yields the stored NULL; the count tells it apart from "empty". */
  ck_assert_ptr_eq(stack_pop(s), NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_push_null_htab_between_elements) {
  push_n(2);                 /* H(0), H(1) */
  s = stack_push(s, NULL);
  ck_assert_ptr_ne(s, NULL);
  s = stack_push(s, H(5));
  ck_assert_ptr_ne(s, NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 4);
  ck_assert_ptr_eq(stack_pop(s), H(5));
  ck_assert_ptr_eq(stack_pop(s), NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 2);
  ck_assert_ptr_eq(stack_pop(s), H(1));
  ck_assert_ptr_eq(stack_pop(s), H(0));
}
END_TEST

START_TEST(test_push_null_htab_across_growth) {
  reset(1);
  for (size_t i = 0; i < 10; i++) {
    stack_t *r = stack_push(s, NULL);
    ck_assert_ptr_ne(r, NULL);
    s = r;
  }
  ck_assert_uint_eq(stack_stored_cnt(s), 10);
  for (size_t i = 10; i-- > 0;) {
    ck_assert_ptr_eq(stack_pop(s), NULL);
    ck_assert_uint_eq(stack_stored_cnt(s), i);
  }
}
END_TEST

START_TEST(test_push_single_element) {
  stack_t *r = stack_push(s, H(0));
  ck_assert_ptr_ne(r, NULL);
  s = r;
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_eq(stack_get_top(s), H(0));
}
END_TEST

START_TEST(test_push_up_to_initial_capacity) {
  push_n(INIT_CAP);
  ck_assert_uint_eq(stack_stored_cnt(s), INIT_CAP);
  ck_assert_ptr_eq(stack_get_top(s), H(INIT_CAP - 1));
}
END_TEST

START_TEST(test_push_one_past_initial_capacity) {
  push_n(INIT_CAP + 1);
  ck_assert_uint_eq(stack_stored_cnt(s), INIT_CAP + 1);
  ck_assert_ptr_eq(stack_get_top(s), H(INIT_CAP));
}
END_TEST

START_TEST(test_push_growth_preserves_all_elements_in_order) {
  /* Regression: automatic growth must not lose or reorder elements. */
  reset(1);
  const size_t n = 100;
  push_n(n);
  ck_assert_uint_eq(stack_stored_cnt(s), n);
  for (size_t i = n; i-- > 0;) {
    ck_assert_ptr_eq(stack_pop(s), H(i));
  }
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_push_many_doublings) {
  /* Regression: repeated doubling stays consistent (1 -> 2 -> 4 -> ...). */
  reset(1);
  const size_t n = 5000;
  push_n(n);
  ck_assert_uint_eq(stack_stored_cnt(s), n);
  ck_assert_ptr_eq(stack_get_top(s), H(n - 1));
}
END_TEST

START_TEST(test_push_same_pointer_twice) {
  push_n(1);
  s = stack_push(s, H(0));
  ck_assert_ptr_ne(s, NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 2);
  ck_assert_ptr_eq(stack_pop(s), H(0));
  ck_assert_ptr_eq(stack_pop(s), H(0));
}
END_TEST

/* ------------------------------------------------------------------ */
/* stack_get_top                                                      */
/* ------------------------------------------------------------------ */

START_TEST(test_get_top_returns_last_pushed) {
  push_n(3);
  ck_assert_ptr_eq(stack_get_top(s), H(2));
}
END_TEST

START_TEST(test_get_top_does_not_pop) {
  push_n(3);
  ck_assert_ptr_eq(stack_get_top(s), H(2));
  ck_assert_ptr_eq(stack_get_top(s), H(2));
  ck_assert_uint_eq(stack_stored_cnt(s), 3);
}
END_TEST

START_TEST(test_get_top_after_pop_returns_previous) {
  push_n(3);
  (void)stack_pop(s);
  ck_assert_ptr_eq(stack_get_top(s), H(1));
}
END_TEST

/* ------------------------------------------------------------------ */
/* stack_pop                                                          */
/* ------------------------------------------------------------------ */

START_TEST(test_pop_null_stack_returns_null) {
  ck_assert_ptr_eq(stack_pop(NULL), NULL);
}
END_TEST

START_TEST(test_pop_empty_stack_returns_null) {
  ck_assert_ptr_eq(stack_pop(s), NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_pop_single_element_returns_it) {
  /* Regression: popping must return the element that was on top. */
  push_n(1);
  ck_assert_ptr_eq(stack_pop(s), H(0));
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_pop_decrements_count) {
  push_n(3);
  (void)stack_pop(s);
  ck_assert_uint_eq(stack_stored_cnt(s), 2);
  (void)stack_pop(s);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
}
END_TEST

START_TEST(test_pop_is_lifo) {
  push_n(INIT_CAP);
  for (size_t i = INIT_CAP; i-- > 0;) {
    ck_assert_ptr_eq(stack_pop(s), H(i));
  }
}
END_TEST

START_TEST(test_pop_past_empty_keeps_returning_null) {
  /* Regression: popping an empty stack must not underflow the counter. */
  push_n(2);
  (void)stack_pop(s);
  (void)stack_pop(s);
  for (int i = 0; i < 3; i++) {
    ck_assert_ptr_eq(stack_pop(s), NULL);
    ck_assert_uint_eq(stack_stored_cnt(s), 0);
  }
  /* Stack is still usable afterwards. */
  push_n(1);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_eq(stack_pop(s), H(0));
}
END_TEST

START_TEST(test_push_pop_interleaved) {
  s = stack_push(s, H(10));
  s = stack_push(s, H(11));
  ck_assert_ptr_eq(stack_pop(s), H(11));
  s = stack_push(s, H(12));
  ck_assert_ptr_eq(stack_pop(s), H(12));
  ck_assert_ptr_eq(stack_pop(s), H(10));
  ck_assert_ptr_eq(stack_pop(s), NULL);
}
END_TEST

START_TEST(test_pop_then_push_across_growth_boundary) {
  reset(2);
  push_n(2);
  (void)stack_pop(s);
  push_n(1); /* pushes H(0) again, back at capacity */
  s = stack_push(s, H(7)); /* triggers growth */
  ck_assert_ptr_ne(s, NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 3);
  ck_assert_ptr_eq(stack_pop(s), H(7));
  ck_assert_ptr_eq(stack_pop(s), H(0));
  ck_assert_ptr_eq(stack_pop(s), H(0));
}
END_TEST

/* ------------------------------------------------------------------ */
/* stack_stored_cnt                                                   */
/* ------------------------------------------------------------------ */

START_TEST(test_cnt_tracks_pushes_and_pops) {
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
  push_n(1);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  push_n(1);
  ck_assert_uint_eq(stack_stored_cnt(s), 2);
  (void)stack_pop(s);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
}
END_TEST

START_TEST(test_cnt_unchanged_by_push_to_null_stack) {
  push_n(1);
  (void)stack_push(NULL, H(1));
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
}
END_TEST

/* ------------------------------------------------------------------ */
/* stack_destroy                                                      */
/* ------------------------------------------------------------------ */

START_TEST(test_destroy_does_not_free_elements) {
  /* Elements are heap objects owned by the caller. If destroy freed them,
   * the accesses / free() below would be a use-after-free / double free
   * (caught by ASan in the provided Makefile). */
  enum { N = 3 };
  char *items[N];
  for (int i = 0; i < N; i++) {
    items[i] = malloc(16);
    ck_assert_ptr_ne(items[i], NULL);
    items[i][0] = (char)('a' + i);
    s = stack_push(s, (htab_t *)items[i]);
    ck_assert_ptr_ne(s, NULL);
  }

  stack_destroy(s);
  s = NULL;

  for (int i = 0; i < N; i++) {
    ck_assert_int_eq(items[i][0], 'a' + i);
    free(items[i]);
  }
}
END_TEST

START_TEST(test_destroy_empty_stack) {
  reset(1);
  stack_destroy(s);
  s = NULL;
}
END_TEST

START_TEST(test_destroy_after_growth) {
  reset(1);
  push_n(64);
  stack_destroy(s);
  s = NULL;
}
END_TEST

/* ------------------------------------------------------------------ */
/* Suite                                                              */
/* ------------------------------------------------------------------ */

static TCase *make_tc(const char *name) {
  TCase *tc = tcase_create(name);
  tcase_add_checked_fixture(tc, setup, teardown);
  return tc;
}

static Suite *stack_suite(void) {
  Suite *su = suite_create("stack");
  TCase *tc;

  tc = make_tc("init");
  tcase_add_test(tc, test_init_returns_stack);
  tcase_add_test(tc, test_init_new_stack_is_empty);
  tcase_add_test(tc, test_init_various_capacities);
  suite_add_tcase(su, tc);

  tc = make_tc("push");
  tcase_add_test(tc, test_push_null_stack_returns_null);
  tcase_add_test(tc, test_push_null_htab_is_stored);
  tcase_add_test(tc, test_push_null_htab_between_elements);
  tcase_add_test(tc, test_push_null_htab_across_growth);
  tcase_add_test(tc, test_push_single_element);
  tcase_add_test(tc, test_push_up_to_initial_capacity);
  tcase_add_test(tc, test_push_one_past_initial_capacity);
  tcase_add_test(tc, test_push_growth_preserves_all_elements_in_order);
  tcase_add_test(tc, test_push_many_doublings);
  tcase_add_test(tc, test_push_same_pointer_twice);
  suite_add_tcase(su, tc);

  tc = make_tc("get_top");
  tcase_add_test(tc, test_get_top_returns_last_pushed);
  tcase_add_test(tc, test_get_top_does_not_pop);
  tcase_add_test(tc, test_get_top_after_pop_returns_previous);
  suite_add_tcase(su, tc);

  tc = make_tc("pop");
  tcase_add_test(tc, test_pop_null_stack_returns_null);
  tcase_add_test(tc, test_pop_empty_stack_returns_null);
  tcase_add_test(tc, test_pop_single_element_returns_it);
  tcase_add_test(tc, test_pop_decrements_count);
  tcase_add_test(tc, test_pop_is_lifo);
  tcase_add_test(tc, test_pop_past_empty_keeps_returning_null);
  tcase_add_test(tc, test_push_pop_interleaved);
  tcase_add_test(tc, test_pop_then_push_across_growth_boundary);
  suite_add_tcase(su, tc);

  tc = make_tc("stored_cnt");
  tcase_add_test(tc, test_cnt_tracks_pushes_and_pops);
  tcase_add_test(tc, test_cnt_unchanged_by_push_to_null_stack);
  suite_add_tcase(su, tc);

  tc = make_tc("destroy");
  tcase_add_test(tc, test_destroy_does_not_free_elements);
  tcase_add_test(tc, test_destroy_empty_stack);
  tcase_add_test(tc, test_destroy_after_growth);
  suite_add_tcase(su, tc);

  return su;
}

int main(void) {
  SRunner *sr = srunner_create(stack_suite());
  srunner_run_all(sr, CK_NORMAL);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

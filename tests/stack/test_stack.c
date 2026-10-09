// Tests for the stack module (public API only: stack.h).
// Build & run: see Makefile in this directory.

#include <check.h>
#include <stdlib.h>

#include "stack.h"

/* ------------------------------------------------------------------ */
/* Fixture: a fresh stack with a small initial capacity (4)            */
/* ------------------------------------------------------------------ */

#define INIT_CAP 4

static stack_t *s;

static void setup(void) {
  s = stack_init(INIT_CAP);
  ck_assert_ptr_nonnull(s);
}

static void teardown(void) {
  stack_destroy(s);
  s = NULL;
}

/* Values to push; the stack stores pointers, never copies or frees them. */
static int vals[1000];

/* ================================================================== */
/* Initialization                                                      */
/* ================================================================== */

START_TEST(test_init_returns_non_null) {
  stack_t *tmp = stack_init(8);
  ck_assert_ptr_nonnull(tmp);
  stack_destroy(tmp);
}
END_TEST

START_TEST(test_init_is_empty) {
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
  ck_assert_ptr_null(stack_get_top(s));
  ck_assert_ptr_null(stack_pop(s));
}
END_TEST

START_TEST(test_init_capacity_one) {
  stack_t *tmp = stack_init(1);
  ck_assert_ptr_nonnull(tmp);
  ck_assert_uint_eq(stack_stored_cnt(tmp), 0);
  stack_destroy(tmp);
}
END_TEST

START_TEST(test_two_stacks_are_independent) {
  stack_t *other = stack_init(INIT_CAP);
  ck_assert_ptr_nonnull(other);

  stack_push(s, &vals[0]);
  stack_push(other, &vals[1]);
  stack_push(other, &vals[2]);

  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_uint_eq(stack_stored_cnt(other), 2);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
  ck_assert_ptr_eq(stack_pop(other), &vals[2]);

  stack_destroy(other);
}
END_TEST

/* ================================================================== */
/* Push / pop / get_top: normal behaviour                              */
/* ================================================================== */

START_TEST(test_push_one_then_pop) {
  stack_push(s, &vals[0]);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_lifo_order) {
  for (int i = 0; i < 3; i++) {
    stack_push(s, &vals[i]);
  }
  ck_assert_ptr_eq(stack_pop(s), &vals[2]);
  ck_assert_ptr_eq(stack_pop(s), &vals[1]);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
}
END_TEST

START_TEST(test_get_top_returns_last_pushed) {
  stack_push(s, &vals[0]);
  ck_assert_ptr_eq(stack_get_top(s), &vals[0]);
  stack_push(s, &vals[1]);
  ck_assert_ptr_eq(stack_get_top(s), &vals[1]);
}
END_TEST

START_TEST(test_get_top_does_not_remove) {
  stack_push(s, &vals[0]);
  stack_push(s, &vals[1]);

  ck_assert_ptr_eq(stack_get_top(s), &vals[1]);
  ck_assert_ptr_eq(stack_get_top(s), &vals[1]);
  ck_assert_uint_eq(stack_stored_cnt(s), 2);
}
END_TEST

START_TEST(test_get_top_after_pop_shows_previous) {
  stack_push(s, &vals[0]);
  stack_push(s, &vals[1]);
  (void)stack_pop(s);
  ck_assert_ptr_eq(stack_get_top(s), &vals[0]);
}
END_TEST

START_TEST(test_stored_cnt_tracks_push_and_pop) {
  for (size_t i = 0; i < 3; i++) {
    stack_push(s, &vals[i]);
    ck_assert_uint_eq(stack_stored_cnt(s), i + 1);
  }
  for (size_t i = 3; i > 0; i--) {
    (void)stack_pop(s);
    ck_assert_uint_eq(stack_stored_cnt(s), i - 1);
  }
}
END_TEST

START_TEST(test_interleaved_push_pop) {
  stack_push(s, &vals[0]);
  stack_push(s, &vals[1]);
  ck_assert_ptr_eq(stack_pop(s), &vals[1]);
  stack_push(s, &vals[2]);
  stack_push(s, &vals[3]);
  ck_assert_ptr_eq(stack_pop(s), &vals[3]);
  ck_assert_ptr_eq(stack_pop(s), &vals[2]);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_same_pointer_pushed_twice) {
  stack_push(s, &vals[0]);
  stack_push(s, &vals[0]);
  ck_assert_uint_eq(stack_stored_cnt(s), 2);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
}
END_TEST

START_TEST(test_stack_does_not_modify_pointed_values) {
  int a = 42, b = -7;
  stack_push(s, &a);
  stack_push(s, &b);
  (void)stack_pop(s);
  (void)stack_pop(s);
  stack_destroy(s); /* "doesn't free elements" -> a and b must stay valid */
  s = stack_init(INIT_CAP); /* keep teardown valid */
  ck_assert_int_eq(a, 42);
  ck_assert_int_eq(b, -7);
}
END_TEST

/* ================================================================== */
/* Edge cases: empty stack, NULL values                                */
/* ================================================================== */

START_TEST(test_pop_empty_returns_null) {
  ck_assert_ptr_null(stack_pop(s));
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_get_top_empty_returns_null) {
  ck_assert_ptr_null(stack_get_top(s));
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_pop_after_draining_returns_null) {
  stack_push(s, &vals[0]);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
  ck_assert_ptr_null(stack_pop(s));
  ck_assert_ptr_null(stack_get_top(s));
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

/* Regression: popping an empty stack must not corrupt the element counter
 * (e.g. size_t underflow) -- the stack must stay fully usable afterwards. */
START_TEST(test_repeated_pop_on_empty_then_push) {
  for (int i = 0; i < 10; i++) {
    ck_assert_ptr_null(stack_pop(s));
  }
  ck_assert_uint_eq(stack_stored_cnt(s), 0);

  stack_push(s, &vals[0]);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_eq(stack_get_top(s), &vals[0]);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
}
END_TEST

/* Documented: NULL on top -> get_top/pop return NULL. The NULL is still a
 * stored element, so it is expected to be counted (it was pushed). */
START_TEST(test_push_null_value_is_stored) {
  stack_push(s, NULL);
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_null(stack_get_top(s));
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_null(stack_pop(s));
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_null_between_values_keeps_order) {
  stack_push(s, &vals[0]);
  stack_push(s, NULL);
  stack_push(s, &vals[1]);

  ck_assert_ptr_eq(stack_pop(s), &vals[1]);
  ck_assert_ptr_null(stack_pop(s));
  ck_assert_uint_eq(stack_stored_cnt(s), 1);
  ck_assert_ptr_eq(stack_pop(s), &vals[0]);
}
END_TEST

/* ================================================================== */
/* Automatic growth ("doubled automatically when full")                */
/* ================================================================== */

START_TEST(test_push_exactly_to_capacity) {
  for (int i = 0; i < INIT_CAP; i++) {
    stack_push(s, &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(s), INIT_CAP);
  ck_assert_ptr_eq(stack_get_top(s), &vals[INIT_CAP - 1]);
}
END_TEST

START_TEST(test_push_one_past_capacity) {
  for (int i = 0; i <= INIT_CAP; i++) {
    stack_push(s, &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(s), INIT_CAP + 1);
  ck_assert_ptr_eq(stack_get_top(s), &vals[INIT_CAP]);
}
END_TEST

/* Regression: growth must preserve every previously stored element. */
START_TEST(test_growth_preserves_all_elements_in_order) {
  const int n = 100; /* forces several doublings from capacity 4 */
  for (int i = 0; i < n; i++) {
    stack_push(s, &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(s), (size_t)n);

  for (int i = n - 1; i >= 0; i--) {
    ck_assert_ptr_eq(stack_pop(s), &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_growth_from_capacity_one) {
  stack_t *tmp = stack_init(1);
  ck_assert_ptr_nonnull(tmp);
  for (int i = 0; i < 50; i++) {
    stack_push(tmp, &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(tmp), 50);
  for (int i = 49; i >= 0; i--) {
    ck_assert_ptr_eq(stack_pop(tmp), &vals[i]);
  }
  stack_destroy(tmp);
}
END_TEST

START_TEST(test_push_pop_across_growth_boundary) {
  /* hover around the capacity boundary: grow, shrink, grow again */
  for (int i = 0; i < INIT_CAP; i++) {
    stack_push(s, &vals[i]);
  }
  stack_push(s, &vals[INIT_CAP]);           /* triggers growth */
  ck_assert_ptr_eq(stack_pop(s), &vals[INIT_CAP]);
  stack_push(s, &vals[INIT_CAP + 1]);
  stack_push(s, &vals[INIT_CAP + 2]);
  ck_assert_ptr_eq(stack_pop(s), &vals[INIT_CAP + 2]);
  ck_assert_ptr_eq(stack_pop(s), &vals[INIT_CAP + 1]);
  for (int i = INIT_CAP - 1; i >= 0; i--) {
    ck_assert_ptr_eq(stack_pop(s), &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_many_elements) {
  const int n = 1000;
  for (int i = 0; i < n; i++) {
    stack_push(s, &vals[i]);
  }
  ck_assert_uint_eq(stack_stored_cnt(s), (size_t)n);
  for (int i = n - 1; i >= 0; i--) {
    ck_assert_ptr_eq(stack_pop(s), &vals[i]);
  }
}
END_TEST

START_TEST(test_reuse_after_full_drain) {
  for (int round = 0; round < 3; round++) {
    for (int i = 0; i < 20; i++) {
      stack_push(s, &vals[i]);
    }
    for (int i = 19; i >= 0; i--) {
      ck_assert_ptr_eq(stack_pop(s), &vals[i]);
    }
    ck_assert_uint_eq(stack_stored_cnt(s), 0);
    ck_assert_ptr_null(stack_pop(s));
  }
}
END_TEST

/* ================================================================== */
/* Invalid input: NULL stack pointer                                   */
/* NOTE: the header does not document NULL-stack handling. These tests */
/* only assert "does not crash" and the neutral return value the       */
/* implementation guards for. Drop this suite if you don't want to     */
/* commit to that contract.                                            */
/* ================================================================== */

START_TEST(test_null_stack_get_top) {
  ck_assert_ptr_null(stack_get_top(NULL));
}
END_TEST

START_TEST(test_null_stack_pop) {
  ck_assert_ptr_null(stack_pop(NULL));
}
END_TEST

START_TEST(test_null_stack_stored_cnt) {
  ck_assert_uint_eq(stack_stored_cnt(NULL), 0);
}
END_TEST

START_TEST(test_null_stack_push_does_not_crash) {
  stack_push(NULL, &vals[0]);
}
END_TEST

START_TEST(test_null_stack_destroy_does_not_crash) {
  stack_destroy(NULL);
}
END_TEST

/* ================================================================== */
/* Suite assembly                                                      */
/* ================================================================== */

static Suite *stack_suite(void) {
  Suite *suite = suite_create("stack");

  TCase *tc_init = tcase_create("init");
  tcase_add_checked_fixture(tc_init, setup, teardown);
  tcase_add_test(tc_init, test_init_returns_non_null);
  tcase_add_test(tc_init, test_init_is_empty);
  tcase_add_test(tc_init, test_init_capacity_one);
  tcase_add_test(tc_init, test_two_stacks_are_independent);
  suite_add_tcase(suite, tc_init);

  TCase *tc_basic = tcase_create("push_pop_get_top");
  tcase_add_checked_fixture(tc_basic, setup, teardown);
  tcase_add_test(tc_basic, test_push_one_then_pop);
  tcase_add_test(tc_basic, test_lifo_order);
  tcase_add_test(tc_basic, test_get_top_returns_last_pushed);
  tcase_add_test(tc_basic, test_get_top_does_not_remove);
  tcase_add_test(tc_basic, test_get_top_after_pop_shows_previous);
  tcase_add_test(tc_basic, test_stored_cnt_tracks_push_and_pop);
  tcase_add_test(tc_basic, test_interleaved_push_pop);
  tcase_add_test(tc_basic, test_same_pointer_pushed_twice);
  tcase_add_test(tc_basic, test_stack_does_not_modify_pointed_values);
  suite_add_tcase(suite, tc_basic);

  TCase *tc_edge = tcase_create("edge_cases");
  tcase_add_checked_fixture(tc_edge, setup, teardown);
  tcase_add_test(tc_edge, test_pop_empty_returns_null);
  tcase_add_test(tc_edge, test_get_top_empty_returns_null);
  tcase_add_test(tc_edge, test_pop_after_draining_returns_null);
  tcase_add_test(tc_edge, test_repeated_pop_on_empty_then_push);
  tcase_add_test(tc_edge, test_push_null_value_is_stored);
  tcase_add_test(tc_edge, test_null_between_values_keeps_order);
  suite_add_tcase(suite, tc_edge);

  TCase *tc_growth = tcase_create("growth");
  tcase_add_checked_fixture(tc_growth, setup, teardown);
  tcase_add_test(tc_growth, test_push_exactly_to_capacity);
  tcase_add_test(tc_growth, test_push_one_past_capacity);
  tcase_add_test(tc_growth, test_growth_preserves_all_elements_in_order);
  tcase_add_test(tc_growth, test_growth_from_capacity_one);
  tcase_add_test(tc_growth, test_push_pop_across_growth_boundary);
  tcase_add_test(tc_growth, test_many_elements);
  tcase_add_test(tc_growth, test_reuse_after_full_drain);
  suite_add_tcase(suite, tc_growth);

  TCase *tc_null = tcase_create("null_stack_pointer");
  tcase_add_test(tc_null, test_null_stack_get_top);
  tcase_add_test(tc_null, test_null_stack_pop);
  tcase_add_test(tc_null, test_null_stack_stored_cnt);
  tcase_add_test(tc_null, test_null_stack_push_does_not_crash);
  tcase_add_test(tc_null, test_null_stack_destroy_does_not_crash);
  suite_add_tcase(suite, tc_null);

  return suite;
}

int main(void) {
  SRunner *runner = srunner_create(stack_suite());
  srunner_run_all(runner, CK_NORMAL);
  int failed = srunner_ntests_failed(runner);
  srunner_free(runner);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

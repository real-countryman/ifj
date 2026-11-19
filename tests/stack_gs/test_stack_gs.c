// Tests for the stack module (public API only: stack.h).
// Stack stores grammar_symbol_t BY VALUE; get_top/pop return bool and
// write the symbol to an out parameter.

#include <check.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "stack_gs.h"

/* ------------------------------------------------------------------ */
/* Helpers: build / compare distinct grammar_symbol_t values           */
/* ------------------------------------------------------------------ */
/* grammar_symbol_t is opaque here, so we encode the index i into its
 * bytes. If you want, replace sym()/sym_eq() with versions that use the
 * real fields (e.g. .type). Needs sizeof(grammar_symbol_t) >= 2 bytes
 * for the 1000-element tests to stay distinct. */

static grammar_symbol_t sym(size_t i) {
  grammar_symbol_t g;
  memset(&g, 0, sizeof g);
  size_t n = sizeof i < sizeof g ? sizeof i : sizeof g;
  memcpy(&g, &i, n);
  return g;
}

static bool sym_eq(grammar_symbol_t a, grammar_symbol_t b) {
  return memcmp(&a, &b, sizeof a) == 0;
}

/* pop must succeed and return sym(i) */
static void assert_pop_eq(gs_stack_t *st, size_t i) {
  grammar_symbol_t out = sym(0);
  ck_assert(gs_stack_pop(st, &out));
  ck_assert(sym_eq(out, sym(i)));
}

/* get_top must succeed and return sym(i) */
static void assert_top_eq(gs_stack_t *st, size_t i) {
  grammar_symbol_t out = sym(0);
  ck_assert(gs_stack_get_top(st, &out));
  ck_assert(sym_eq(out, sym(i)));
}

/* ------------------------------------------------------------------ */
/* Fixture: a fresh stack with a small initial capacity (4)            */
/* ------------------------------------------------------------------ */

#define INIT_CAP 4

static gs_stack_t *s;

static void setup(void) {
  s = gs_stack_init(INIT_CAP);
  ck_assert_ptr_nonnull(s);
}

static void teardown(void) {
  gs_stack_destroy(s);
  s = NULL;
}

/* ================================================================== */
/* Initialization                                                      */
/* ================================================================== */

START_TEST(test_init_returns_non_null) {
  gs_stack_t *tmp = gs_stack_init(8);
  ck_assert_ptr_nonnull(tmp);
  gs_stack_destroy(tmp);
}
END_TEST

START_TEST(test_init_zero_capacity_returns_null) {
  ck_assert_ptr_null(gs_stack_init(0));
}
END_TEST

START_TEST(test_init_is_empty) {
  grammar_symbol_t out = sym(77);
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
  ck_assert(!gs_stack_get_top(s, &out));
  ck_assert(!gs_stack_pop(s, &out));
}
END_TEST

START_TEST(test_init_capacity_one) {
  gs_stack_t *tmp = gs_stack_init(1);
  ck_assert_ptr_nonnull(tmp);
  ck_assert_uint_eq(gs_stack_stored_cnt(tmp), 0);
  gs_stack_destroy(tmp);
}
END_TEST

START_TEST(test_two_stacks_are_independent) {
  gs_stack_t *other = gs_stack_init(INIT_CAP);
  ck_assert_ptr_nonnull(other);

  gs_stack_push(s, sym(1));
  gs_stack_push(other, sym(2));
  gs_stack_push(other, sym(3));

  ck_assert_uint_eq(gs_stack_stored_cnt(s), 1);
  ck_assert_uint_eq(gs_stack_stored_cnt(other), 2);
  assert_pop_eq(s, 1);
  assert_pop_eq(other, 3);

  gs_stack_destroy(other);
}
END_TEST

/* ================================================================== */
/* Push / pop / get_top: normal behaviour                              */
/* ================================================================== */

START_TEST(test_push_one_then_pop) {
  gs_stack_push(s, sym(1));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 1);
  assert_pop_eq(s, 1);
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_lifo_order) {
  for (size_t i = 1; i <= 3; i++) {
    gs_stack_push(s, sym(i));
  }
  assert_pop_eq(s, 3);
  assert_pop_eq(s, 2);
  assert_pop_eq(s, 1);
}
END_TEST

START_TEST(test_get_top_returns_last_pushed) {
  gs_stack_push(s, sym(1));
  assert_top_eq(s, 1);
  gs_stack_push(s, sym(2));
  assert_top_eq(s, 2);
}
END_TEST

START_TEST(test_get_top_does_not_remove) {
  gs_stack_push(s, sym(1));
  gs_stack_push(s, sym(2));

  assert_top_eq(s, 2);
  assert_top_eq(s, 2);
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 2);
}
END_TEST

START_TEST(test_get_top_after_pop_shows_previous) {
  gs_stack_push(s, sym(1));
  gs_stack_push(s, sym(2));
  ck_assert(gs_stack_pop(s, NULL));
  assert_top_eq(s, 1);
}
END_TEST

START_TEST(test_stored_cnt_tracks_push_and_pop) {
  for (size_t i = 0; i < 3; i++) {
    gs_stack_push(s, sym(i + 1));
    ck_assert_uint_eq(gs_stack_stored_cnt(s), i + 1);
  }
  for (size_t i = 3; i > 0; i--) {
    ck_assert(gs_stack_pop(s, NULL));
    ck_assert_uint_eq(gs_stack_stored_cnt(s), i - 1);
  }
}
END_TEST

START_TEST(test_interleaved_push_pop) {
  gs_stack_push(s, sym(1));
  gs_stack_push(s, sym(2));
  assert_pop_eq(s, 2);
  gs_stack_push(s, sym(3));
  gs_stack_push(s, sym(4));
  assert_pop_eq(s, 4);
  assert_pop_eq(s, 3);
  assert_pop_eq(s, 1);
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_same_value_pushed_twice) {
  gs_stack_push(s, sym(5));
  gs_stack_push(s, sym(5));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 2);
  assert_pop_eq(s, 5);
  assert_pop_eq(s, 5);
}
END_TEST

/* The symbol is copied: the caller's variable can change afterwards. */
START_TEST(test_push_copies_value) {
  grammar_symbol_t a = sym(10);
  gs_stack_push(s, a);
  a = sym(99); /* modify original after push */
  assert_top_eq(s, 10);
  ck_assert(sym_eq(a, sym(99)));
}
END_TEST

/* ================================================================== */
/* out parameter semantics                                             */
/* ================================================================== */

START_TEST(test_pop_with_null_out_still_pops) {
  gs_stack_push(s, sym(1));
  gs_stack_push(s, sym(2));
  ck_assert(gs_stack_pop(s, NULL));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 1);
  assert_top_eq(s, 1);
}
END_TEST

START_TEST(test_get_top_null_out_returns_false) {
  gs_stack_push(s, sym(1));
  ck_assert(!gs_stack_get_top(s, NULL));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 1);
}
END_TEST

START_TEST(test_get_top_on_empty_leaves_out_untouched) {
  grammar_symbol_t out = sym(123);
  ck_assert(!gs_stack_get_top(s, &out));
  ck_assert(sym_eq(out, sym(123)));
}
END_TEST

START_TEST(test_pop_on_empty_leaves_out_untouched) {
  grammar_symbol_t out = sym(123);
  ck_assert(!gs_stack_pop(s, &out));
  ck_assert(sym_eq(out, sym(123)));
}
END_TEST

/* ================================================================== */
/* Edge cases: empty stack                                             */
/* ================================================================== */

START_TEST(test_pop_empty_returns_false) {
  grammar_symbol_t out;
  ck_assert(!gs_stack_pop(s, &out));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_get_top_empty_returns_false) {
  grammar_symbol_t out;
  ck_assert(!gs_stack_get_top(s, &out));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_pop_after_draining_returns_false) {
  grammar_symbol_t out;
  gs_stack_push(s, sym(1));
  assert_pop_eq(s, 1);
  ck_assert(!gs_stack_pop(s, &out));
  ck_assert(!gs_stack_get_top(s, &out));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

/* Regression: popping an empty stack must not corrupt the counter
 * (e.g. size_t underflow) -- the stack must stay usable afterwards. */
START_TEST(test_repeated_pop_on_empty_then_push) {
  grammar_symbol_t out;
  for (int i = 0; i < 10; i++) {
    ck_assert(!gs_stack_pop(s, &out));
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);

  gs_stack_push(s, sym(1));
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 1);
  assert_top_eq(s, 1);
  assert_pop_eq(s, 1);
}
END_TEST

/* ================================================================== */
/* Automatic growth ("doubled automatically when full")                */
/* ================================================================== */

START_TEST(test_push_exactly_to_capacity) {
  for (size_t i = 0; i < INIT_CAP; i++) {
    gs_stack_push(s, sym(i));
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), INIT_CAP);
  assert_top_eq(s, INIT_CAP - 1);
}
END_TEST

START_TEST(test_push_one_past_capacity) {
  for (size_t i = 0; i <= INIT_CAP; i++) {
    gs_stack_push(s, sym(i));
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), INIT_CAP + 1);
  assert_top_eq(s, INIT_CAP);
}
END_TEST

/* Regression: growth must preserve every previously stored element. */
START_TEST(test_growth_preserves_all_elements_in_order) {
  const size_t n = 100; /* forces several doublings from capacity 4 */
  for (size_t i = 0; i < n; i++) {
    gs_stack_push(s, sym(i));
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), n);

  for (size_t i = n; i > 0; i--) {
    assert_pop_eq(s, i - 1);
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_growth_from_capacity_one) {
  gs_stack_t *tmp = gs_stack_init(1);
  ck_assert_ptr_nonnull(tmp);
  for (size_t i = 0; i < 50; i++) {
    gs_stack_push(tmp, sym(i));
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(tmp), 50);
  for (size_t i = 50; i > 0; i--) {
    assert_pop_eq(tmp, i - 1);
  }
  gs_stack_destroy(tmp);
}
END_TEST

START_TEST(test_push_pop_across_growth_boundary) {
  /* hover around the capacity boundary: grow, shrink, grow again */
  for (size_t i = 0; i < INIT_CAP; i++) {
    gs_stack_push(s, sym(i));
  }
  gs_stack_push(s, sym(INIT_CAP)); /* triggers growth */
  assert_pop_eq(s, INIT_CAP);
  gs_stack_push(s, sym(INIT_CAP + 1));
  gs_stack_push(s, sym(INIT_CAP + 2));
  assert_pop_eq(s, INIT_CAP + 2);
  assert_pop_eq(s, INIT_CAP + 1);
  for (size_t i = INIT_CAP; i > 0; i--) {
    assert_pop_eq(s, i - 1);
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
}
END_TEST

START_TEST(test_many_elements) {
  const size_t n = 1000;
  for (size_t i = 0; i < n; i++) {
    gs_stack_push(s, sym(i));
  }
  ck_assert_uint_eq(gs_stack_stored_cnt(s), n);
  for (size_t i = n; i > 0; i--) {
    assert_pop_eq(s, i - 1);
  }
}
END_TEST

START_TEST(test_reuse_after_full_drain) {
  grammar_symbol_t out;
  for (int round = 0; round < 3; round++) {
    for (size_t i = 0; i < 20; i++) {
      gs_stack_push(s, sym(i));
    }
    for (size_t i = 20; i > 0; i--) {
      assert_pop_eq(s, i - 1);
    }
    ck_assert_uint_eq(gs_stack_stored_cnt(s), 0);
    ck_assert(!gs_stack_pop(s, &out));
  }
}
END_TEST

/* ================================================================== */
/* Invalid input: NULL stack pointer (documented in stack.h)           */
/* ================================================================== */

START_TEST(test_null_stack_get_top) {
  grammar_symbol_t out = sym(123);
  ck_assert(!gs_stack_get_top(NULL, &out));
  ck_assert(sym_eq(out, sym(123)));
}
END_TEST

START_TEST(test_null_stack_pop) {
  grammar_symbol_t out = sym(123);
  ck_assert(!gs_stack_pop(NULL, &out));
  ck_assert(sym_eq(out, sym(123)));
}
END_TEST

START_TEST(test_null_stack_pop_null_out) {
  ck_assert(!gs_stack_pop(NULL, NULL));
}
END_TEST

START_TEST(test_null_stack_stored_cnt) {
  ck_assert_uint_eq(gs_stack_stored_cnt(NULL), 0);
}
END_TEST

START_TEST(test_null_stack_push_does_not_crash) {
  gs_stack_push(NULL, sym(1));
}
END_TEST

START_TEST(test_null_stack_destroy_does_not_crash) {
  gs_stack_destroy(NULL);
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
  tcase_add_test(tc_init, test_init_zero_capacity_returns_null);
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
  tcase_add_test(tc_basic, test_same_value_pushed_twice);
  tcase_add_test(tc_basic, test_push_copies_value);
  suite_add_tcase(suite, tc_basic);

  TCase *tc_out = tcase_create("out_parameter");
  tcase_add_checked_fixture(tc_out, setup, teardown);
  tcase_add_test(tc_out, test_pop_with_null_out_still_pops);
  tcase_add_test(tc_out, test_get_top_null_out_returns_false);
  tcase_add_test(tc_out, test_get_top_on_empty_leaves_out_untouched);
  tcase_add_test(tc_out, test_pop_on_empty_leaves_out_untouched);
  suite_add_tcase(suite, tc_out);

  TCase *tc_edge = tcase_create("edge_cases");
  tcase_add_checked_fixture(tc_edge, setup, teardown);
  tcase_add_test(tc_edge, test_pop_empty_returns_false);
  tcase_add_test(tc_edge, test_get_top_empty_returns_false);
  tcase_add_test(tc_edge, test_pop_after_draining_returns_false);
  tcase_add_test(tc_edge, test_repeated_pop_on_empty_then_push);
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
  tcase_add_test(tc_null, test_null_stack_pop_null_out);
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
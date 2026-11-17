/**
 * @file tests/linked_list_params/test_linked_list_params.c
 * @brief Unit tests for src/linked_list/linked_list_params.c (Check framework)
 */
#include <check.h>
#include <stdlib.h>

#include "linked_list/linked_list_params.h"

/* ---------- helpers ---------- */

/* adds one pair of braces with n parameters of the given types */
static void add_braces(parameters_head_t *l, size_t n, const val_type_t *types) {
  insert_braces_last(l);
  for (size_t i = 0; i < n; i++) {
    insert_parameter_last_braces(l, types[i]);
  }
}

static void assert_param(parameters_head_t *l, size_t b, size_t p,
                         val_type_t want) {
  bool exists = false;
  val_type_t got = get_param_at_idxs(l, b, p, &exists);
  ck_assert_msg(exists, "param (%zu, %zu) should exist", b, p);
  ck_assert_int_eq(got, want);
}

static void assert_missing(parameters_head_t *l, size_t b, size_t p) {
  bool exists = true;
  val_type_t got = get_param_at_idxs(l, b, p, &exists);
  ck_assert_msg(!exists, "param (%zu, %zu) should not exist", b, p);
  ck_assert_int_eq(got, UNKNOWN);
}

/* ---------- init ---------- */

START_TEST(init_is_empty) {
  parameters_head_t *l = init_parameters_list();
  ck_assert_ptr_nonnull(l);
  ck_assert_uint_eq(l->braces_cnt, 0);
  ck_assert_ptr_null(l->first);
  ck_assert_ptr_null(l->last);
  free_all(l);
}
END_TEST

START_TEST(init_returns_new_list) {
  parameters_head_t *a = init_parameters_list();
  parameters_head_t *b = init_parameters_list();
  ck_assert_ptr_ne(a, b);
  free_all(a);
  free_all(b);
}
END_TEST

/* ---------- insert_braces_last ---------- */

START_TEST(braces_first) {
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  ck_assert_uint_eq(l->braces_cnt, 1);
  ck_assert_ptr_nonnull(l->first);
  ck_assert_ptr_eq(l->first, l->last);
  ck_assert_uint_eq(l->first->param_cnt, 0);
  ck_assert_ptr_null(l->first->parameters);
  ck_assert_ptr_null(l->first->last);
  ck_assert_ptr_null(l->first->next);
  free_all(l);
}
END_TEST

START_TEST(braces_are_linked_in_order) {
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  param_brace_t *b0 = l->last;
  insert_braces_last(l);
  param_brace_t *b1 = l->last;
  insert_braces_last(l);
  param_brace_t *b2 = l->last;

  ck_assert_uint_eq(l->braces_cnt, 3);
  ck_assert_ptr_eq(l->first, b0);
  ck_assert_ptr_eq(b0->next, b1);
  ck_assert_ptr_eq(b1->next, b2);
  ck_assert_ptr_null(b2->next);
  ck_assert_ptr_eq(l->last, b2);
  free_all(l);
}
END_TEST

START_TEST(braces_null_list) {
  insert_braces_last(NULL); /* must not crash */
}
END_TEST

/* ---------- insert_parameter_last_braces ---------- */

START_TEST(param_without_braces_is_ignored) {
  parameters_head_t *l = init_parameters_list();
  insert_parameter_last_braces(l, VAL_INT);
  ck_assert_uint_eq(l->braces_cnt, 0);
  ck_assert_ptr_null(l->first);
  ck_assert_ptr_null(l->last);
  free_all(l);
}
END_TEST

START_TEST(param_null_list) {
  insert_parameter_last_braces(NULL, VAL_INT); /* must not crash */
}
END_TEST

START_TEST(param_first) {
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  insert_parameter_last_braces(l, VAL_STRING);

  param_brace_t *b = l->first;
  ck_assert_uint_eq(b->param_cnt, 1);
  ck_assert_ptr_nonnull(b->parameters);
  ck_assert_ptr_eq(b->parameters, b->last);
  ck_assert_int_eq(b->parameters->param_type, VAL_STRING);
  ck_assert_ptr_null(b->parameters->next);
  free_all(l);
}
END_TEST

START_TEST(params_are_linked_in_order) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_BOOLEAN};
  add_braces(l, 3, t);

  param_brace_t *b = l->first;
  ck_assert_uint_eq(b->param_cnt, 3);
  param_node_t *p = b->parameters;
  for (size_t i = 0; i < 3; i++) {
    ck_assert_ptr_nonnull(p);
    ck_assert_int_eq(p->param_type, t[i]);
    if (i == 2) {
      ck_assert_ptr_eq(b->last, p);
    }
    p = p->next;
  }
  ck_assert_ptr_null(p);
  free_all(l);
}
END_TEST

START_TEST(params_go_to_last_braces) {
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  insert_parameter_last_braces(l, VAL_INT);
  insert_braces_last(l);
  insert_parameter_last_braces(l, VAL_DOUBLE);
  insert_parameter_last_braces(l, VAL_STRING);

  ck_assert_uint_eq(l->first->param_cnt, 1);
  ck_assert_uint_eq(l->last->param_cnt, 2);
  ck_assert_int_eq(l->first->parameters->param_type, VAL_INT);
  ck_assert_ptr_null(l->first->parameters->next);
  free_all(l);
}
END_TEST

START_TEST(params_all_types) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT,  VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN,
                    VAL_UNIT, UNKNOWN,    VAL_ANY};
  size_t n = sizeof t / sizeof t[0];
  add_braces(l, n, t);
  for (size_t i = 0; i < n; i++) {
    assert_param(l, 0, i, t[i]);
  }
  free_all(l);
}
END_TEST

/* ---------- get_param_at_idxs ---------- */

START_TEST(get_null_list) {
  bool exists = true;
  ck_assert_int_eq(get_param_at_idxs(NULL, 0, 0, &exists), UNKNOWN);
  ck_assert(!exists);
}
END_TEST

START_TEST(get_empty_list) {
  parameters_head_t *l = init_parameters_list();
  assert_missing(l, 0, 0);
  free_all(l);
}
END_TEST

START_TEST(get_empty_braces) {
  /* f() */
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  assert_missing(l, 0, 0);
  free_all(l);
}
END_TEST

START_TEST(get_single) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT};
  add_braces(l, 1, t);
  assert_param(l, 0, 0, VAL_INT);
  free_all(l);
}
END_TEST

START_TEST(get_param_index_equal_to_count) {
  /* off-by-one: index == param_cnt is out of bounds */
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT, VAL_DOUBLE};
  add_braces(l, 2, t);
  assert_missing(l, 0, 2);
  free_all(l);
}
END_TEST

START_TEST(get_braces_index_equal_to_count) {
  /* off-by-one: index == braces_cnt is out of bounds */
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT};
  add_braces(l, 1, t);
  add_braces(l, 1, t);
  assert_missing(l, 2, 0);
  free_all(l);
}
END_TEST

START_TEST(get_far_out_of_bounds) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT};
  add_braces(l, 1, t);
  assert_missing(l, 0, 100);
  assert_missing(l, 100, 0);
  assert_missing(l, (size_t)-1, 0);
  assert_missing(l, 0, (size_t)-1);
  free_all(l);
}
END_TEST

START_TEST(get_multiple_braces) {
  /* f(a: Int, b: Double)()(c: String) */
  parameters_head_t *l = init_parameters_list();
  val_type_t t0[] = {VAL_INT, VAL_DOUBLE};
  val_type_t t2[] = {VAL_STRING};
  add_braces(l, 2, t0);
  add_braces(l, 0, NULL);
  add_braces(l, 1, t2);

  ck_assert_uint_eq(l->braces_cnt, 3);
  assert_param(l, 0, 0, VAL_INT);
  assert_param(l, 0, 1, VAL_DOUBLE);
  assert_missing(l, 0, 2);
  assert_missing(l, 1, 0);
  assert_param(l, 2, 0, VAL_STRING);
  assert_missing(l, 2, 1);
  assert_missing(l, 3, 0);
  free_all(l);
}
END_TEST

START_TEST(get_does_not_change_list) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT, VAL_DOUBLE};
  add_braces(l, 2, t);
  bool exists;
  get_param_at_idxs(l, 0, 1, &exists);
  get_param_at_idxs(l, 5, 5, &exists);
  ck_assert_uint_eq(l->braces_cnt, 1);
  ck_assert_uint_eq(l->first->param_cnt, 2);
  assert_param(l, 0, 0, VAL_INT);
  assert_param(l, 0, 1, VAL_DOUBLE);
  free_all(l);
}
END_TEST

START_TEST(get_many) {
  enum { BRACES = 50, PARAMS = 50 };
  val_type_t cycle[] = {VAL_INT, VAL_DOUBLE, VAL_STRING, VAL_BOOLEAN};
  parameters_head_t *l = init_parameters_list();
  for (size_t b = 0; b < BRACES; b++) {
    insert_braces_last(l);
    for (size_t p = 0; p < PARAMS; p++) {
      insert_parameter_last_braces(l, cycle[(b + p) % 4]);
    }
  }
  ck_assert_uint_eq(l->braces_cnt, BRACES);
  for (size_t b = 0; b < BRACES; b++) {
    for (size_t p = 0; p < PARAMS; p++) {
      assert_param(l, b, p, cycle[(b + p) % 4]);
    }
    assert_missing(l, b, PARAMS);
  }
  assert_missing(l, BRACES, 0);
  free_all(l);
}
END_TEST

/* ---------- get_all_params_count ---------- */

START_TEST(count_null) { ck_assert_int_eq(get_all_params_count(NULL), 0); }
END_TEST

START_TEST(count_empty_list) {
  parameters_head_t *l = init_parameters_list();
  ck_assert_int_eq(get_all_params_count(l), 0);
  free_all(l);
}
END_TEST

START_TEST(count_empty_braces) {
  /* f()() */
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  insert_braces_last(l);
  ck_assert_int_eq(get_all_params_count(l), 0);
  free_all(l);
}
END_TEST

START_TEST(count_one_braces) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_STRING};
  add_braces(l, 3, t);
  ck_assert_int_eq(get_all_params_count(l), 3);
  free_all(l);
}
END_TEST

START_TEST(count_multiple_braces) {
  /* f(Int, Double)()(String) */
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT, VAL_DOUBLE};
  add_braces(l, 2, t);
  add_braces(l, 0, NULL);
  add_braces(l, 1, t);
  ck_assert_int_eq(get_all_params_count(l), 3);
  free_all(l);
}
END_TEST

START_TEST(count_ignored_param_not_counted) {
  parameters_head_t *l = init_parameters_list();
  insert_parameter_last_braces(l, VAL_INT); /* no braces yet -> ignored */
  ck_assert_int_eq(get_all_params_count(l), 0);
  free_all(l);
}
END_TEST

START_TEST(count_many) {
  parameters_head_t *l = init_parameters_list();
  for (int b = 0; b < 20; b++) {
    insert_braces_last(l);
    for (int p = 0; p < b; p++) {
      insert_parameter_last_braces(l, VAL_INT);
    }
  }
  ck_assert_int_eq(get_all_params_count(l), 190); /* 0 + 1 + ... + 19 */
  free_all(l);
}
END_TEST

/* ---------- free_all (leaks are checked by make memcheck / SAN=1) ---------- */

START_TEST(free_null) { free_all(NULL); }
END_TEST

START_TEST(free_empty) { free_all(init_parameters_list()); }
END_TEST

START_TEST(free_empty_braces) {
  parameters_head_t *l = init_parameters_list();
  insert_braces_last(l);
  insert_braces_last(l);
  free_all(l);
}
END_TEST

START_TEST(free_full) {
  parameters_head_t *l = init_parameters_list();
  val_type_t t[] = {VAL_INT, VAL_DOUBLE, VAL_STRING};
  add_braces(l, 3, t);
  add_braces(l, 0, NULL);
  add_braces(l, 1, t);
  free_all(l);
}
END_TEST

/* ---------- suite ---------- */

static Suite *list_suite(void) {
  Suite *s = suite_create("linked_list_params");
  TCase *tc;

  tc = tcase_create("init");
  tcase_add_test(tc, init_is_empty);
  tcase_add_test(tc, init_returns_new_list);
  suite_add_tcase(s, tc);

  tc = tcase_create("insert_braces");
  tcase_add_test(tc, braces_first);
  tcase_add_test(tc, braces_are_linked_in_order);
  tcase_add_test(tc, braces_null_list);
  suite_add_tcase(s, tc);

  tc = tcase_create("insert_param");
  tcase_add_test(tc, param_without_braces_is_ignored);
  tcase_add_test(tc, param_null_list);
  tcase_add_test(tc, param_first);
  tcase_add_test(tc, params_are_linked_in_order);
  tcase_add_test(tc, params_go_to_last_braces);
  tcase_add_test(tc, params_all_types);
  suite_add_tcase(s, tc);

  tc = tcase_create("get");
  tcase_add_test(tc, get_null_list);
  tcase_add_test(tc, get_empty_list);
  tcase_add_test(tc, get_empty_braces);
  tcase_add_test(tc, get_single);
  tcase_add_test(tc, get_param_index_equal_to_count);
  tcase_add_test(tc, get_braces_index_equal_to_count);
  tcase_add_test(tc, get_far_out_of_bounds);
  tcase_add_test(tc, get_multiple_braces);
  tcase_add_test(tc, get_does_not_change_list);
  tcase_add_test(tc, get_many);
  suite_add_tcase(s, tc);

  tc = tcase_create("count");
  tcase_add_test(tc, count_null);
  tcase_add_test(tc, count_empty_list);
  tcase_add_test(tc, count_empty_braces);
  tcase_add_test(tc, count_one_braces);
  tcase_add_test(tc, count_multiple_braces);
  tcase_add_test(tc, count_ignored_param_not_counted);
  tcase_add_test(tc, count_many);
  suite_add_tcase(s, tc);

  tc = tcase_create("free");
  tcase_add_test(tc, free_null);
  tcase_add_test(tc, free_empty);
  tcase_add_test(tc, free_empty_braces);
  tcase_add_test(tc, free_full);
  suite_add_tcase(s, tc);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(list_suite());
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

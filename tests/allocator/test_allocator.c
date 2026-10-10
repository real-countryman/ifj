/**
 * @file test_allocator.c
 * @brief Unit tests for src/global_utils/allocator (Check framework)
 *
 * Only the public API from allocator.h is exercised. The node_t / alloc_list_t
 * structures are public in the header, so the list is inspected by walking
 * `first` / `next_ptr`, which is documented behavior ("always inserted before
 * first node").
 *
 * Memory-correctness (leaks, double free, use after free) is verified by
 * running the suite under AddressSanitizer / Valgrind (see Makefile).
 */

#include <check.h>
#include <stdlib.h>
#include <stdio.h>

#include "allocator.h"

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static alloc_list_t *list;

/* Allocates a small heap block the list (or the test) can own. */
static int *new_block(int value)
{
    int *p = malloc(sizeof *p);
    ck_assert_ptr_nonnull(p);
    *p = value;
    return p;
}

static size_t list_length(const alloc_list_t *l)
{
    size_t n = 0;
    for (const node_t *c = l->first; c != NULL; c = c->next_ptr)
        n++;
    return n;
}

/* Returns the index-th node (0 == first) or NULL. */
static node_t *list_at(const alloc_list_t *l, size_t index)
{
    node_t *c = l->first;
    while (c != NULL && index-- > 0)
        c = c->next_ptr;
    return c;
}

/* Inserts 3 fresh blocks; list order afterwards is c, b, a. */
static void fill3(int **a, int **b, int **c)
{
    *a = new_block(1);
    *b = new_block(2);
    *c = new_block(3);
    ck_assert_ptr_nonnull(insert_alloc_list(*a, list));
    ck_assert_ptr_nonnull(insert_alloc_list(*b, list));
    ck_assert_ptr_nonnull(insert_alloc_list(*c, list));
}

/* ------------------------------------------------------------------ */
/* Fixtures                                                            */
/* ------------------------------------------------------------------ */

static void setup(void)
{
    list = init_alloc_list();
    ck_assert_ptr_nonnull(list);
}

static void teardown(void)
{
    if (list != NULL) {
        ck_assert_int_eq(free_all(list), EXIT_SUCCESS);
        list = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* init_alloc_list                                                     */
/* ------------------------------------------------------------------ */

START_TEST(test_init_returns_empty_list)
{
    ck_assert_ptr_nonnull(list);
    ck_assert_ptr_null(list->first);
}
END_TEST

START_TEST(test_init_returns_independent_lists)
{
    alloc_list_t *other = init_alloc_list();
    ck_assert_ptr_nonnull(other);
    ck_assert_ptr_ne(other, list);

    int *p = new_block(7);
    ck_assert_ptr_nonnull(insert_alloc_list(p, list));
    ck_assert_ptr_null(other->first); /* other list unaffected */

    ck_assert_int_eq(free_all(other), EXIT_SUCCESS);
}
END_TEST

/* ------------------------------------------------------------------ */
/* insert_alloc_list                                                   */
/* ------------------------------------------------------------------ */

START_TEST(test_insert_into_empty_list)
{
    int *p = new_block(42);
    node_t *n = insert_alloc_list(p, list);

    ck_assert_ptr_nonnull(n);
    ck_assert_ptr_eq(n->ptr, p);
    ck_assert_ptr_null(n->next_ptr);
    ck_assert_ptr_eq(list->first, n);
}
END_TEST

START_TEST(test_insert_places_new_node_before_first)
{
    int *a = new_block(1);
    int *b = new_block(2);

    node_t *na = insert_alloc_list(a, list);
    node_t *nb = insert_alloc_list(b, list);

    ck_assert_ptr_nonnull(na);
    ck_assert_ptr_nonnull(nb);
    ck_assert_ptr_eq(list->first, nb);
    ck_assert_ptr_eq(nb->next_ptr, na);
    ck_assert_ptr_null(na->next_ptr);
    ck_assert_uint_eq(list_length(list), 2);
}
END_TEST

START_TEST(test_insert_many_keeps_reverse_insertion_order)
{
    enum { N = 1000 };
    int *blocks[N];

    for (int i = 0; i < N; i++) {
        blocks[i] = new_block(i);
        ck_assert_ptr_nonnull(insert_alloc_list(blocks[i], list));
    }

    ck_assert_uint_eq(list_length(list), N);
    for (int i = 0; i < N; i++)
        ck_assert_ptr_eq(list_at(list, (size_t)i)->ptr, blocks[N - 1 - i]);
}
END_TEST

/* Regression: NULL list must be rejected, not dereferenced. */
START_TEST(test_insert_null_list_returns_null)
{
    int *p = new_block(1);
    ck_assert_ptr_null(insert_alloc_list(p, NULL));
    free(p); /* ownership was not taken */
}
END_TEST

/* ------------------------------------------------------------------ */
/* free_all                                                            */
/* ------------------------------------------------------------------ */

START_TEST(test_free_all_null_list_fails)
{
    ck_assert_int_eq(free_all(NULL), EXIT_FAILURE);
}
END_TEST

START_TEST(test_free_all_empty_list_succeeds)
{
    ck_assert_int_eq(free_all(list), EXIT_SUCCESS);
    list = NULL; /* already freed, skip teardown */
}
END_TEST

START_TEST(test_free_all_populated_list_succeeds)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(free_all(list), EXIT_SUCCESS);
    list = NULL;
    /* leaks / double frees are detected by ASan / Valgrind */
}
END_TEST

/* Regression: pointers removed from the list must not be freed again. */
START_TEST(test_free_all_after_remove_does_not_touch_removed_ptr)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(remove_ptr(list, b), EXIT_SUCCESS);
    free(b); /* caller owns it now */

    ck_assert_int_eq(free_all(list), EXIT_SUCCESS);
    list = NULL;
}
END_TEST

/* Regression: pointers replaced via update must free the new one only. */
START_TEST(test_free_all_after_update_frees_new_ptr)
{
    int *a = new_block(1);
    int *replacement = new_block(99);
    ck_assert_ptr_nonnull(insert_alloc_list(a, list));

    ck_assert_int_eq(update_alloc_ptr(list, a, replacement), EXIT_SUCCESS);
    free(a); /* caller owns the old pointer */

    ck_assert_int_eq(free_all(list), EXIT_SUCCESS);
    list = NULL;
}
END_TEST

/* ------------------------------------------------------------------ */
/* update_alloc_ptr                                                    */
/* ------------------------------------------------------------------ */

START_TEST(test_update_null_list_fails)
{
    int *a = new_block(1);
    int *b = new_block(2);
    ck_assert_int_eq(update_alloc_ptr(NULL, a, b), EXIT_FAILURE);
    free(a);
    free(b);
}
END_TEST

START_TEST(test_update_on_empty_list_fails)
{
    int *a = new_block(1);
    int *b = new_block(2);
    ck_assert_int_eq(update_alloc_ptr(list, a, b), EXIT_FAILURE);
    ck_assert_ptr_null(list->first);
    free(a);
    free(b);
}
END_TEST

START_TEST(test_update_unknown_ptr_fails_and_leaves_list_unchanged)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);
    int *stranger = new_block(0);
    int *replacement = new_block(0);

    ck_assert_int_eq(update_alloc_ptr(list, stranger, replacement), EXIT_FAILURE);

    ck_assert_uint_eq(list_length(list), 3);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, b);
    ck_assert_ptr_eq(list_at(list, 2)->ptr, a);

    free(stranger);
    free(replacement);
}
END_TEST

START_TEST(test_update_first_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);
    int *n = new_block(10);

    ck_assert_int_eq(update_alloc_ptr(list, c, n), EXIT_SUCCESS);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, n);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, b);
    ck_assert_ptr_eq(list_at(list, 2)->ptr, a);
    ck_assert_uint_eq(list_length(list), 3);
    free(c);
}
END_TEST

START_TEST(test_update_middle_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);
    int *n = new_block(10);

    ck_assert_int_eq(update_alloc_ptr(list, b, n), EXIT_SUCCESS);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, n);
    ck_assert_ptr_eq(list_at(list, 2)->ptr, a);
    free(b);
}
END_TEST

START_TEST(test_update_last_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);
    int *n = new_block(10);

    ck_assert_int_eq(update_alloc_ptr(list, a, n), EXIT_SUCCESS);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, b);
    ck_assert_ptr_eq(list_at(list, 2)->ptr, n);
    free(a);
}
END_TEST

START_TEST(test_update_old_ptr_no_longer_found_after_update)
{
    int *a = new_block(1);
    int *n = new_block(2);
    ck_assert_ptr_nonnull(insert_alloc_list(a, list));

    ck_assert_int_eq(update_alloc_ptr(list, a, n), EXIT_SUCCESS);
    ck_assert_int_eq(update_alloc_ptr(list, a, n), EXIT_FAILURE);
    free(a);
}
END_TEST

START_TEST(test_update_new_ptr_can_be_updated_again)
{
    int *a = new_block(1);
    int *n1 = new_block(2);
    int *n2 = new_block(3);
    ck_assert_ptr_nonnull(insert_alloc_list(a, list));

    ck_assert_int_eq(update_alloc_ptr(list, a, n1), EXIT_SUCCESS);
    ck_assert_int_eq(update_alloc_ptr(list, n1, n2), EXIT_SUCCESS);
    ck_assert_ptr_eq(list->first->ptr, n2);
    free(a);
    free(n1);
}
END_TEST

/* ------------------------------------------------------------------ */
/* remove_ptr                                                          */
/* ------------------------------------------------------------------ */

START_TEST(test_remove_null_list_fails)
{
    int *a = new_block(1);
    ck_assert_int_eq(remove_ptr(NULL, a), EXIT_FAILURE);
    free(a);
}
END_TEST

START_TEST(test_remove_from_empty_list_fails)
{
    int *a = new_block(1);
    ck_assert_int_eq(remove_ptr(list, a), EXIT_FAILURE);
    ck_assert_ptr_null(list->first);
    free(a);
}
END_TEST

START_TEST(test_remove_unknown_ptr_fails_and_leaves_list_unchanged)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);
    int *stranger = new_block(0);

    ck_assert_int_eq(remove_ptr(list, stranger), EXIT_FAILURE);

    ck_assert_uint_eq(list_length(list), 3);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, b);
    ck_assert_ptr_eq(list_at(list, 2)->ptr, a);
    free(stranger);
}
END_TEST

START_TEST(test_remove_only_element_empties_list)
{
    int *a = new_block(1);
    ck_assert_ptr_nonnull(insert_alloc_list(a, list));

    ck_assert_int_eq(remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_ptr_null(list->first);
    free(a);
}
END_TEST

START_TEST(test_remove_first_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(remove_ptr(list, c), EXIT_SUCCESS);
    ck_assert_uint_eq(list_length(list), 2);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, b);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, a);
    free(c);
}
END_TEST

START_TEST(test_remove_middle_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(remove_ptr(list, b), EXIT_SUCCESS);
    ck_assert_uint_eq(list_length(list), 2);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, a);
    free(b);
}
END_TEST

START_TEST(test_remove_last_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_uint_eq(list_length(list), 2);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, b);
    ck_assert_ptr_null(list_at(list, 1)->next_ptr);
    free(a);
}
END_TEST

/* The list only drops its node; the pointed-to memory stays valid. */
START_TEST(test_remove_does_not_free_the_pointed_memory)
{
    int *a = new_block(1234);
    ck_assert_ptr_nonnull(insert_alloc_list(a, list));

    ck_assert_int_eq(remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_int_eq(*a, 1234); /* ASan flags this if it had been freed */
    free(a);
}
END_TEST

START_TEST(test_remove_same_ptr_twice_fails_second_time)
{
    int *a = new_block(1);
    ck_assert_ptr_nonnull(insert_alloc_list(a, list));

    ck_assert_int_eq(remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_int_eq(remove_ptr(list, a), EXIT_FAILURE);
    free(a);
}
END_TEST

START_TEST(test_remove_all_then_insert_again)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_int_eq(remove_ptr(list, b), EXIT_SUCCESS);
    ck_assert_int_eq(remove_ptr(list, c), EXIT_SUCCESS);
    ck_assert_ptr_null(list->first);
    free(a);
    free(b);
    free(c);

    int *d = new_block(4);
    node_t *n = insert_alloc_list(d, list);
    ck_assert_ptr_nonnull(n);
    ck_assert_ptr_eq(list->first, n);
    ck_assert_ptr_null(n->next_ptr);
}
END_TEST

/* ------------------------------------------------------------------ */
/* Suite                                                               */
/* ------------------------------------------------------------------ */

static TCase *make_tcase(const char *name)
{
    TCase *tc = tcase_create(name);
    tcase_add_checked_fixture(tc, setup, teardown);
    return tc;
}

static Suite *allocator_suite(void)
{
    Suite *s = suite_create("allocator");

    TCase *tc_init = make_tcase("init_alloc_list");
    tcase_add_test(tc_init, test_init_returns_empty_list);
    tcase_add_test(tc_init, test_init_returns_independent_lists);
    suite_add_tcase(s, tc_init);

    TCase *tc_ins = make_tcase("insert_alloc_list");
    tcase_add_test(tc_ins, test_insert_into_empty_list);
    tcase_add_test(tc_ins, test_insert_places_new_node_before_first);
    tcase_add_test(tc_ins, test_insert_many_keeps_reverse_insertion_order);
    tcase_add_test(tc_ins, test_insert_null_list_returns_null);
    suite_add_tcase(s, tc_ins);

    TCase *tc_free = make_tcase("free_all");
    tcase_add_test(tc_free, test_free_all_null_list_fails);
    tcase_add_test(tc_free, test_free_all_empty_list_succeeds);
    tcase_add_test(tc_free, test_free_all_populated_list_succeeds);
    tcase_add_test(tc_free, test_free_all_after_remove_does_not_touch_removed_ptr);
    tcase_add_test(tc_free, test_free_all_after_update_frees_new_ptr);
    suite_add_tcase(s, tc_free);

    TCase *tc_upd = make_tcase("update_alloc_ptr");
    tcase_add_test(tc_upd, test_update_null_list_fails);
    tcase_add_test(tc_upd, test_update_on_empty_list_fails);
    tcase_add_test(tc_upd, test_update_unknown_ptr_fails_and_leaves_list_unchanged);
    tcase_add_test(tc_upd, test_update_first_node);
    tcase_add_test(tc_upd, test_update_middle_node);
    tcase_add_test(tc_upd, test_update_last_node);
    tcase_add_test(tc_upd, test_update_old_ptr_no_longer_found_after_update);
    tcase_add_test(tc_upd, test_update_new_ptr_can_be_updated_again);
    suite_add_tcase(s, tc_upd);

    TCase *tc_rm = make_tcase("remove_ptr");
    tcase_add_test(tc_rm, test_remove_null_list_fails);
    tcase_add_test(tc_rm, test_remove_from_empty_list_fails);
    tcase_add_test(tc_rm, test_remove_unknown_ptr_fails_and_leaves_list_unchanged);
    tcase_add_test(tc_rm, test_remove_only_element_empties_list);
    tcase_add_test(tc_rm, test_remove_first_node);
    tcase_add_test(tc_rm, test_remove_middle_node);
    tcase_add_test(tc_rm, test_remove_last_node);
    tcase_add_test(tc_rm, test_remove_does_not_free_the_pointed_memory);
    tcase_add_test(tc_rm, test_remove_same_ptr_twice_fails_second_time);
    tcase_add_test(tc_rm, test_remove_all_then_insert_again);
    suite_add_tcase(s, tc_rm);

    return s;
}

int main(void)
{
    SRunner *sr = srunner_create(allocator_suite());
    srunner_run_all(sr, CK_NORMAL);
    int failed = srunner_ntests_failed(sr);
    srunner_free(sr);
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

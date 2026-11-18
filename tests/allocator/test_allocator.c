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
#include <string.h>

#include "allocator.h"

/* 2-arg allocator strdup is no longer declared in allocator.h */
char *strdup_safe(const char *str_ptr, alloc_list_t *alloc_list_ptr);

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
    ck_assert_ptr_nonnull(allocator_insert(*a, list));
    ck_assert_ptr_nonnull(allocator_insert(*b, list));
    ck_assert_ptr_nonnull(allocator_insert(*c, list));
}

/* ------------------------------------------------------------------ */
/* Fixtures                                                            */
/* ------------------------------------------------------------------ */

static void setup(void)
{
    list = allocator_init();
    ck_assert_ptr_nonnull(list);
}

static void teardown(void)
{
    if (list != NULL) {
        ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
        list = NULL;
    }
}

/* ------------------------------------------------------------------ */
/* allocator_init                                                     */
/* ------------------------------------------------------------------ */

START_TEST(test_init_returns_empty_list)
{
    ck_assert_ptr_nonnull(list);
    ck_assert_ptr_null(list->first);
}
END_TEST

START_TEST(test_init_returns_independent_lists)
{
    alloc_list_t *other = allocator_init();
    ck_assert_ptr_nonnull(other);
    ck_assert_ptr_ne(other, list);

    int *p = new_block(7);
    ck_assert_ptr_nonnull(allocator_insert(p, list));
    ck_assert_ptr_null(other->first); /* other list unaffected */

    ck_assert_int_eq(allocator_free_all(other), EXIT_SUCCESS);
}
END_TEST

/* ------------------------------------------------------------------ */
/* allocator_insert                                                   */
/* ------------------------------------------------------------------ */

START_TEST(test_insert_into_empty_list)
{
    int *p = new_block(42);
    node_t *n = allocator_insert(p, list);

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

    node_t *na = allocator_insert(a, list);
    node_t *nb = allocator_insert(b, list);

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
        ck_assert_ptr_nonnull(allocator_insert(blocks[i], list));
    }

    ck_assert_uint_eq(list_length(list), N);
    for (int i = 0; i < N; i++)
        ck_assert_ptr_eq(list_at(list, (size_t)i)->ptr, blocks[N - 1 - i]);
}
END_TEST

/* ------------------------------------------------------------------ */
/* allocator_free_all                                                            */
/* ------------------------------------------------------------------ */

START_TEST(test_free_all_null_list_fails)
{
    ck_assert_int_eq(allocator_free_all(NULL), EXIT_FAILURE);
}
END_TEST

START_TEST(test_free_all_empty_list_succeeds)
{
    ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
    list = NULL; /* already freed, skip teardown */
}
END_TEST

START_TEST(test_free_all_populated_list_succeeds)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
    list = NULL;
    /* leaks / double frees are detected by ASan / Valgrind */
}
END_TEST

/* Regression: pointers removed from the list must not be freed again. */
START_TEST(test_free_all_after_remove_does_not_touch_removed_ptr)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(allocator_remove_ptr(list, b), EXIT_SUCCESS);
    free(b); /* caller owns it now */

    ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
    list = NULL;
}
END_TEST

/* Regression: pointers replaced via update must free the new one only. */
START_TEST(test_free_all_after_update_frees_new_ptr)
{
    int *a = new_block(1);
    int *replacement = new_block(99);
    ck_assert_ptr_nonnull(allocator_insert(a, list));

    ck_assert_int_eq(allocator_update_ptr(list, a, replacement), EXIT_SUCCESS);
    free(a); /* caller owns the old pointer */

    ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
    list = NULL;
}
END_TEST

/* ------------------------------------------------------------------ */
/* allocator_update_ptr                                                    */
/* ------------------------------------------------------------------ */

START_TEST(test_update_null_list_fails)
{
    int *a = new_block(1);
    int *b = new_block(2);
    ck_assert_int_eq(allocator_update_ptr(NULL, a, b), EXIT_FAILURE);
    free(a);
    free(b);
}
END_TEST

START_TEST(test_update_on_empty_list_fails)
{
    int *a = new_block(1);
    int *b = new_block(2);
    ck_assert_int_eq(allocator_update_ptr(list, a, b), EXIT_FAILURE);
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

    ck_assert_int_eq(allocator_update_ptr(list, stranger, replacement), EXIT_FAILURE);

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

    ck_assert_int_eq(allocator_update_ptr(list, c, n), EXIT_SUCCESS);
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

    ck_assert_int_eq(allocator_update_ptr(list, b, n), EXIT_SUCCESS);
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

    ck_assert_int_eq(allocator_update_ptr(list, a, n), EXIT_SUCCESS);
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
    ck_assert_ptr_nonnull(allocator_insert(a, list));

    ck_assert_int_eq(allocator_update_ptr(list, a, n), EXIT_SUCCESS);
    ck_assert_int_eq(allocator_update_ptr(list, a, n), EXIT_FAILURE);
    free(a);
}
END_TEST

START_TEST(test_update_new_ptr_can_be_updated_again)
{
    int *a = new_block(1);
    int *n1 = new_block(2);
    int *n2 = new_block(3);
    ck_assert_ptr_nonnull(allocator_insert(a, list));

    ck_assert_int_eq(allocator_update_ptr(list, a, n1), EXIT_SUCCESS);
    ck_assert_int_eq(allocator_update_ptr(list, n1, n2), EXIT_SUCCESS);
    ck_assert_ptr_eq(list->first->ptr, n2);
    free(a);
    free(n1);
}
END_TEST

/* ------------------------------------------------------------------ */
/* allocator_remove_ptr                                                          */
/* ------------------------------------------------------------------ */

START_TEST(test_remove_null_list_fails)
{
    int *a = new_block(1);
    ck_assert_int_eq(allocator_remove_ptr(NULL, a), EXIT_FAILURE);
    free(a);
}
END_TEST

START_TEST(test_remove_from_empty_list_fails)
{
    int *a = new_block(1);
    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_FAILURE);
    ck_assert_ptr_null(list->first);
    free(a);
}
END_TEST

START_TEST(test_remove_unknown_ptr_fails_and_leaves_list_unchanged)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);
    int *stranger = new_block(0);

    ck_assert_int_eq(allocator_remove_ptr(list, stranger), EXIT_FAILURE);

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
    ck_assert_ptr_nonnull(allocator_insert(a, list));

    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_ptr_null(list->first);
    free(a);
}
END_TEST

START_TEST(test_remove_first_node)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(allocator_remove_ptr(list, c), EXIT_SUCCESS);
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

    ck_assert_int_eq(allocator_remove_ptr(list, b), EXIT_SUCCESS);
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

    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_SUCCESS);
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
    ck_assert_ptr_nonnull(allocator_insert(a, list));

    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_int_eq(*a, 1234); /* ASan flags this if it had been freed */
    free(a);
}
END_TEST

START_TEST(test_remove_same_ptr_twice_fails_second_time)
{
    int *a = new_block(1);
    ck_assert_ptr_nonnull(allocator_insert(a, list));

    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_FAILURE);
    free(a);
}
END_TEST

START_TEST(test_remove_all_then_insert_again)
{
    int *a, *b, *c;
    fill3(&a, &b, &c);

    ck_assert_int_eq(allocator_remove_ptr(list, a), EXIT_SUCCESS);
    ck_assert_int_eq(allocator_remove_ptr(list, b), EXIT_SUCCESS);
    ck_assert_int_eq(allocator_remove_ptr(list, c), EXIT_SUCCESS);
    ck_assert_ptr_null(list->first);
    free(a);
    free(b);
    free(c);

    int *d = new_block(4);
    node_t *n = allocator_insert(d, list);
    ck_assert_ptr_nonnull(n);
    ck_assert_ptr_eq(list->first, n);
    ck_assert_ptr_null(n->next_ptr);
}
END_TEST

/* ------------------------------------------------------------------ */
/* allocator_insert - extra cases                                      */
/* ------------------------------------------------------------------ */

START_TEST(test_insert_null_list_returns_null)
{
    int *p = new_block(1);
    ck_assert_ptr_null(allocator_insert(p, NULL));
    free(p);
}
END_TEST

START_TEST(test_insert_null_ptr_is_stored_and_freed_safely)
{
    node_t *n = allocator_insert(NULL, list);
    ck_assert_ptr_nonnull(n);
    ck_assert_ptr_null(n->ptr);
    ck_assert_uint_eq(list_length(list), 1);
    /* free(NULL) in allocator_free_all (teardown) must be harmless */
}
END_TEST

START_TEST(test_insert_same_ptr_twice_creates_two_nodes)
{
    /* Documented behavior is "always insert"; no de-duplication. Caller must
     * not do this in real code (double free), so remove one node before
     * teardown to keep the test itself memory-safe. */
    int *p = new_block(1);
    ck_assert_ptr_nonnull(allocator_insert(p, list));
    ck_assert_ptr_nonnull(allocator_insert(p, list));
    ck_assert_uint_eq(list_length(list), 2);
    ck_assert_int_eq(allocator_remove_ptr(list, p), EXIT_SUCCESS);
    ck_assert_uint_eq(list_length(list), 1);
}
END_TEST

/* ------------------------------------------------------------------ */
/* allocator_free_all - extra cases                                    */
/* ------------------------------------------------------------------ */

START_TEST(test_free_all_large_list)
{
    for (int i = 0; i < 10000; i++)
        ck_assert_ptr_nonnull(allocator_insert(new_block(i), list));
    ck_assert_uint_eq(list_length(list), 10000);
    ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
    list = NULL;
}
END_TEST

/* ------------------------------------------------------------------ */
/* get_alloc_list                                                      */
/* ------------------------------------------------------------------ */

START_TEST(test_get_alloc_list_returns_non_null_empty_list)
{
    alloc_list_t *g = get_alloc_list();
    ck_assert_ptr_nonnull(g);
    ck_assert_ptr_null(g->first);
}
END_TEST

START_TEST(test_get_alloc_list_returns_same_pointer_every_time)
{
    alloc_list_t *g1 = get_alloc_list();
    alloc_list_t *g2 = get_alloc_list();
    ck_assert_ptr_eq(g1, g2);
}
END_TEST

START_TEST(test_get_alloc_list_is_distinct_from_allocator_init_lists)
{
    ck_assert_ptr_ne(get_alloc_list(), list);
}
END_TEST

START_TEST(test_get_alloc_list_shares_state_between_calls)
{
    int *p = new_block(5);
    ck_assert_ptr_nonnull(allocator_insert(p, get_alloc_list()));
    ck_assert_ptr_eq(get_alloc_list()->first->ptr, p);
}
END_TEST

/* Regression: after allocator_free_all(get_alloc_list()) the global pointer
 * must not dangle; the next get_alloc_list() returns a fresh, usable list. */
START_TEST(test_get_alloc_list_after_free_all_returns_fresh_list)
{
    ck_assert_ptr_nonnull(strdup_safe("x", get_alloc_list()));
    ck_assert_int_eq(allocator_free_all(get_alloc_list()), EXIT_SUCCESS);

    alloc_list_t *fresh = get_alloc_list();
    ck_assert_ptr_nonnull(fresh);
    ck_assert_ptr_null(fresh->first);

    char *s = strdup_safe("po free_all", fresh);
    ck_assert_ptr_nonnull(s);
    ck_assert_str_eq(s, "po free_all");
}
END_TEST

START_TEST(test_free_all_on_other_list_keeps_global_list_valid)
{
    alloc_list_t *g = get_alloc_list();
    ck_assert_int_eq(allocator_free_all(list), EXIT_SUCCESS);
    list = NULL;
    ck_assert_ptr_eq(get_alloc_list(), g);
    ck_assert_ptr_nonnull(strdup_safe("still ok", g));
}
END_TEST

/* ------------------------------------------------------------------ */
/* strdup_safe                                                         */
/* ------------------------------------------------------------------ */

START_TEST(test_strdup_copies_content)
{
    char *d = strdup_safe("ahoj", list);
    ck_assert_ptr_nonnull(d);
    ck_assert_str_eq(d, "ahoj");
}
END_TEST

START_TEST(test_strdup_returns_new_buffer_not_the_source)
{
    char src[] = "scanner";
    char *d = strdup_safe(src, list);
    ck_assert_ptr_nonnull(d);
    ck_assert_ptr_ne(d, src);
    src[0] = 'X'; /* changing source must not affect the copy */
    ck_assert_str_eq(d, "scanner");
}
END_TEST

START_TEST(test_strdup_empty_string)
{
    char *d = strdup_safe("", list);
    ck_assert_ptr_nonnull(d);
    ck_assert_uint_eq(strlen(d), 0);
    ck_assert_int_eq(d[0], '\0');
}
END_TEST

START_TEST(test_strdup_single_char)
{
    char *d = strdup_safe("a", list);
    ck_assert_ptr_nonnull(d);
    ck_assert_str_eq(d, "a");
    ck_assert_int_eq(d[1], '\0');
}
END_TEST

START_TEST(test_strdup_null_string_returns_null_and_list_untouched)
{
    ck_assert_ptr_null(strdup_safe(NULL, list));
    ck_assert_ptr_null(list->first);
}
END_TEST

START_TEST(test_strdup_null_list_returns_null)
{
    ck_assert_ptr_null(strdup_safe("abc", NULL));
}
END_TEST

START_TEST(test_strdup_both_null_returns_null)
{
    ck_assert_ptr_null(strdup_safe(NULL, NULL));
}
END_TEST

START_TEST(test_strdup_registers_copy_in_list)
{
    char *d = strdup_safe("tracked", list);
    ck_assert_ptr_nonnull(d);
    ck_assert_uint_eq(list_length(list), 1);
    ck_assert_ptr_eq(list->first->ptr, d);
}
END_TEST

START_TEST(test_strdup_multiple_calls_give_distinct_tracked_buffers)
{
    char *a = strdup_safe("one", list);
    char *b = strdup_safe("two", list);
    char *c = strdup_safe("three", list);

    ck_assert_ptr_ne(a, b);
    ck_assert_ptr_ne(b, c);
    ck_assert_ptr_ne(a, c);
    ck_assert_uint_eq(list_length(list), 3);
    ck_assert_ptr_eq(list_at(list, 0)->ptr, c);
    ck_assert_ptr_eq(list_at(list, 1)->ptr, b);
    ck_assert_ptr_eq(list_at(list, 2)->ptr, a);
    ck_assert_str_eq(a, "one");
    ck_assert_str_eq(b, "two");
    ck_assert_str_eq(c, "three");
}
END_TEST

START_TEST(test_strdup_same_source_twice_gives_independent_copies)
{
    const char *src = "dup";
    char *a = strdup_safe(src, list);
    char *b = strdup_safe(src, list);
    ck_assert_ptr_ne(a, b);
    a[0] = 'X';
    ck_assert_str_eq(b, "dup");
}
END_TEST

START_TEST(test_strdup_copy_is_writable_and_has_exact_size)
{
    /* ASan flags an off-by-one (missing '\0' byte) on the last write. */
    char *d = strdup_safe("12345", list);
    ck_assert_ptr_nonnull(d);
    d[0] = 'a';
    d[4] = 'e';
    ck_assert_str_eq(d, "a234e");
}
END_TEST

START_TEST(test_strdup_long_string)
{
    enum { LEN = 100000 };
    char *src = malloc(LEN + 1);
    ck_assert_ptr_nonnull(src);
    memset(src, 'x', LEN);
    src[LEN] = '\0';

    char *d = strdup_safe(src, list);
    ck_assert_ptr_nonnull(d);
    ck_assert_uint_eq(strlen(d), LEN);
    ck_assert_int_eq(memcmp(d, src, LEN + 1), 0);
    free(src);
}
END_TEST

START_TEST(test_strdup_stops_at_first_nul)
{
    char src[] = {'a', 'b', '\0', 'c', 'd', '\0'};
    char *d = strdup_safe(src, list);
    ck_assert_ptr_nonnull(d);
    ck_assert_uint_eq(strlen(d), 2);
    ck_assert_str_eq(d, "ab");
}
END_TEST

START_TEST(test_strdup_preserves_non_ascii_and_escape_bytes)
{
    /* UTF-8 (Slovak diacritics) and control characters used in IFJ strings */
    const char *src = "ľščťžýáíé \n\t\\\"";
    char *d = strdup_safe(src, list);
    ck_assert_ptr_nonnull(d);
    ck_assert_str_eq(d, src);
}
END_TEST

START_TEST(test_strdup_copy_survives_source_being_freed)
{
    char *src = malloc(6);
    ck_assert_ptr_nonnull(src);
    strcpy(src, "token");
    char *d = strdup_safe(src, list);
    free(src);
    ck_assert_str_eq(d, "token");
}
END_TEST

START_TEST(test_strdup_many_copies_all_freed_by_free_all)
{
    char buf[32];
    for (int i = 0; i < 5000; i++) {
        snprintf(buf, sizeof buf, "token_%d", i);
        char *d = strdup_safe(buf, list);
        ck_assert_ptr_nonnull(d);
        ck_assert_str_eq(d, buf);
    }
    ck_assert_uint_eq(list_length(list), 5000);
    /* teardown frees everything; leaks are caught by ASan / Valgrind */
}
END_TEST

START_TEST(test_strdup_accepts_const_literal_and_global_list)
{
    const char *literal = "literal";
    char *d = strdup_safe(literal, get_alloc_list());
    ck_assert_ptr_nonnull(d);
    ck_assert_str_eq(d, "literal");
    ck_assert_ptr_eq(get_alloc_list()->first->ptr, d);
}
END_TEST

START_TEST(test_strdup_copy_can_be_removed_and_freed_manually)
{
    char *d = strdup_safe("manual", list);
    ck_assert_ptr_nonnull(d);
    ck_assert_int_eq(allocator_remove_ptr(list, d), EXIT_SUCCESS);
    ck_assert_ptr_null(list->first);
    ck_assert_str_eq(d, "manual");
    free(d);
}
END_TEST

START_TEST(test_strdup_copy_can_be_updated_after_realloc)
{
    char *d = strdup_safe("grow", list);
    ck_assert_ptr_nonnull(d);
    void *volatile old = d; /* volatile: silences -Wuse-after-free */
    char *bigger = realloc(d, 64);
    ck_assert_ptr_nonnull(bigger);
    ck_assert_int_eq(allocator_update_ptr(list, old, bigger), EXIT_SUCCESS);
    ck_assert_str_eq(bigger, "grow");
    ck_assert_ptr_eq(list->first->ptr, bigger);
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

    TCase *tc_init = make_tcase("allocator_init");
    tcase_add_test(tc_init, test_init_returns_empty_list);
    tcase_add_test(tc_init, test_init_returns_independent_lists);
    suite_add_tcase(s, tc_init);

    TCase *tc_ins = make_tcase("allocator_insert");
    tcase_add_test(tc_ins, test_insert_into_empty_list);
    tcase_add_test(tc_ins, test_insert_places_new_node_before_first);
    tcase_add_test(tc_ins, test_insert_many_keeps_reverse_insertion_order);
    suite_add_tcase(s, tc_ins);

    TCase *tc_free = make_tcase("allocator_free_all");
    tcase_add_test(tc_free, test_free_all_null_list_fails);
    tcase_add_test(tc_free, test_free_all_empty_list_succeeds);
    tcase_add_test(tc_free, test_free_all_populated_list_succeeds);
    tcase_add_test(tc_free, test_free_all_after_remove_does_not_touch_removed_ptr);
    tcase_add_test(tc_free, test_free_all_after_update_frees_new_ptr);
    suite_add_tcase(s, tc_free);

    TCase *tc_upd = make_tcase("allocator_update_ptr");
    tcase_add_test(tc_upd, test_update_null_list_fails);
    tcase_add_test(tc_upd, test_update_on_empty_list_fails);
    tcase_add_test(tc_upd, test_update_unknown_ptr_fails_and_leaves_list_unchanged);
    tcase_add_test(tc_upd, test_update_first_node);
    tcase_add_test(tc_upd, test_update_middle_node);
    tcase_add_test(tc_upd, test_update_last_node);
    tcase_add_test(tc_upd, test_update_old_ptr_no_longer_found_after_update);
    tcase_add_test(tc_upd, test_update_new_ptr_can_be_updated_again);
    suite_add_tcase(s, tc_upd);

    TCase *tc_rm = make_tcase("allocator_remove_ptr");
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

    TCase *tc_ins2 = make_tcase("allocator_insert_extra");
    tcase_add_test(tc_ins2, test_insert_null_list_returns_null);
    tcase_add_test(tc_ins2, test_insert_null_ptr_is_stored_and_freed_safely);
    tcase_add_test(tc_ins2, test_insert_same_ptr_twice_creates_two_nodes);
    tcase_add_test(tc_ins2, test_free_all_large_list);
    suite_add_tcase(s, tc_ins2);

    TCase *tc_glob = make_tcase("get_alloc_list");
    tcase_add_test(tc_glob, test_get_alloc_list_returns_non_null_empty_list);
    tcase_add_test(tc_glob, test_get_alloc_list_returns_same_pointer_every_time);
    tcase_add_test(tc_glob, test_get_alloc_list_is_distinct_from_allocator_init_lists);
    tcase_add_test(tc_glob, test_get_alloc_list_shares_state_between_calls);
    tcase_add_test(tc_glob, test_get_alloc_list_after_free_all_returns_fresh_list);
    tcase_add_test(tc_glob, test_free_all_on_other_list_keeps_global_list_valid);
    suite_add_tcase(s, tc_glob);

    TCase *tc_sd = make_tcase("strdup_safe");
    tcase_add_test(tc_sd, test_strdup_copies_content);
    tcase_add_test(tc_sd, test_strdup_returns_new_buffer_not_the_source);
    tcase_add_test(tc_sd, test_strdup_empty_string);
    tcase_add_test(tc_sd, test_strdup_single_char);
    tcase_add_test(tc_sd, test_strdup_null_string_returns_null_and_list_untouched);
    tcase_add_test(tc_sd, test_strdup_null_list_returns_null);
    tcase_add_test(tc_sd, test_strdup_both_null_returns_null);
    tcase_add_test(tc_sd, test_strdup_registers_copy_in_list);
    tcase_add_test(tc_sd, test_strdup_multiple_calls_give_distinct_tracked_buffers);
    tcase_add_test(tc_sd, test_strdup_same_source_twice_gives_independent_copies);
    tcase_add_test(tc_sd, test_strdup_copy_is_writable_and_has_exact_size);
    tcase_add_test(tc_sd, test_strdup_long_string);
    tcase_add_test(tc_sd, test_strdup_stops_at_first_nul);
    tcase_add_test(tc_sd, test_strdup_preserves_non_ascii_and_escape_bytes);
    tcase_add_test(tc_sd, test_strdup_copy_survives_source_being_freed);
    tcase_add_test(tc_sd, test_strdup_many_copies_all_freed_by_free_all);
    tcase_add_test(tc_sd, test_strdup_accepts_const_literal_and_global_list);
    tcase_add_test(tc_sd, test_strdup_copy_can_be_removed_and_freed_manually);
    tcase_add_test(tc_sd, test_strdup_copy_can_be_updated_after_realloc);
    suite_add_tcase(s, tc_sd);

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
/**
 * @file tests/htab-tests.c
 * @brief Hash table tests
 * @author Michal Holeša
 */

#include "../src/hashtable/include/htab.h"   // Probably not the best practice
#include "../src/hashtable/src/htab.c"       //
#include "../src/hashtable/src/htab_utils.c" //
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Init and destroy
void
test_init_destroy ()
{
  htab_t *table = htab_init (100);
  assert (table != NULL);

  htab_destroy (table);

  printf ("TEST init_destroy passed\n");
}

// Insert and find
void
test_insert_find ()
{
  htab_t *table = htab_init (10);
  assert (table != NULL);

  int val_balls = 67;
  htab_pair_t pair_balls = { "balls", &val_balls };

  bool res;
  res = htab_insert (table, pair_balls, sizeof (int));
  assert (res == true);

  htab_pair_t *found = htab_find (table, "balls");
  assert (found != NULL);
  assert (strcmp (found->key, "balls") == 0);
  assert (*(int *)(found->value) == 67);

  htab_pair_t *not_found = htab_find (table, "banana");
  assert (not_found == NULL);

  htab_destroy (table);

  printf ("TEST insert_find passed\n");
}

// Delete
void
test_delete ()
{
  htab_t *table = htab_init (10);
  assert (table != NULL);

  int val_car = 100;
  htab_pair_t pair_car = { "car", &val_car };

  bool res;
  res = htab_insert (table, pair_car, sizeof (int));
  assert (res == true);

  res = htab_delete (table, "car");
  assert (res == true);

  htab_pair_t *found = htab_find (table, "car");
  assert (found == NULL);

  res = htab_delete (table, "airplane");
  assert (res == false);

  htab_destroy (table);

  printf ("TEST delete passed\n");
}

void
test_empty_table ()
{
  htab_t *table = htab_init (10);
  assert (table != NULL);

  htab_pair_t *found = htab_find (table, "nonexistent");
  assert (found == NULL);

  bool res = htab_delete (table, "nonexistent");
  assert (res == false);

  htab_destroy (table);

  printf ("TEST empty_table passed\n");
}

void
test_many_elements ()
{
  htab_t *table = htab_init (5);
  assert (table != NULL);

  int dummy_val = 1;
  char key[20];

  for (int i = 0; i < 100; i++)
    {
      sprintf (key, "key%d", i);
      htab_pair_t pair = { key, &dummy_val };
      bool res = htab_insert (table, pair, sizeof (int));
      assert (res == true);
    }

  for (int i = 0; i < 100; i++)
    {
      sprintf (key, "key%d", i);
      htab_pair_t *found = htab_find (table, key);
      assert (found != NULL);
      assert (strcmp (found->key, key) == 0);
    }

  htab_destroy (table);

  printf ("TEST many_elements passed\n");
}

void
test_delete_reinsert ()
{
  htab_t *table = htab_init (10);
  assert (table != NULL);

  int val1 = 10;
  int val2 = 20;

  htab_pair_t pair1 = { "testkey", &val1 };
  assert (htab_insert (table, pair1, sizeof (int)) == true);

  // Deletion
  assert (htab_delete (table, "testkey") == true);
  assert (htab_find (table, "testkey") == NULL);

  // Re-insert
  htab_pair_t pair2 = { "testkey", &val2 };
  assert (htab_insert (table, pair2, sizeof (int)) == true);

  htab_pair_t *found = htab_find (table, "testkey");
  assert (found != NULL);
  assert (*(int *)(found->value) == 20);

  htab_destroy (table);

  printf ("TEST delete_reinsert passed\n");
}

void
test_empty_string_key ()
{
  htab_t *table = htab_init (10);
  assert (table != NULL);

  int val = 99;
  htab_pair_t pair = { "", &val };

  assert (htab_insert (table, pair, sizeof (int)) == true);

  htab_pair_t *found = htab_find (table, "");
  assert (found != NULL);
  assert (strcmp (found->key, "") == 0);
  assert (*(int *)(found->value) == 99);

  assert (htab_delete (table, "") == true);
  assert (htab_find (table, "") == NULL);

  htab_destroy (table);

  printf ("TEST empty_string_key passed\n");
}

int
main ()
{
  test_init_destroy ();
  test_insert_find ();
  test_delete ();

  printf ("\n");

  test_empty_table ();
  test_many_elements ();
  test_delete_reinsert ();
  test_empty_string_key ();

  return 0;
}
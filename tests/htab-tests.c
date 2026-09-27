/**
 * @file tests/htab-tests.c
 * @brief Hash table tests template using assert
 * @author Michal Holeša
 */

#include "../src/hashtable/include/htab.h"
#include "../src/hashtable/src/htab.c"
#include "../src/hashtable/src/htab_utils.c"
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

int
main ()
{
  test_init_destroy ();
  test_insert_find ();
  test_delete ();

  return 0;
}
// Author: Dávid Novák

#include "../include/htab_p.h"
#include <stdio.h>
#include <stdlib.h>

htab_t *
htab_init (size_t size)
{
  size_t bucket_cnt = 2 * size;
  htab_t *tab = malloc (sizeof (htab_t) + bucket_cnt * sizeof (void *));
  tab->bucket_cnt = bucket_cnt; // load factor = 0.5
  tab->stored_cnt = 0;

  return tab;
}
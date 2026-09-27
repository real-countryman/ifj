#include "./hashtable/include/htab_p.h"
#include <stdio.h>

int main() {
  htab_t *tab = htab_init(20);

  int spz = 101123;

  htab_pair_t data;
  data.key = "car";
  data.value = &spz;

  htab_insert(tab, data, sizeof(int));
  htab_pair_t *found_data = htab_find(tab, "car");

  int found_value = *((int *)(found_data->value));

  printf("key: %s, val: %d", found_data->key, found_value);

  printf("%ld", tab->bucket_cnt);
}
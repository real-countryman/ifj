#ifndef HTAB_UTILS_H__
#define HTAB_UTILS_H__

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "./../error.h"

bool is_prime(size_t n);

#define SAFE_MALLOC(ptr, size)                                                 \
  do {                                                                         \
    (ptr) = malloc((size));                                                    \
    if ((ptr) == NULL) {                                                       \
      fprintf(stderr, "malloc failed\n");                                      \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

#define SAFE_CALLOC(ptr, n, size)                                              \
  do {                                                                         \
    (ptr) = calloc((n), (size));                                               \
    if ((ptr) == NULL) {                                                       \
      fprintf(stderr, "callco failed\n");                                      \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

#define SAFE_REALLOC(new_ptr, old_ptr, size)                                                \
  do {                                                                         \
    (new_ptr) = realloc((old_ptr), (size));                                              \
    if ((new_ptr) == NULL) {                                                       \
      fprintf(stderr, "realloc falied\n");                                     \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

#endif
#ifndef HTAB_UTILS_H__
#define HTAB_UTILS_H__

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool is_prime(size_t n);

#define SAFE_MALLOC(ptr, size)                                                 \
  do {                                                                         \
    (ptr) = malloc(size);                                                      \
    if ((ptr) == NULL) {                                                       \
      fprintf(stderr, "malloc failed\n");                                      \
      exit(EXIT_FAILURE);                                                      \
    }                                                                          \
  } while (0)

#define SAFE_CALLOC(ptr, n, size)                                              \
  do {                                                                         \
    (ptr) = calloc((n), (size));                                               \
    if ((ptr) == NULL) {                                                       \
      fprintf(stderr, "malloc failed\n");                                      \
      exit(EXIT_FAILURE);                                                      \
    }                                                                          \
  } while (0)

#endif
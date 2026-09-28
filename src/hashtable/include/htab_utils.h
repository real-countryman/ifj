#ifndef HTAB_UTILS_H__
#define HTAB_UTILS_H__

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "./../error.h"

/**
 * @brief Determines if unsigned long is prime
 *
 * @param n Prime candidate
 * @return true Returns if n is prime
 * @return false Returns if n is not prime
 */
bool is_prime(size_t n);

/**
 * @brief Safe version of malloc function with automatic NULL check
 *
 * @param ptr Pointer where the memory is malloced
 * @param size Size of the memory block in bytes
 */
#define SAFE_MALLOC(ptr, size)                                                 \
  do {                                                                         \
    (ptr) = malloc((size));                                                    \
    if ((ptr) == NULL) {                                                       \
      fprintf(stderr, "malloc failed\n");                                      \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

/**
 * @brief Safe version of calloc funcion with automatic NULL check
 *
 * @param ptr Pointer where the memory is calloced
 * @param n Number of blocks of the memory to assign (standard calloc
 * parameters)
 * @param size Size of one memory block in bytes (standard calloc parameters)
 */
#define SAFE_CALLOC(ptr, n, size)                                              \
  do {                                                                         \
    (ptr) = calloc((n), (size));                                               \
    if ((ptr) == NULL) {                                                       \
      fprintf(stderr, "callco failed\n");                                      \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

/**
 * @brief Safe version of realloc funcion with automatic NULL check
 *
 * @param new_ptr Pointer where to realloc the memory
 * @param old_ptr Pointer from which the memory is reallocated
 * @param size Size of the new memory block in bytes
 */
#define SAFE_REALLOC(new_ptr, old_ptr, size)                                   \
  do {                                                                         \
    (new_ptr) = realloc((old_ptr), (size));                                    \
    if ((new_ptr) == NULL) {                                                   \
      fprintf(stderr, "realloc falied\n");                                     \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

#endif
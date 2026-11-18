#ifndef SAFE_ALLOC_UTILS_H__
#define SAFE_ALLOC_UTILS_H__

#include <stdio.h> // fprintf
#include <stdlib.h> // malloc, calloc, etc.
#include <string.h> // strlen
#include "../error.h"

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
      fprintf(stderr, "calloc failed\n");                                      \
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
      fprintf(stderr, "realloc failed\n");                                     \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

/**
 * @brief Strdup from C23 standard
 * 
 * @param str String to be duplicated
 * @return char* Pointer to new string on heap, NULL if NULL is passed, exit on failed allocation
 */
static inline char* strdup_safe(const char* str)
{
    if(str == NULL)
    {
        return NULL;
    }

    size_t string_len = strlen(str);

    char* ret_str = (char*)malloc(string_len + 1);
    if(ret_str == NULL)
    {
        exit(INTERN_ERR);
    }
    memcpy(ret_str, str, string_len + 1);
    return ret_str;
}

#endif
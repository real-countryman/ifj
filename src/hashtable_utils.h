#ifndef HASHTABLE_UTILS_H__
#define HASHTABLE_UTILS_H__

#include "error.h"
#include "hashtable_p.h"
#include <stdbool.h> // bool
#include <string.h>  // size_t

/**
 * @brief Determines if unsigned long is prime
 *
 * @param n Prime candidate
 * @return true Returns if n is prime
 * @return false Returns if n is not prime
 */
bool is_prime(size_t n);

#endif
#ifndef HTAB_UTILS_H__
#define HTAB_UTILS_H__

#include <stdbool.h> // bool
#include <string.h>  // size_t

#include "./../error.h"
#include "htab_p.h"

/**
 * @brief Determines if unsigned long is prime
 *
 * @param n Prime candidate
 * @return true Returns if n is prime
 * @return false Returns if n is not prime
 */
bool is_prime(size_t n);

#endif
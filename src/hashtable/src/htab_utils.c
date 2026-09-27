#include "../include/htab_utils.h"

bool is_prime(size_t n) {
  if (n <= 1)
    return false; // 0 and 1 are not prime
  if (n == 2)
    return true; // 2 is the only even prime
  if (n % 2 == 0)
    return false; // Eliminate other even numbers

  // Check odd divisors from 3 up to sqrt(n)
  for (size_t i = 3; i * i <= n; i += 2) {
    if (n % i == 0)
      return false;
  }
  return true;
}
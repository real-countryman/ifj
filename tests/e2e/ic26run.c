/**
 * @file tests/e2e/ic26run.c
 * @brief Command line front end for tests/codegen/ic26_vm.c.
 *
 * Behaves like the official interpreter:  ic26run prg.code < prg.in > prg.out
 * stdout = output of the program, exit code = exit code of the interpretation
 * (0, value of EXIT, 51-58). The reason of an interpreter error goes to stderr.
 *
 * Not part of the compiler, only used by tests/e2e/run_tests.sh.
 */

#include "ic26_vm.h"

#include <stdio.h>
#include <stdlib.h>

static char *read_all(FILE *f) {
  size_t cap = 4096, len = 0;
  char *buf = malloc(cap);
  if (buf == NULL) {
    return NULL;
  }
  size_t n;
  while ((n = fread(buf + len, 1, cap - len - 1, f)) > 0) {
    len += n;
    if (cap - len - 1 == 0) {
      char *tmp = realloc(buf, cap * 2);
      if (tmp == NULL) {
        free(buf);
        return NULL;
      }
      buf = tmp;
      cap *= 2;
    }
  }
  buf[len] = '\0';
  return buf;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s prg.code < prg.in > prg.out\n", argv[0]);
    return 50;
  }
  FILE *f = fopen(argv[1], "r");
  if (f == NULL) {
    perror(argv[1]);
    return 60;
  }
  char *code = read_all(f);
  fclose(f);
  char *input = read_all(stdin);
  if (code == NULL || input == NULL) {
    free(code);
    free(input);
    return 60;
  }

  ic26_result_t res;
  int rc = ic26_run(code, input, 0, &res);
  fwrite(res.out, 1, res.out_len, stdout);
  if (res.error[0] != '\0') {
    fprintf(stderr, "ic26run: line %d: %s\n", res.error_line, res.error);
  }
  ic26_result_free(&res);
  free(code);
  free(input);
  return rc;
}

/**
 * @file tests/codegen/ic26_vm.h
 * @brief Small IFJcode26 interpreter, the test oracle for the codegen tests.
 *
 * The official interpreter ic26int is not part of the repository, so the
 * codegen tests run the generated code here. It follows section 7 of
 * Specifikace_IFJ26_a_IFJcode26.pdf (frames, data stack, instruction set,
 * READ/WRITE formats, return codes 51-58). Set IC26INT=/path/to/ic26int to
 * use the official interpreter instead (see cg_harness.c).
 *
 * Not part of the compiler, only used by tests/codegen.
 */

#ifndef IC26_VM_H
#define IC26_VM_H

#include <stddef.h>

// Not an interpreter code: the instruction limit was hit (endless loop?)
#define IC26_STEP_LIMIT 97

typedef struct {
  int exit_code;          // 0, value of EXIT, 51-58 or IC26_STEP_LIMIT
  char *out;              // stdout of the program, '\0' terminated
  size_t out_len;         // stdout may contain '\0' (chr(0))
  char error[512];        // why the interpreter failed, "" when it did not
  int error_line;         // line of the failing instruction, 0 = none
  size_t data_stack_left; // values left on the data stack at the end
  size_t frames_left;     // frames left on the frame stack at the end
  long long steps;        // executed instructions
} ic26_result_t;

/**
 * @brief Runs an IFJcode26 program
 * @param code program text
 * @param input whole standard input of the program ("" = empty)
 * @param max_steps instruction limit, <= 0 = default (20 000 000)
 * @param res filled in, free with ic26_result_free()
 * @return res->exit_code
 */
int ic26_run(const char *code, const char *input, long long max_steps,
             ic26_result_t *res);

void ic26_result_free(ic26_result_t *res);

#endif

/**
 * @file tests/codegen/cg_harness.h
 * @brief Helpers of the codegen tests: IFJ26 source -> IFJcode26 -> run.
 *
 * Every helper runs the real pipeline, nothing is mocked:
 *   parse()  (scanner, parser, expression parser, symtable, ast_resolve)
 *   codegen_generate(parser_get_ast(), ...)
 *   the generated IFJcode26 is executed by ic26_vm.c (or by the official
 *   interpreter when IC26INT=/path/to/ic26int is set)
 * and the program's stdout / exit code are compared with the expectation.
 *
 * ONE program per test: the scanner keeps static state, so parse() can run
 * only once per process. Check runs every test in its own process (fork mode).
 *
 * On failure the source, stdin, expected / actual output and the place in the
 * generated code are printed. The files are kept in build/out/<test>.*
 * Put a breakpoint into cg_report_failure() to stop on any failed check.
 */

#ifndef CG_HARNESS_H
#define CG_HARNESS_H

#include <check.h>

#define PROLOG "import ifj26.*\n"

/**
 * Defines a Check test that knows its own name (used for build/out/<name>.*):
 *   CG_TEST(s2_print_int) { expect_output(PROLOG "...", "42"); }
 * The stage is taken from the name prefix sN_ (see main() in test_codegen.c).
 */
#define CG_TEST(name)                                                          \
  static void name##_body(void);                                               \
  START_TEST(name) {                                                           \
    cg_begin(#name);                                                           \
    name##_body();                                                             \
  }                                                                            \
  END_TEST                                                                     \
  static void name##_body(void)

void cg_begin(const char *test_name);

// parse() + codegen_generate(); returns the IFJcode26 text (malloc'd)
char *cg_compile(const char *src);

// exit code 0 and exactly this stdout; stdin is empty
void expect_output(const char *src, const char *expected_stdout);

// exit code 0 and exactly this stdout for the given stdin
void expect_output_in(const char *src, const char *stdin_text, const char *expected_stdout);

// the interpreter ends with exit_code (EXIT n or 50-58); stdout is not checked
void expect_exit(const char *src, const char *stdin_text, int exit_code);

// like expect_exit, and stdout printed before the end must match
void expect_exit_out(const char *src, const char *stdin_text, int exit_code,
                     const char *expected_stdout);

/**
 * Code quality, not language behaviour: like expect_output_in(), and at the
 * end the data stack and the frame stack must be empty (nothing leaks per
 * call / statement). Only with the built-in interpreter.
 */
void expect_clean_stacks(const char *src, const char *stdin_text, const char *expected_stdout);

// Every failed check ends here - a good place for a breakpoint
void cg_report_failure(const char *summary);

#endif

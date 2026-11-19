/**
 * @file tests/codegen/cg_harness.c
 * @brief Helpers of the codegen tests, see cg_harness.h
 *
 * Environment:
 *   IC26INT=/path/ic26int  run the generated code with the official interpreter
 *   CG_SHOW_CODE=1         always print the whole generated code
 *   CG_OUT_DIR=dir         where <test>.ifj26/.in/.code/.out are kept
 *                          (default build/out)
 *   CG_MAX_STEPS=n         instruction limit of the built-in interpreter
 */

#define _POSIX_C_SOURCE 200809L

#include "cg_harness.h"

#include "ast/ast.h"
#include "codegen/codegen.h"
#include "ic26_vm.h"
#include "parser.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// not <sys/wait.h>: it brings signal.h's stack_t, which clashes with the
// project's stack_t (src/stack); POSIX stdlib.h has the W* macros
#ifndef WIFEXITED
#define WIFEXITED(st) (((st) & 0x7f) == 0)
#endif
#ifndef WEXITSTATUS
#define WEXITSTATUS(st) (((st) >> 8) & 0xff)
#endif

static const char *g_test = "?";
static const char *g_src = NULL;
static const char *g_phase = NULL; // set while parse() / codegen runs
static bool g_compiled = false;

/* ------------------------------------------------------------------ */
/* small utilities                                                     */
/* ------------------------------------------------------------------ */

static const char *out_dir(void) {
  const char *d = getenv("CG_OUT_DIR");
  return (d != NULL && *d != '\0') ? d : "build/out";
}

static void make_out_dir(void) {
  char path[1024];
  snprintf(path, sizeof(path), "%s", out_dir());
  for (char *p = path + 1; *p != '\0'; p++) {
    if (*p == '/') {
      *p = '\0';
      mkdir(path, 0755);
      *p = '/';
    }
  }
  mkdir(path, 0755);
}

static void out_path(char *buf, size_t size, const char *ext) {
  snprintf(buf, size, "%s/%s.%s", out_dir(), g_test, ext);
}

static void write_file(const char *ext, const char *data, size_t len) {
  char path[1200];
  out_path(path, sizeof(path), ext);
  FILE *f = fopen(path, "wb");
  if (f != NULL) {
    fwrite(data, 1, len, f);
    fclose(f);
  }
}

static char *read_file(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (f == NULL) {
    *len = 0;
    return calloc(1, 1);
  }
  size_t cap = 4096, n = 0;
  char *buf = malloc(cap);
  size_t got;
  while ((got = fread(buf + n, 1, cap - n - 1, f)) > 0) {
    n += got;
    if (cap - n - 1 == 0) {
      cap *= 2;
      buf = realloc(buf, cap);
    }
  }
  fclose(f);
  buf[n] = '\0';
  *len = n;
  return buf;
}

// prints s as a C string literal, so \n, \t and missing characters are visible
static void print_quoted(FILE *f, const char *s, size_t len) {
  fputc('"', f);
  for (size_t i = 0; i < len; i++) {
    unsigned char c = (unsigned char)s[i];
    switch (c) {
    case '\n': fputs("\\n", f); break;
    case '\t': fputs("\\t", f); break;
    case '\r': fputs("\\r", f); break;
    case '"': fputs("\\\"", f); break;
    case '\\': fputs("\\\\", f); break;
    default:
      if (c < 32 || c >= 127) {
        fprintf(f, "\\x%02x", c);
      } else {
        fputc(c, f);
      }
    }
  }
  fputc('"', f);
}

static void print_numbered(FILE *f, const char *text, int from, int to, int mark) {
  int line = 1;
  const char *p = text;
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    int len = nl ? (int)(nl - p) : (int)strlen(p);
    if (line >= from && line <= to) {
      fprintf(f, "%s%5d | %.*s\n", line == mark ? ">>" : "  ", line, len, p);
    }
    if (nl == NULL) {
      break;
    }
    p = nl + 1;
    line++;
  }
}

static int count_lines(const char *text) {
  int n = 0;
  for (const char *p = text; *p != '\0'; p++) {
    n += *p == '\n';
  }
  return n + 1;
}

/* ------------------------------------------------------------------ */
/* compile                                                             */
/* ------------------------------------------------------------------ */

// parse() and codegen end the process with exit() on errors
static void on_exit_during_compile(void) {
  if (g_phase == NULL || getenv("CG_QUIET") != NULL) {
    return;
  }
  fprintf(stderr,
          "\n[%s] the process exited inside %s - the compiler rejected the program\n"
          "      (Check prints the exit code as 'Early exit with return value N')\n"
          "IFJ26 source:\n",
          g_test, g_phase);
  if (g_src != NULL) {
    print_numbered(stderr, g_src, 1, 1 << 30, 0);
  }
}

void cg_begin(const char *test_name) {
  g_test = test_name;
  g_src = NULL;
  g_phase = NULL;
  g_compiled = false;
  make_out_dir();
  static bool registered = false;
  if (!registered) {
    atexit(on_exit_during_compile);
    registered = true;
  }
}

char *cg_compile(const char *src) {
  if (g_compiled) {
    ck_abort_msg("%s: only ONE program per test (the scanner keeps static state)", g_test);
  }
  g_compiled = true;
  g_src = src;
  write_file("ifj26", src, strlen(src));

  FILE *f = tmpfile();
  ck_assert_msg(f != NULL, "tmpfile() failed");
  fputs(src, f);
  rewind(f);
  stdin = f;

  g_phase = "parse()";
  int rc = parse();
  g_phase = NULL;
  if (rc != 0) {
    print_numbered(stderr, src, 1, 1 << 30, 0);
    ck_abort_msg("%s: parse() returned %d for a valid program", g_test, rc);
  }

  char *code = NULL;
  size_t len = 0;
  FILE *mem = open_memstream(&code, &len);
  ck_assert_msg(mem != NULL, "open_memstream() failed");
  g_phase = "codegen_generate()";
  rc = codegen_generate(parser_get_ast(), mem);
  g_phase = NULL;
  fclose(mem);
  write_file("code", code, len);
  if (rc != 0) {
    fprintf(stderr, "[%s] codegen_generate() returned %d\n", g_test, rc);
    print_numbered(stderr, src, 1, 1 << 30, 0);
    ck_abort_msg("%s: codegen_generate() returned %d, expected 0", g_test, rc);
  }
  if (getenv("CG_SHOW_CODE") != NULL) {
    fprintf(stderr, "\n=== [%s] generated IFJcode26 ===\n", g_test);
    print_numbered(stderr, code, 1, 1 << 30, 0);
  }
  return code;
}

/* ------------------------------------------------------------------ */
/* run                                                                 */
/* ------------------------------------------------------------------ */

static bool external_interpreter(void) {
  const char *ic = getenv("IC26INT");
  return ic != NULL && *ic != '\0';
}

static void run_code(const char *code, const char *in, ic26_result_t *res) {
  write_file("in", in, strlen(in));
  if (!external_interpreter()) {
    const char *steps = getenv("CG_MAX_STEPS");
    ic26_run(code, in, steps ? atoll(steps) : 0, res);
  } else {
    memset(res, 0, sizeof(*res));
    char code_p[1200], in_p[1200], out_p[1200], cmd[4096];
    out_path(code_p, sizeof(code_p), "code");
    out_path(in_p, sizeof(in_p), "in");
    out_path(out_p, sizeof(out_p), "out");
    snprintf(cmd, sizeof(cmd), "'%s' '%s' < '%s' > '%s'", getenv("IC26INT"), code_p, in_p,
             out_p);
    int st = system(cmd);
    res->exit_code = (st != -1 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
    res->out = read_file(out_p, &res->out_len);
    snprintf(res->error, sizeof(res->error), "(official interpreter, see its stderr above)");
  }
  write_file("out", res->out, res->out_len);
}

/* ------------------------------------------------------------------ */
/* checking                                                            */
/* ------------------------------------------------------------------ */

void cg_report_failure(const char *summary) {
  // Breakpoint here to stop on every failed check.
  ck_abort_msg("%s: %s  (files: %s/%s.*)", g_test, summary, out_dir(), g_test);
}

static void diagnose(const char *src, const char *in, const char *code, const ic26_result_t *res,
                     int want_exit, const char *want_out, const char *problem) {
  if (getenv("CG_QUIET") != NULL) {
    return;
  }
  FILE *e = stderr;
  fprintf(e, "\n======== FAIL %s: %s ========\n", g_test, problem);
  fprintf(e, "IFJ26 source:\n");
  print_numbered(e, src, 1, 1 << 30, 0);
  if (*in != '\0') {
    fprintf(e, "stdin:     ");
    print_quoted(e, in, strlen(in));
    fputc('\n', e);
  }
  fprintf(e, "exit code: expected %d, got %d\n", want_exit, res->exit_code);
  if (want_out != NULL) {
    fprintf(e, "stdout:    expected ");
    print_quoted(e, want_out, strlen(want_out));
    fprintf(e, "\n                got ");
    print_quoted(e, res->out, res->out_len);
    fputc('\n', e);
  } else if (res->out_len > 0) {
    fprintf(e, "stdout:    ");
    print_quoted(e, res->out, res->out_len);
    fputc('\n', e);
  }
  if (res->error[0] != '\0') {
    fprintf(e, "interpreter: %s", res->error);
    if (res->error_line > 0) {
      fprintf(e, " (line %d of the generated code)", res->error_line);
    }
    fputc('\n', e);
  }
  int lines = count_lines(code);
  if (getenv("CG_SHOW_CODE") == NULL) {
    if (res->error_line > 0) {
      fprintf(e, "generated code around line %d:\n", res->error_line);
      print_numbered(e, code, res->error_line - 12, res->error_line + 4, res->error_line);
    } else if (lines <= 80) {
      fprintf(e, "generated code:\n");
      print_numbered(e, code, 1, lines, 0);
    }
  }
  fprintf(e, "files: %s/%s.{ifj26,in,code,out}   (CG_SHOW_CODE=1 prints all %d lines)\n",
          out_dir(), g_test, lines);
}

static void check_program(const char *src, const char *in, int want_exit, const char *want_out,
                          bool clean_stacks) {
  if (in == NULL) {
    in = "";
  }
  char *code = cg_compile(src);
  ic26_result_t res;
  run_code(code, in, &res);

  char problem[256] = "";
  bool out_ok = want_out == NULL ||
                (res.out_len == strlen(want_out) && memcmp(res.out, want_out, res.out_len) == 0);
  if (res.exit_code != want_exit) {
    if (res.exit_code == IC26_STEP_LIMIT) {
      snprintf(problem, sizeof(problem), "instruction limit reached (endless loop?)");
    } else if (res.exit_code >= 50 && want_exit < 50) {
      snprintf(problem, sizeof(problem), "interpreter error %d instead of exit code %d",
               res.exit_code, want_exit);
    } else {
      snprintf(problem, sizeof(problem), "exit code %d, expected %d", res.exit_code, want_exit);
    }
  } else if (!out_ok) {
    snprintf(problem, sizeof(problem), "wrong stdout");
  } else if (clean_stacks && !external_interpreter() &&
             (res.data_stack_left != 0 || res.frames_left != 0)) {
    snprintf(problem, sizeof(problem),
             "%zu value(s) left on the data stack and %zu frame(s) on the frame stack at the end",
             res.data_stack_left, res.frames_left);
  }

  if (problem[0] != '\0') {
    diagnose(src, in, code, &res, want_exit, want_out, problem);
  }
  ic26_result_free(&res);
  free(code);
  if (problem[0] != '\0') {
    cg_report_failure(problem);
  }
}

void expect_output(const char *src, const char *expected_stdout) {
  check_program(src, "", 0, expected_stdout, false);
}

void expect_output_in(const char *src, const char *stdin_text, const char *expected_stdout) {
  check_program(src, stdin_text, 0, expected_stdout, false);
}

void expect_exit(const char *src, const char *stdin_text, int exit_code) {
  check_program(src, stdin_text, exit_code, NULL, false);
}

void expect_exit_out(const char *src, const char *stdin_text, int exit_code,
                     const char *expected_stdout) {
  check_program(src, stdin_text, exit_code, expected_stdout, false);
}

void expect_clean_stacks(const char *src, const char *stdin_text, const char *expected_stdout) {
  check_program(src, stdin_text, 0, expected_stdout, true);
}

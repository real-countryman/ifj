/**
 * @file tests/unit/dstring-tests.c
 * @brief Unit tests of the dynamic string (src/dstring.c).
 *
 * ASSUMPTIONS (inferred from scanner.c): dstring_t has a `string` member,
 * init_dstring() returns INTERN_ERR on failure, clear_dstring() empties it.
 * Add destruction calls once your API has them (tests leak the buffers now).
 *
 * AI-ASSISTED (Claude). Prompt: "Generate Makefile-integrated TDD unit tests
 * for the IFJ26 lexer and dynamic string module based on the attached spec."
 */
#include "../../src/dstring.h"
#include "../../src/error.h"
#include "testlib.h"
#include <stdlib.h>

static void fill(dstring_t *d, const char *s) {
  for (; *s; s++)
    append_char_dstring(d, *s);
}

static void test_dstring_init(void) {
  dstring_t d;
  t_begin("init");
  EXPECT(init_dstring(&d) != INTERN_ERR);
  CHECK(d.string != NULL);
  EXPECT_STR(d.string, "");
  free(d.string);
}

static void test_dstring_append(void) {
  dstring_t d;
  CHECK(init_dstring(&d) != INTERN_ERR);
  t_begin("one char");
  append_char_dstring(&d, 'a');
  EXPECT_STR(d.string, "a");
  t_begin("several chars");
  fill(&d, "bcd");
  EXPECT_STR(d.string, "abcd");
  t_begin("special chars");
  fill(&d, "\"\\\n\t #");
  EXPECT_STR(d.string, "abcd\"\\\n\t #");
  t_begin("always NUL-terminated");
  EXPECT_INT(strlen(d.string), 10);
  free(d.string);
}

static void test_dstring_clear(void) {
  dstring_t d;
  CHECK(init_dstring(&d) != INTERN_ERR);
  fill(&d, "hello");
  t_begin("clear empties");
  clear_dstring(&d);
  EXPECT_STR(d.string, "");
  t_begin("reusable after clear, no stale chars");
  fill(&d, "ab");
  EXPECT_STR(d.string, "ab");
  t_begin("clear twice");
  clear_dstring(&d);
  clear_dstring(&d);
  EXPECT_STR(d.string, "");
  t_begin("clear on a fresh string");
  dstring_t e;
  CHECK(init_dstring(&e) != INTERN_ERR);
  clear_dstring(&e);
  EXPECT_STR(e.string, "");
  free(d.string);
  free(e.string);
}

static void test_dstring_growth(void) {
  dstring_t d;
  CHECK(init_dstring(&d) != INTERN_ERR);
  t_begin("10000 appends");
  for (int i = 0; i < 10000; i++)
    append_char_dstring(&d, (char)('a' + i % 26));
  EXPECT_INT(strlen(d.string), 10000);
  int ok = 1;
  for (int i = 0; i < 10000; i++)
    if (d.string[i] != (char)('a' + i % 26))
      ok = 0;
  EXPECT(ok);
  t_begin("grow again after clear");
  clear_dstring(&d);
  for (int i = 0; i < 5000; i++)
    append_char_dstring(&d, 'z');
  EXPECT_INT(strlen(d.string), 5000);
  free(d.string);
}

static void test_dstring_independent_instances(void) {
  dstring_t a, b;
  CHECK(init_dstring(&a) != INTERN_ERR);
  CHECK(init_dstring(&b) != INTERN_ERR);
  t_begin("two strings do not share a buffer");
  fill(&a, "aaa");
  fill(&b, "bbb");
  EXPECT_STR(a.string, "aaa");
  EXPECT_STR(b.string, "bbb");
  free(a.string);
  free(b.string);
}

int main(int argc, char **argv) {
  t_init(argc, argv);
  RUN(test_dstring_init);
  RUN(test_dstring_append);
  RUN(test_dstring_clear);
  RUN(test_dstring_growth);
  RUN(test_dstring_independent_instances);
  return t_summary("dstring");
}

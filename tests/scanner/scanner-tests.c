/**
 * @file tests/unit/scanner-tests.c
 * @brief Unit tests of the lexer (src/scanner.c) derived from the IFJ26
 *        specification, section 1 (lexical units).
 *
 * Scope: features that the lexer should already handle (identifiers,
 * keywords, Int/Double/String/multi-line String literals, EOF, lexical
 * errors). Not-yet-implemented features live in scanner-todo-tests.c.
 *
 * AI-ASSISTED (Claude). Prompt: "Generate Makefile-integrated TDD unit tests
 * for the IFJ26 lexer and dynamic string module based on the attached spec."
 */
#include "../../src/dstring.h"
#include "lextest.h"

/* Declared here too, in case scanner.h does not export it (redeclaration is
 * ok). */
extern int init_ht_keyword (htab_t *htab_ptr);

static const struct
{
  const char *text;
  Keyword kw;
} KW[] = { { "def", KEYWORD_DEF },       { "do", KEYWORD_DO },
           { "Double", KEYWORD_DOUBLE }, { "else", KEYWORD_ELSE },
           { "if", KEYWORD_IF },         { "import", KEYWORD_IMPORT },
           { "Int", KEYWORD_INT },       { "return", KEYWORD_RETURN },
           { "String", KEYWORD_STRING }, { "then", KEYWORD_THEN },
           { "Unit", KEYWORD_UNIT },     { "val", KEYWORD_VAL },
           { "var", KEYWORD_VAR },       { "while", KEYWORD_WHILE } };
#define KW_N (sizeof KW / sizeof KW[0])

/* ---------------------------------------------------------------- API --- */

static void
test_api_null_pointer (void)
{
  t_begin ("get_next_token(NULL)");
  EXPECT_INT (get_next_token (NULL), INTERN_ERR);
}

static void
test_keyword_table_init (void)
{
  htab_t *h = htab_init (KEYWORD_CNT);
  t_begin ("htab_init");
  CHECK (h != NULL);
  t_begin ("init_ht_keyword");
  EXPECT_INT (init_ht_keyword (h), EXIT_SUCCESS);
  for (size_t i = 0; i < KW_N; i++)
    {
      t_begin (KW[i].text);
      htab_pair_t *p = htab_find (h, KW[i].text);
      EXPECT (p != NULL);
      if (p)
        EXPECT_INT (*(Keyword *)p->value, KW[i].kw);
    }
  const char *not_kw[] = { "foo", "Def", "INT", "int", "", "d", "defs" };
  for (size_t i = 0; i < sizeof not_kw / sizeof not_kw[0]; i++)
    {
      t_begin (not_kw[i]);
      EXPECT (htab_find (h, not_kw[i]) == NULL);
    }
  htab_destroy (h);
}

/* ------------------------------------------- create_token_str_attr() --- */

static void
dstr_set (dstring_t *d, const char *s)
{
  clear_dstring (d);
  for (; *s; s++)
    append_char_dstring (d, *s);
}

/* Release the buffer owned by a dstring created with init_dstring().
 * If dstring.h offers a destructor, call it here instead. */
static void
dstr_free (dstring_t *d)
{
  free (d->string);
  d->string = NULL;
}

static void
test_create_token_str_attr_null_arguments (void)
{
  dstring_t d;
  token_t t;
  CHECK (init_dstring (&d) != INTERN_ERR);
  dstr_set (&d, "x");

  t_begin ("token == NULL");
  EXPECT_INT (create_token_str_attr (NULL, &d, TYPE_IDENTIFIER), INTERN_ERR);
  t_begin ("dstring == NULL");
  memset (&t, 0, sizeof t);
  EXPECT_INT (create_token_str_attr (&t, NULL, TYPE_IDENTIFIER), INTERN_ERR);
  EXPECT (t.att.string == NULL); /* token must stay untouched */
  t_begin ("both NULL");
  EXPECT_INT (create_token_str_attr (NULL, NULL, TYPE_STRING), INTERN_ERR);
  dstr_free (&d);
}

static void
test_create_token_str_attr_sets_type_and_value (void)
{
  const struct
  {
    const char *text;
    TokenType type;
  } rows[]
      = { { "foo", TYPE_IDENTIFIER }, { "foo", TYPE_STRING },
          { "", TYPE_IDENTIFIER },    { "", TYPE_STRING },
          { "a b", TYPE_STRING },     { "line1\nline2\t\"q\"\\", TYPE_STRING },
          { "_x1", TYPE_IDENTIFIER }, { "// not a comment", TYPE_STRING } };
  dstring_t d;
  CHECK (init_dstring (&d) != INTERN_ERR);
  for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++)
    {
      token_t t;
      memset (&t, 0, sizeof t);
      t_begin (rows[i].text);
      dstr_set (&d, rows[i].text);
      EXPECT_INT (create_token_str_attr (&t, &d, rows[i].type), EXIT_SUCCESS);
      EXPECT_INT (t.type, rows[i].type);
      EXPECT_STR (t.att.string, rows[i].text);
      free (t.att.string);
    }
  dstr_free (&d);
}

static void
test_create_token_str_attr_copies_the_string (void)
{
  dstring_t d;
  token_t t;
  CHECK (init_dstring (&d) != INTERN_ERR);
  memset (&t, 0, sizeof t);
  dstr_set (&d, "original");
  CHECK (create_token_str_attr (&t, &d, TYPE_IDENTIFIER) == EXIT_SUCCESS);

  t_begin ("token owns its own buffer");
  EXPECT (t.att.string != d.string);
  t_begin ("changing the dstring afterwards does not change the token");
  dstr_set (&d, "changed!!");
  EXPECT_STR (t.att.string, "original");
  t_begin ("clearing the dstring does not change the token");
  clear_dstring (&d);
  EXPECT_STR (t.att.string, "original");
  free (t.att.string);
  dstr_free (&d);
}

static void
test_create_token_str_attr_long_string (void)
{
  static char big[5001];
  dstring_t d;
  token_t t;
  CHECK (init_dstring (&d) != INTERN_ERR);
  memset (big, 'q', 5000);
  big[5000] = '\0';
  dstr_set (&d, big);
  memset (&t, 0, sizeof t);
  t_begin ("5000 characters");
  EXPECT_INT (create_token_str_attr (&t, &d, TYPE_STRING), EXIT_SUCCESS);
  EXPECT_STR (t.att.string, big);
  free (t.att.string);
  dstr_free (&d);
}

static void
test_create_token_str_attr_independent_tokens (void)
{
  dstring_t d;
  token_t a, b;
  CHECK (init_dstring (&d) != INTERN_ERR);
  memset (&a, 0, sizeof a);
  memset (&b, 0, sizeof b);
  dstr_set (&d, "first");
  CHECK (create_token_str_attr (&a, &d, TYPE_IDENTIFIER) == EXIT_SUCCESS);
  dstr_set (&d, "second");
  CHECK (create_token_str_attr (&b, &d, TYPE_STRING) == EXIT_SUCCESS);
  t_begin ("two tokens made from one dstring stay independent");
  EXPECT_STR (a.att.string, "first");
  EXPECT_STR (b.att.string, "second");
  EXPECT_INT (a.type, TYPE_IDENTIFIER);
  EXPECT_INT (b.type, TYPE_STRING);
  EXPECT (a.att.string != b.att.string);
  free (a.att.string);
  free (b.att.string);
  dstr_free (&d);
}

/* ------------------------------------------------- EOF and whitespace --- */

static void
test_eof_and_whitespace (void)
{
  SEQ ("", X_EOF);
  SEQ (" ", X_EOF);
  SEQ ("     ", X_EOF);
  SEQ (" \t ", X_EOF);
  SEQ ("\n", X_EOF);
  SEQ ("\n\n\n", X_EOF);
  SEQ ("  \n  \n", X_EOF);
  SEQ ("", X_EOF, X_EOF, X_EOF); /* EOF is sticky */
  SEQ ("foo   ", X_ID ("foo"), X_EOF);
  SEQ ("foo   bar", X_ID ("foo"), X_ID ("bar"), X_EOF);
  SEQ ("foo\tbar", X_ID ("foo"), X_ID ("bar"), X_EOF);
  SEQ ("a b c d e", X_ID ("a"), X_ID ("b"), X_ID ("c"), X_ID ("d"), X_ID ("e"),
       X_EOF);
}

/* -------------------------------------------------------- identifiers --- */

static void
test_identifiers_valid (void)
{
  const char *ids[]
      = { "a",       "Z",         "foo",        "Foo",   "FOO",     "_foo",
          "foo_bar", "foo123",    "x1_y2",      "__",    "_1",      "_a1",
          "a_",      "camelCase", "snake_case", "ifj26", "readInt", "readLine",
          "print",   "toStr",     "strLength",  "main",  "a1b2c3",  "A_B_C" };
  for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++)
    SEQ (ids[i], X_ID (ids[i]), X_EOF);
}

static void
test_identifiers_long (void)
{
  static char buf[4096];
  memset (buf, 'a', 3000);
  buf[3000] = '\0';
  SEQ (buf, X_ID (buf), X_EOF); /* forces the dynamic string to grow */
  memset (buf, '_', 1500);
  memset (buf + 1500, '7', 1500);
  SEQ (buf, X_ID (buf), X_EOF);
}

static void
test_identifiers_terminated_by_other_tokens (void)
{
  SEQ ("foo 12", X_ID ("foo"), X_INT (12), X_EOF);
  SEQ ("foo \"s\"", X_ID ("foo"), X_STR ("s"), X_EOF);
  SEQ ("foo#", X_ID ("foo"), X_ERR);
  SEQ ("foo$", X_ID ("foo"), X_ERR);
  SEQ ("foo`", X_ID ("foo"), X_ERR);
}

/* ----------------------------------------------------------- keywords --- */

static void
test_keywords_all (void)
{
  for (size_t i = 0; i < KW_N; i++)
    {
      SEQ (KW[i].text, X_KW (KW[i].kw), X_EOF);
    }
}

static void
test_keywords_in_sequence (void)
{
  SEQ ("if then else while do", X_KW (KEYWORD_IF), X_KW (KEYWORD_THEN),
       X_KW (KEYWORD_ELSE), X_KW (KEYWORD_WHILE), X_KW (KEYWORD_DO), X_EOF);
  SEQ ("val var def return import", X_KW (KEYWORD_VAL), X_KW (KEYWORD_VAR),
       X_KW (KEYWORD_DEF), X_KW (KEYWORD_RETURN), X_KW (KEYWORD_IMPORT),
       X_EOF);
  SEQ ("Int Double String Unit", X_KW (KEYWORD_INT), X_KW (KEYWORD_DOUBLE),
       X_KW (KEYWORD_STRING), X_KW (KEYWORD_UNIT), X_EOF);
}

static void
test_keywords_are_case_sensitive (void)
{
  const char *ids[]
      = { "int",  "INT", "double", "DOUBLE", "string", "unit",   "Val",
          "VAR",  "If",  "IF",     "While",  "Def",    "Return", "Import",
          "Then", "Do",  "Else",   "DEF",    "iF",     "wHile" };
  for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++)
    SEQ (ids[i], X_ID (ids[i]), X_EOF);
}

static void
test_keywords_prefix_suffix_are_identifiers (void)
{
  const char *ids[] = { "defx",    "xdef",  "ifelse",    "vari",    "valx",
                        "do_",     "dow",   "whileTrue", "String1", "Integer",
                        "Doubles", "_val",  "_if",       "imports", "returns",
                        "elsee",   "thenn", "Units",     "var1",    "val_" };
  for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++)
    SEQ (ids[i], X_ID (ids[i]), X_EOF);
}

/* --------------------------------------------------- integer literals --- */

static void
test_ints_valid (void)
{
  SEQ ("0", X_INT (0), X_EOF);
  SEQ ("1", X_INT (1), X_EOF);
  SEQ ("7", X_INT (7), X_EOF);
  SEQ ("10", X_INT (10), X_EOF);
  SEQ ("42", X_INT (42), X_EOF);
  SEQ ("100", X_INT (100), X_EOF);
  SEQ ("123456789", X_INT (123456789), X_EOF);
  SEQ ("2147483647", X_INT (2147483647LL), X_EOF); /* INT_MAX */
  SEQ ("1_000_000", X_INT (1000000), X_EOF);
  SEQ ("1_0", X_INT (10), X_EOF);
  SEQ ("12_34_56", X_INT (123456), X_EOF);
  SEQ ("9_9", X_INT (99), X_EOF);
  SEQ ("0 ", X_INT (0), X_EOF);
  SEQ ("12 34", X_INT (12), X_INT (34), X_EOF);
  SEQ ("0 0 0", X_INT (0), X_INT (0), X_INT (0), X_EOF);
  SEQ ("7 foo", X_INT (7), X_ID ("foo"), X_EOF);
  SEQ ("12#", X_INT (12), X_ERR);
}

static void
test_ints_invalid (void)
{
  const char *bad[]
      = { "01",   "00",    "007", "0_1",  "1__0",  "1_",   "12_",
          "1_ 2", "12abc", "12x", "0x1F", "0b101", "5L",   "5l",
          "5f",   "5F",    "1_a", "0a",   "0_",    "1abc", "9z" };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    SEQ (bad[i], X_ERR);
}

/* ---------------------------------------------------- double literals --- */

static void
test_doubles_valid (void)
{
  SEQ ("0.0", X_DBL (0.0), X_EOF);
  SEQ ("0.5", X_DBL (0.5), X_EOF);
  SEQ ("3.14", X_DBL (3.14), X_EOF);
  SEQ ("10.25", X_DBL (10.25), X_EOF);
  SEQ ("123.456", X_DBL (123.456), X_EOF);
  SEQ (".5", X_DBL (0.5), X_EOF); /* integer part may be missing */
  SEQ (".25", X_DBL (0.25), X_EOF);
  SEQ ("0.001", X_DBL (0.001), X_EOF);
  SEQ ("1_0.5", X_DBL (10.5), X_EOF);
  SEQ ("1.5_5", X_DBL (1.55), X_EOF);
  SEQ ("1_000.5", X_DBL (1000.5), X_EOF);
  SEQ ("3.14 2.71", X_DBL (3.14), X_DBL (2.71), X_EOF);
  SEQ ("1.5 foo", X_DBL (1.5), X_ID ("foo"), X_EOF);
  SEQ ("1.5#", X_DBL (1.5), X_ERR);
}

static void
test_doubles_exponent (void)
{
  SEQ ("1e3", X_DBL (1000.0), X_EOF);
  SEQ ("1E3", X_DBL (1000.0), X_EOF);
  SEQ ("1e+3", X_DBL (1000.0), X_EOF);
  SEQ ("1e-3", X_DBL (0.001), X_EOF);
  SEQ ("1E-3", X_DBL (0.001), X_EOF);
  SEQ ("2.5e2", X_DBL (250.0), X_EOF);
  SEQ ("2.5E-2", X_DBL (0.025), X_EOF);
  SEQ ("0e0", X_DBL (0.0), X_EOF);
  SEQ ("0E5", X_DBL (0.0), X_EOF);
  SEQ ("1e0", X_DBL (1.0), X_EOF);
  SEQ ("1e10", X_DBL (1e10), X_EOF);
  SEQ ("12e2", X_DBL (1200.0), X_EOF);
  SEQ (".5e1", X_DBL (5.0), X_EOF);
  SEQ ("1.5e+2", X_DBL (150.0), X_EOF);
  SEQ ("1e1_0", X_DBL (1e10), X_EOF);
  SEQ ("1e3 2", X_DBL (1000.0), X_INT (2), X_EOF);
}

static void
test_doubles_suffix (void)
{
  SEQ ("1.5d", X_DBL (1.5), X_EOF);
  SEQ ("1.5D", X_DBL (1.5), X_EOF);
  SEQ ("1e3d", X_DBL (1000.0), X_EOF);
  SEQ ("1e3D", X_DBL (1000.0), X_EOF);
  SEQ ("2.5e2d", X_DBL (250.0), X_EOF);
  SEQ ("1e-3D", X_DBL (0.001), X_EOF);
  SEQ (".5d", X_DBL (0.5), X_EOF);
  SEQ ("0.5d", X_DBL (0.5), X_EOF);
  SEQ ("1_0.5d", X_DBL (10.5), X_EOF);
  SEQ ("1.5d 2", X_DBL (1.5), X_INT (2), X_EOF);
}

static void
test_doubles_invalid (void)
{
  const char *bad[]
      = { "1.",     "0.",   "1.e5",  "1e",     "1e+",    "1e-",   "1e+x",
          "1.5e",   "1._5", "1.5_",  "1e_5",   "1.5dd",  "1.5d_", "1.5dx",
          "1.5f",   "1.5F", "1.5x",  "1.5e3e", "1__5.0", "1_.5",  "3.14abc",
          "1.5e3x", "0e",   "1e999", "1e+_5" };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    SEQ (bad[i], X_ERR);
}

/* ---------------------------------------------------- string literals --- */

static void
test_strings_valid (void)
{
  SEQ ("\"\"", X_STR (""), X_EOF);
  SEQ ("\"abc\"", X_STR ("abc"), X_EOF);
  SEQ ("\"hello world\"", X_STR ("hello world"), X_EOF);
  SEQ ("\"  spaced  \"", X_STR ("  spaced  "), X_EOF);
  SEQ ("\"a\" \"b\"", X_STR ("a"), X_STR ("b"), X_EOF);
  SEQ ("\"a\"b", X_STR ("a"), X_ID ("b"), X_EOF);
  SEQ ("\"\" \"\"", X_STR (""), X_STR (""), X_EOF);
  SEQ ("\"\" abc", X_STR (""), X_ID ("abc"), X_EOF);
  SEQ ("\"123\"", X_STR ("123"), X_EOF);
  SEQ ("\"a'b\"", X_STR ("a'b"), X_EOF);
  SEQ ("\"#\"", X_STR ("#"), X_EOF);
  SEQ ("\"x\" 5 1.5", X_STR ("x"), X_INT (5), X_DBL (1.5), X_EOF);
}

static void
test_strings_comment_markers_and_dollars_are_text (void)
{
  SEQ ("\"// x\"", X_STR ("// x"), X_EOF);
  SEQ ("\"/* x */\"", X_STR ("/* x */"), X_EOF);
  SEQ ("\"$x ${y}\"", X_STR ("$x ${y}"),
       X_EOF); /* plain string: no interpolation */
  SEQ ("\"a $$ b\"", X_STR ("a $$ b"), X_EOF);
}

static void
test_strings_long (void)
{
  static char src[4200], val[4096];
  memset (val, 'b', 3000);
  val[3000] = '\0';
  snprintf (src, sizeof src, "\"%s\"", val);
  SEQ (src, X_STR (val), X_EOF);
}

static void
test_strings_escapes (void)
{
  SEQ ("\"a\\nb\"", X_STR ("a\nb"), X_EOF);
  SEQ ("\"\\n\"", X_STR ("\n"), X_EOF);
  SEQ ("\"\\t\"", X_STR ("\t"), X_EOF);
  SEQ ("\"\\r\"", X_STR ("\r"), X_EOF);
  SEQ ("\"\\\\\"", X_STR ("\\"), X_EOF);
  SEQ ("\"\\\"\"", X_STR ("\""), X_EOF);
  SEQ ("\"\\\\n\"", X_STR ("\\n"), X_EOF); /* backslash, then letter n */
  SEQ ("\"x\\ny\\tz\"", X_STR ("x\ny\tz"), X_EOF);
  SEQ ("\"\\\\\\\\\"", X_STR ("\\\\"), X_EOF);
  SEQ ("\"end\\\\\"", X_STR ("end\\"), X_EOF);
  SEQ ("\"\\\"quoted\\\"\"", X_STR ("\"quoted\""), X_EOF);
  SEQ ("\"\\n\\n\\n\"", X_STR ("\n\n\n"), X_EOF);
}

static void
test_strings_invalid (void)
{
  SEQ ("\"abc", X_ERR); /* unterminated */
  SEQ ("\"", X_ERR);
  SEQ ("\"abc\n\"", X_ERR); /* real line break inside */
  SEQ ("\"abc\n", X_ERR);
  SEQ ("\"abc\\\"", X_ERR); /* escaped closing quote -> unterminated */
  SEQ ("\"\\q\"", X_ERR);   /* unknown escapes */
  SEQ ("\"\\x41\"", X_ERR);
  SEQ ("\"\\0\"", X_ERR);
  SEQ ("\"\\'\"", X_ERR);
  SEQ ("\"\\u0041\"", X_ERR);
  SEQ ("\"\\ \"", X_ERR);
  SEQ ("\"\\", X_ERR);
}

/* ------------------------------------------- multi-line string literals ---
 */

static void
test_multiline_valid (void)
{
  SEQ ("\"\"\"abc\"\"\"", X_STR ("abc"), X_EOF);
  SEQ ("\"\"\"\"\"\"", X_STR (""), X_EOF);
  SEQ ("\"\"\"a b\"\"\"", X_STR ("a b"), X_EOF);
  SEQ ("\"\"\"line1\nline2\"\"\"", X_STR ("line1\nline2"), X_EOF);
  SEQ ("\"\"\"\n\n\"\"\"", X_STR ("\n\n"), X_EOF);
  SEQ ("\"\"\"a\tb\"\"\"", X_STR ("a\tb"), X_EOF);
  SEQ ("\"\"\"x\"\"\" y", X_STR ("x"), X_ID ("y"), X_EOF);
  SEQ ("\"\"\"// c\"\"\"", X_STR ("// c"), X_EOF);
  SEQ ("\"\"\"/* c */\"\"\"", X_STR ("/* c */"), X_EOF);
  SEQ ("\"\"\"$x\"\"\"", X_STR ("$x"), X_EOF);
  /* example from the specification: escapes are NOT evaluated */
  SEQ ("\"\"\"A\nhoj s\\nvete\n\"\"\"", X_STR ("A\nhoj s\\nvete\n"), X_EOF);
  SEQ ("\"\"\"a\\tb\"\"\"", X_STR ("a\\tb"), X_EOF);
  SEQ ("\"\"\"a\\\\b\"\"\"", X_STR ("a\\\\b"), X_EOF);
}

static void
test_multiline_embedded_quotes (void)
{
  SEQ ("\"\"\"a\"\"b\"\"\"", X_STR ("a\"\"b"), X_EOF);
  SEQ ("\"\"\"a\"b\"\"\"", X_STR ("a\"b"), X_EOF);
  SEQ ("\"\"\"say \"hi\" now\"\"\"", X_STR ("say \"hi\" now"), X_EOF);
  SEQ ("\"\"\"a\"\nb\"\"\"", X_STR ("a\"\nb"), X_EOF);
  SEQ ("\"\"\"a\" \"\"\"", X_STR ("a\" "), X_EOF);
  SEQ ("\"\"\"a\\\"b\"\"\"", X_STR ("a\\\"b"), X_EOF);
}

static void
test_multiline_invalid (void)
{
  SEQ ("\"\"\"", X_ERR);
  SEQ ("\"\"\"\"", X_ERR);
  SEQ ("\"\"\"abc", X_ERR);
  SEQ ("\"\"\"abc\"", X_ERR);
  SEQ ("\"\"\"abc\"\"", X_ERR);
  SEQ ("\"\"\"abc\n", X_ERR);
}

/* ------------------------------------------------------ token streams --- */

static void
test_token_streams (void)
{
  SEQ ("def foo Int 42 3.5 \"s\"", X_KW (KEYWORD_DEF), X_ID ("foo"),
       X_KW (KEYWORD_INT), X_INT (42), X_DBL (3.5), X_STR ("s"), X_EOF);
  SEQ ("val x  var y", X_KW (KEYWORD_VAL), X_ID ("x"), X_KW (KEYWORD_VAR),
       X_ID ("y"), X_EOF);
  SEQ ("a1 b2 c3", X_ID ("a1"), X_ID ("b2"), X_ID ("c3"), X_EOF);
  SEQ ("1 2.5 \"x\" y return", X_INT (1), X_DBL (2.5), X_STR ("x"), X_ID ("y"),
       X_KW (KEYWORD_RETURN), X_EOF);
  SEQ ("import ifj", X_KW (KEYWORD_IMPORT), X_ID ("ifj"), X_EOF);
  SEQ ("\"\"\"m\"\"\" \"s\" 1", X_STR ("m"), X_STR ("s"), X_INT (1), X_EOF);
}

/* ---------------------------------------------------- unknown characters ---
 */

static void
test_unknown_characters (void)
{
  const char *bad[] = { "#",
                        "`",
                        "~",
                        "^",
                        "?",
                        "\\",
                        "$",
                        "\x01",
                        "\x7f",
                        "\x80",
                        "\xC3\xA9" /* e-acute */,
                        "\xE2\x82\xAC" /* euro */,
                        "`x`" };
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    SEQ (bad[i], X_ERR);
  SEQ ("a #", X_ID ("a"), X_ERR);
  SEQ ("\"a\" #", X_STR ("a"), X_ERR);
}

int
main (int argc, char **argv)
{
  t_init (argc, argv);
  RUN (test_api_null_pointer);
  RUN (test_keyword_table_init);
  RUN (test_create_token_str_attr_null_arguments);
  RUN (test_create_token_str_attr_sets_type_and_value);
  RUN (test_create_token_str_attr_copies_the_string);
  RUN (test_create_token_str_attr_long_string);
  RUN (test_create_token_str_attr_independent_tokens);
  RUN (test_eof_and_whitespace);
  RUN (test_identifiers_valid);
  RUN (test_identifiers_long);
  RUN (test_identifiers_terminated_by_other_tokens);
  RUN (test_keywords_all);
  RUN (test_keywords_in_sequence);
  RUN (test_keywords_are_case_sensitive);
  RUN (test_keywords_prefix_suffix_are_identifiers);
  RUN (test_ints_valid);
  RUN (test_ints_invalid);
  RUN (test_doubles_valid);
  RUN (test_doubles_exponent);
  RUN (test_doubles_suffix);
  RUN (test_doubles_invalid);
  RUN (test_strings_valid);
  RUN (test_strings_comment_markers_and_dollars_are_text);
  RUN (test_strings_long);
  RUN (test_strings_escapes);
  RUN (test_strings_invalid);
  RUN (test_multiline_valid);
  RUN (test_multiline_embedded_quotes);
  RUN (test_multiline_invalid);
  RUN (test_token_streams);
  RUN (test_unknown_characters);
  return t_summary ("scanner");
}

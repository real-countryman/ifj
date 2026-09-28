/**
 * @file tests/scanner-tests.c
 * @brief Scanner tests using actual scanner.c implementation
 * @author Michal Holeša
 */

#include "../../src/error.h"
#include "../../src/scanner.h"
#include "../../src/dstring.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void
set_scanner_input (const char *input)
{
  FILE *f = fopen ("test_input.tmp", "w");
  if (f != NULL)
    {
      fputs (input, f);
      fclose (f);
      freopen ("test_input.tmp", "r", stdin);
    }
}

void
test_multiline_strings ()
{
  set_scanner_input ("\"\"\"Riadok1\nRiadok2\tTab\"\"\"");
  token_t t;
  int res = get_next_token (&t);

  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_STRING);
  assert (strcmp (t.att.string, "Riadok1\nRiadok2\tTab") == 0);
  free (t.att.string);

  printf ("TEST multiline_strings passed\n");
}

void
test_escape_sequences ()
{
  set_scanner_input ("\"Ahoj\\nSvet\\t\\\\\"");
  token_t t;
  int res = get_next_token (&t);

  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_STRING);
  assert (strcmp (t.att.string, "Ahoj\nSvet\t\\") == 0);
  free (t.att.string);

  printf ("TEST escape_sequences passed\n");
}

void
test_numbers_with_underscores_and_suffixes ()
{
  set_scanner_input ("1_000_000 3.14_15e-2D");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_INT);
  assert (t.att.integer == 1000000);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_DOUBLE);
  assert (t.att.decimal > 0.0314 && t.att.decimal < 0.0315);

  printf ("TEST numbers_with_underscores_and_suffixes passed\n");
}

void
test_keywords_and_spaces ()
{
  set_scanner_input ("   def \t while  \n return");
  token_t t;

  assert (get_next_token (&t) == EXIT_SUCCESS);
  assert (t.type == TYPE_KEYWORD);
  assert (t.att.keyword == KEYWORD_DEF);

  assert (get_next_token (&t) == EXIT_SUCCESS);
  assert (t.type == TYPE_KEYWORD);
  assert (t.att.keyword == KEYWORD_WHILE);

  assert (get_next_token (&t) == EXIT_SUCCESS);
  assert (t.type == TYPE_KEYWORD);
  assert (t.att.keyword == KEYWORD_RETURN);

  printf ("TEST keywords_and_spaces passed\n");
}

void
test_implemented_features ()
{
  set_scanner_input ("identifikator 123 4.56e-2");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_IDENTIFIER);
  assert (strcmp (t.att.string, "identifikator") == 0);
  free (t.att.string);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_INT);
  assert (t.att.integer == 123);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_DOUBLE);
  assert (t.att.decimal > 0.045 && t.att.decimal < 0.046);

  printf ("TEST implemented_features passed\n");
}

void
test_variable ()
{
  set_scanner_input ("val x=67");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_KEYWORD);
  assert (t.att.keyword == KEYWORD_VAL);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_IDENTIFIER);
  assert (strcmp (t.att.string, "x") == 0);
  free (t.att.string);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_ASSIGN);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_INT);
  assert (t.att.integer == 67);

  printf ("TEST variable passed\n");
}

void
test_literals ()
{
  set_scanner_input ("2.00 \"ahoj\"");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_DOUBLE);
  assert (t.att.decimal == 2.00);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_STRING);
  assert (strcmp (t.att.string, "ahoj") == 0);
  free (t.att.string);

  printf ("TEST literals passed\n");
}

void
test_operators_unit ()
{
  set_scanner_input ("<= != ()");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_LEQ);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_NEQ);

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_UNIT);

  printf ("TEST operators_unit passed\n");
}

void
test_valid_double ()
{
  set_scanner_input ("2.0");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == EXIT_SUCCESS);
  assert (t.type == TYPE_DOUBLE);
  assert (t.att.decimal == 2.0);

  printf ("TEST valid_double passed\n");
}

void
test_invalid_double ()
{
  set_scanner_input ("2.");
  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == SCANNER_ERR);

  printf ("TEST invalid_double passed\n");
}

int
main ()
{
  test_implemented_features ();
  test_invalid_double ();
  test_valid_double ();

  test_multiline_strings ();
  test_escape_sequences ();
  test_numbers_with_underscores_and_suffixes ();
  test_keywords_and_spaces ();

  // test_variable ();
  // test_literals ();
  // test_operators_unit ();

  return 0;
}
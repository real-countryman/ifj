/**
 * @file tests/scanner-tests.c
 * @brief Scanner tests template using manual struct filling
 * @author Michal Holeša
 */

#include "../src/error.h"
#include "../src/scanner.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_TOKENS 10
static token_t mock_tokens[MAX_TOKENS];
static Attribute mock_attributes[MAX_TOKENS];
static int current_token_idx = 0;
static int total_tokens = 0;
static int force_error = 0;

// Helper function for reset before each test
void
reset_mock_tokens ()
{
  current_token_idx = 0;
  total_tokens = 0;
  force_error = 0;
}

// Helper function to fill type and attributes
void
add_mock_token (TokenType type)
{
  mock_tokens[total_tokens].type = type;
  mock_tokens[total_tokens].att = &mock_attributes[total_tokens];
  total_tokens++;
}

// Mocking scanner until implemented
int
get_next_token (token_t *t)
{
  if (force_error != 0)
    {
      return force_error;
    }

  if (current_token_idx < total_tokens)
    {
      *t = mock_tokens[current_token_idx++];
      return 0;
    }
  return SCANNER_ERR;
}

// Test with variable (val x=67)
void
test_variable ()
{
  reset_mock_tokens ();
  add_mock_token (TYPE_KEYWORD);
  mock_tokens[0].att->keyword = KEYWORD_VAL;
  add_mock_token (TYPE_IDENTIFIER);
  mock_tokens[1].att->string = "x";
  add_mock_token (TYPE_ASSIGN);
  add_mock_token (TYPE_INT);
  mock_tokens[3].att->integer = 67;

  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_KEYWORD);
  assert (t.att->keyword == KEYWORD_VAL);

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_IDENTIFIER);
  assert (strcmp (t.att->string, "x") == 0);

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_ASSIGN);

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_INT);
  assert (t.att->integer == 67);

  printf ("TEST variable passed\n");
}

// Test with literals ("2.00 \"ahoj\")
void
test_literals ()
{
  reset_mock_tokens ();
  add_mock_token (TYPE_DOUBLE);
  mock_tokens[0].att->decimal = 2.00;
  add_mock_token (TYPE_STRING);
  mock_tokens[1].att->string = "ahoj";

  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_DOUBLE);
  assert (t.att->decimal == 2.00);

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_STRING);
  assert (strcmp (t.att->string, "ahoj") == 0);

  printf ("TEST literals passed\n");
}

// Test with operators (<= != ())
void
test_operators_unit ()
{
  reset_mock_tokens ();
  add_mock_token (TYPE_LEQ);
  add_mock_token (TYPE_NEQ);
  add_mock_token (TYPE_UNIT);

  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_LEQ);

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_NEQ);

  res = get_next_token (&t);
  assert (res == 0);
  assert (t.type == TYPE_UNIT);

  printf ("TEST operators_unit passed\n");
}

// Test to end in failure
void
test_failure ()
{
  reset_mock_tokens ();
  force_error = SCANNER_ERR;

  token_t t;
  int res;

  res = get_next_token (&t);
  assert (res == SCANNER_ERR);

  printf ("TEST failure passed\n");
}

int
main ()
{
  test_variable ();
  test_literals ();
  test_operators_unit ();

  test_failure ();
  return 0;
}
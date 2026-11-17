/**
 * @file tests/integration/test_integration.c
 * @brief End-to-end tests of the front end: the real scanner (scanner.c),
 *        parser (parser.c) and expression parser (expression.c) linked
 *        together, nothing mocked.
 *
 * Every test writes an IFJ26 program to stdin and calls parse():
 *   - accepted program:  parse() returns EXIT_SUCCESS and the whole input
 *                        was read,
 *   - syntax error:      exit code 2 (SYNTAX_ERR),
 *   - lexical error:     exit code 1 (SCANNER_ERR).
 * Programs are written to be semantically valid where that is cheap, so
 * adding semantic checks later does not break them.
 *
 * The mocked suites test each module on its own:
 *   tests/parser/expression          expression.c with a scripted scanner
 *   tests/parser_expression_mocking  parser.c with a scripted scanner and a
 *                                    fake expression parser
 * This suite checks that they work together on real source text, with a
 * focus on statements that start with an identifier: parser.c reads the
 * token after the identifier and hands both tokens to
 * parse_expression(next_token, lookahead_token).
 *
 * Test cases are tagged: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW
 * PARAMLISTS INTERPOLATEDS (LISTS, LAMBDAS and ALGEBDT are not covered).
 * Skip extensions that are not implemented yet, e.g.
 *     make test EXCLUDE="INTERPOLATEDS PARAMLISTS"
 * A test case group with several tags needs all of those extensions.
 *
 * The "examples" groups are the official IFJ26 example programs (the same
 * ones as tests/scanner/scanner-ifj26-examples.c).
 *
 * Tests rely on Check's fork mode: the scanner keeps its state in static
 * variables, so every test needs a fresh process.
 */

#include "error.h"
#include "parser.h"

#include <check.h>
#include <stdio.h>
#include <stdlib.h>

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

/* Replace stdin by a stream that contains exactly `src`. */
static void feed(const char *src) {
  FILE *f = tmpfile();
  ck_assert_msg(f != NULL, "tmpfile() failed");
  fputs(src, f);
  rewind(f);
  stdin = f;
}

static void expect_accept(const char *src) {
  feed(src);
  int rc = parse();
  ck_assert_int_eq(rc, EXIT_SUCCESS);
  ck_assert_msg(getc(stdin) == EOF,
                "parse() returned before the end of the input");
}

/* the test is registered as an exit test, so returning is a failure */
static void expect_reject(const char *src) {
  feed(src);
  parse();
  ck_abort_msg("parse() accepted a program that must be rejected");
}

/* the program must be accepted */
#define ACCEPT(name, src)                                                      \
  START_TEST(name) { expect_accept(src); }                                     \
  END_TEST

/* the program must end the compiler; the exit code is chosen when the test
 * is registered (T_SYNTAX / T_LEX) */
#define REJECT(name, src)                                                      \
  START_TEST(name) { expect_reject(src); }                                     \
  END_TEST

/* program building blocks */
#define PROLOG "import ifj26.*\n"
/* the statements (indented by two spaces) form the body of @main */
#define IN_MAIN(body) PROLOG "\n@main def run(): Unit =\n" body

/* ================================================================== */
/* base: program structure                                             */
/* ================================================================== */

ACCEPT(prog_prolog_only, PROLOG)
ACCEPT(prog_prolog_without_newline, "import ifj26.*")
ACCEPT(prog_comments_and_blank_lines,
       "// leading comment\n"
       "\n"
       "import ifj26.*  // prolog\n"
       "\n"
       "/* block\n"
       "   comment */\n"
       "@main def run(): Unit =\n"
       "\n"
       "  // comment line inside the body\n"
       "  print(1)\n"
       "\n")
ACCEPT(prog_one_line_function, PROLOG "def f(a: Int): Int = a + 1\n")
ACCEPT(prog_one_line_function_at_eof, PROLOG "def f(a: Int): Int = a * 2")
ACCEPT(prog_several_functions,
       PROLOG "def f(a: Int): Int = a + 1\n"
              "\n"
              "def g(a: Int, b: Int): Int =\n"
              "  val c = a * b\n"
              "  return c\n"
              "\n"
              "@main def run(): Unit =\n"
              "  print(1)\n")
ACCEPT(prog_main_without_trailing_newline, IN_MAIN("  print(1)"))
ACCEPT(prog_if_else_while,
       IN_MAIN("  var i = 0\n"
               "  while i < 3 do\n"
               "    if i == 1 then\n"
               "      print(\"one\")\n"
               "    else\n"
               "      print(i)\n"
               "    i = i + 1\n"
               "  print(\"done\")\n"))
ACCEPT(prog_return_without_value,
       PROLOG "def f(a: Int): Unit =\n"
              "  print(a)\n"
              "  return\n")
ACCEPT(prog_unit_statement,
       IN_MAIN("  if 1 < 2 then\n"
               "    print(1)\n"
               "  else\n"
               "    ()\n"))

REJECT(prog_empty_input, "")
REJECT(prog_missing_prolog, "@main def run(): Unit =\n  print(1)\n")
REJECT(prog_statement_at_top_level, PROLOG "print(1)\n")
REJECT(prog_assignment_at_top_level, PROLOG "x = 1\n")
REJECT(prog_def_missing_assign, PROLOG "def f(a: Int): Int\n  a\n")
REJECT(prog_unexpected_indent, IN_MAIN("  print(1)\n    print(2)\n"))
REJECT(prog_if_missing_then, IN_MAIN("  if 1 < 2\n    print(1)\n"))
REJECT(prog_while_missing_do, IN_MAIN("  while 1 < 2\n    print(1)\n"))

/* ================================================================== */
/* base: statements that start with an identifier                      */
/* parser.c reads the second token and hands both to the expression    */
/* parser, unless the second token is '='.                             */
/* ================================================================== */

/* function call statement: (print, '(') */
ACCEPT(id_call, IN_MAIN("  print(1)\n"))
ACCEPT(id_call_identifier_arg, IN_MAIN("  val x = 1\n  print(x)\n"))
ACCEPT(id_call_string_arg, IN_MAIN("  print(\"hello\\n\")\n"))
ACCEPT(id_call_no_args, IN_MAIN("  readInt()\n"))
ACCEPT(id_call_two_args,
       IN_MAIN("  val s = \"abc\"\n  val c = ord(s, 1)\n  ord(s, c)\n"))
ACCEPT(id_calls_one_per_line,
       IN_MAIN("  print(1)\n  print(2)\n  print(3)\n"))
/* inside parentheses LF is whitespace; continuation lines must be indented
 * more than the line with the statement */
ACCEPT(id_call_args_over_several_lines,
       IN_MAIN("  val s = \"abc\"\n  ord(\n    s,\n    1\n    )\n  print(s)\n"))
/* spec 1.2: trailing comma only directly before ')' after a line break */
ACCEPT(tc_call_args,
       IN_MAIN("  val s = \"abc\"\n  ord(\n    s,\n    1,\n    )\n"))
ACCEPT(tc_call_args_comment,
       IN_MAIN("  val s = \"abc\"\n  ord(\n    s,\n    1, // c\n    )\n"))
ACCEPT(tc_params,
       PROLOG "def f(\n  a: Int,\n  b: Int,\n  ): Int = a\n\n@main def run(): Unit =\n  print(1)\n")
REJECT(tc_call_args_one_line, IN_MAIN("  val s = \"abc\"\n  ord(s, 1,)\n"))
REJECT(tc_params_one_line,
       PROLOG "def f(a: Int,): Int = a\n\n@main def run(): Unit =\n  print(1)\n")
REJECT(tc_call_double_comma, IN_MAIN("  print(1,,\n    )\n"))
ACCEPT(id_call_with_comment, IN_MAIN("  print(1)  // comment\n"))

/* assignment: (x, '=') is not an expression */
ACCEPT(id_assign_literal, IN_MAIN("  var x = 1\n  x = 2\n"))
ACCEPT(id_assign_self_plus_one, IN_MAIN("  var x = 1\n  x = x + 1\n"))
ACCEPT(id_assign_call, IN_MAIN("  var x = 1\n  x = readInt()\n"))
ACCEPT(id_assign_parens,
       IN_MAIN("  var x = 1\n  x = (x + 2) * (x - 3) / 4\n"))
ACCEPT(id_assign_unary_minus, IN_MAIN("  var x = 1\n  x = -x\n"))
ACCEPT(id_assign_then_call,
       IN_MAIN("  var x = 1\n  x = x * 2\n  print(x)\n"))
ACCEPT(id_assign_string,
       IN_MAIN("  var s = \"a\"\n  s = s + \"b\"\n  print(s)\n"))

/* expression statement as the last line (value of the function) */
ACCEPT(id_expr_plus, PROLOG "def f(a: Int): Int =\n  a + 1\n")
ACCEPT(id_expr_minus_is_binary, PROLOG "def f(a: Int): Int =\n  a - 1\n")
ACCEPT(id_expr_mul_precedence, PROLOG "def f(a: Int): Int =\n  a * 2 + a\n")
ACCEPT(id_expr_parens, PROLOG "def f(a: Int): Int =\n  a * (a + 1)\n")
ACCEPT(id_expr_compare, PROLOG "def f(a: Int): Int =\n  print(a < 1)\n  a\n")
ACCEPT(id_expr_after_statements,
       PROLOG "def f(a: Int): Int =\n"
              "  val b = a * 2\n"
              "  print(b)\n"
              "  b + a\n")
ACCEPT(id_expr_at_eof, PROLOG "def f(a: Int): Int =\n  a + 1")

/* a bare identifier: the second token already ends the expression */
ACCEPT(id_bare, PROLOG "def f(a: Int): Int =\n  a\n")
ACCEPT(id_bare_at_eof, PROLOG "def f(a: Int): Int =\n  a")
ACCEPT(id_bare_with_comment, PROLOG "def f(a: Int): Int =\n  a  // value\n")
ACCEPT(id_bare_then_function,
       PROLOG "def f(a: Int): Int =\n"
              "  a\n"
              "\n"
              "def g(b: Int): Int =\n"
              "  b\n")

/* ';' separated statements */
ACCEPT(id_semicolon_calls, IN_MAIN("  print(1); print(2)\n"))
ACCEPT(id_semicolon_assign_call,
       IN_MAIN("  var x = 1\n  x = 2; print(x)\n"))
ACCEPT(id_semicolon_bare, PROLOG "def f(a: Int): Int =\n  print(a); a\n")

/* identifier statement right after a block */
ACCEPT(id_after_if_block,
       IN_MAIN("  val x = 1\n"
               "  if x < 2 then\n"
               "    print(1)\n"
               "  else\n"
               "    print(2)\n"
               "  print(3)\n"))
ACCEPT(id_after_while_block,
       IN_MAIN("  var i = 0\n"
               "  while i < 3 do\n"
               "    i = i + 1\n"
               "  i = 0\n"
               "  print(i)\n"))
ACCEPT(id_inside_nested_blocks,
       IN_MAIN("  var i = 0\n"
               "  while i < 3 do\n"
               "    if i == 1 then\n"
               "      i = i + 2\n"
               "    else\n"
               "      i = i + 1\n"
               "    print(i)\n"))
ACCEPT(id_in_if_branches_as_value,
       PROLOG "def f(a: Int): Int =\n"
              "  if a < 0 then\n"
              "    return 0\n"
              "  else\n"
              "    a\n")

/* errors in statements that start with an identifier */
REJECT(id_bad_literal_after_id, IN_MAIN("  x 5\n"))
REJECT(id_bad_two_identifiers, IN_MAIN("  x y\n"))
REJECT(id_bad_call_then_call, IN_MAIN("  print(1) print(2)\n"))
REJECT(id_bad_assign_to_expression, IN_MAIN("  var a = 1\n  a + 1 = 2\n"))
REJECT(id_bad_assign_empty_rhs, IN_MAIN("  var x = 1\n  x =\n"))
REJECT(id_bad_assign_twice, IN_MAIN("  var x = 1\n  x = = 2\n"))
REJECT(id_bad_assign_chain, IN_MAIN("  var x = 1\n  var y = 1\n  x = y = 2\n"))
REJECT(id_bad_compound_assign, IN_MAIN("  var x = 1\n  x + = 1\n"))
REJECT(id_bad_type_annotation, IN_MAIN("  x: Int = 1\n"))
REJECT(id_bad_trailing_operator, PROLOG "def f(a: Int): Int =\n  a +\n")
REJECT(id_bad_unclosed_call, IN_MAIN("  print(1\n"))
REJECT(id_bad_extra_paren, IN_MAIN("  print(1))\n"))
REJECT(id_bad_missing_comma, IN_MAIN("  ord(\"a\" 1)\n"))
REJECT(id_bad_literal_assign, IN_MAIN("  1 = 2\n"))
REJECT(id_bad_keyword_after_id, IN_MAIN("  x val\n"))
REJECT(id_bad_indent_after_id, IN_MAIN("  x\n    y\n"))

/* ================================================================== */
/* base: lexical errors are passed on with exit code 1                 */
/* ================================================================== */

REJECT(lex_bad_char_in_expression, IN_MAIN("  val x = 1 # 2\n"))
REJECT(lex_unclosed_string, IN_MAIN("  print(\"abc)\n"))
REJECT(lex_bad_number, IN_MAIN("  val x = 1_\n"))
REJECT(lex_single_ampersand, IN_MAIN("  val x = 1 & 2\n"))
/* the token parser.c reads after the identifier is broken */
REJECT(lex_error_after_identifier, IN_MAIN("  x #\n"))
REJECT(lex_error_after_assign, IN_MAIN("  var x = 1\n  x = #\n"))
REJECT(lex_bad_dedent, IN_MAIN("    print(1)\n  print(2)\n"))
/* a line inside parentheses that is not indented more than the statement */
REJECT(lex_paren_continuation_not_indented, IN_MAIN("  print(\n    1\n  )\n"))

/* ================================================================== */
/* extensions                                                          */
/* ================================================================== */

/* FUNEXP: any expression as an argument, calls inside expressions */
ACCEPT(fx_call_statement_expr_arg, IN_MAIN("  print(1 + 2 * 3)\n"))
ACCEPT(fx_call_statement_nested,
       IN_MAIN("  val s = \"abc\"\n  print(chr(ord(s, 0)))\n"))
ACCEPT(fx_call_statement_many_args,
       IN_MAIN("  val s = \"abcdef\"\n  print(subStr(s, 1 + 1, strLength(s) - 1))\n"))
ACCEPT(fx_assign_call_in_expr,
       IN_MAIN("  var x = 1\n  x = readInt() + 2 * readInt()\n"))
ACCEPT(fx_id_expr_with_call,
       PROLOG "def f(a: Int): Int =\n  a + f(a - 1)\n")
REJECT(fx_bad_unclosed_nested_call, IN_MAIN("  print(chr(1)\n"))

/* BOOLTHEN */
ACCEPT(bt_assign_logic,
       IN_MAIN("  var b = true\n  b = !b && (1 < 2 || false)\n  print(b)\n"))
ACCEPT(bt_if_without_else,
       IN_MAIN("  val b = true\n  if b then\n    print(1)\n  print(2)\n"))
ACCEPT(bt_else_if,
       IN_MAIN("  val x = 1\n"
               "  if x < 0 then\n"
               "    print(1)\n"
               "  else if x == 0 then\n"
               "    print(2)\n"
               "  else\n"
               "    print(3)\n"))
ACCEPT(bt_id_expr_logic,
       PROLOG "def f(a: Boolean, b: Boolean): Boolean =\n  a && !b\n")

/* CONTROL (+ BOOLTHEN) */
ACCEPT(ctl_assign_if_expression,
       IN_MAIN("  var x = 1\n  x = if x < 0 then 0 else x\n  print(x)\n"))
ACCEPT(ctl_one_line_for_call,
       IN_MAIN("  for i <- 1 to 3 do print(i)\n"))
ACCEPT(ctl_for_block_with_assignment,
       IN_MAIN("  var sum = 0\n"
               "  for i <- 0 until 10 by 2 do\n"
               "    sum = sum + i\n"
               "  print(sum)\n"))

/* VALMEM */
ACCEPT(vm_member_in_assignment,
       IN_MAIN("  val n = 3.5\n  var t = 0\n  t = n.floor.toInt\n"))
ACCEPT(vm_member_statement, PROLOG "def f(a: Int): String =\n  a.toString\n")

/* EXTKW: method call as a statement, (n, '.') */
ACCEPT(ext_method_call_statement,
       PROLOG "extension (value: Int)\n"
              "  def show(): Unit = print(value)\n"
              "\n"
              "@main def run(): Unit =\n"
              "  val n = 6\n"
              "  n.show()\n")

/* INTERPOLATEDS */
ACCEPT(interp_call_statement,
       IN_MAIN("  val x = 1\n  print(s\"x = $x\")\n"))

/* PARAMLISTS */
ACCEPT(pl_call_statement_lists,
       PROLOG "def add(a: Int)(b: Int): Int = a + b\n"
              "\n"
              "@main def run(): Unit =\n"
              "  print(add(1)(2))\n")

/* ================================================================== */
/* the official IFJ26 example programs                                 */
/* ================================================================== */

/* basic/factorial.scala */
ACCEPT(example_basic_factorial,
    "// Zakladni zadani: vstup, val/var, podminky, cyklus, funkce, rekurze.\n"
    "import ifj26.*\n"
    "\n"
    "def factorialIterative(n: Int): Int =\n"
    "  var result = 1  // promenne\n"
    "  var i: Int = 2\n"
    "  while i <= n do\n"
    "    result = result * i\n"
    "    i = i + 1\n"
    "  result\n"
    "\n"
    "def factorialRecursive(n: Int): Int =\n"
    "  if n <= 1 then\n"
    "    return 1\n"
    "  else\n"
    "    val previous = n - 1\n"
    "    val smaller = factorialRecursive(previous)  // v zakl. zadani nelze vyraz pouzit jako arg. funkce\n"
    "    return n * smaller\n"
    "\n"
    "@main def factorialExample(): Unit =\n"
    "  val n = readInt()  // nemodifikovatelna promenna\n"
    "  // Int je ve Scale 32b - vice nez 12! by preteklo.\n"
    "  // V IFJ chovani v krajnich situacich (pre-/podteceni) prilis netestujeme,\n"
    "  // ale je vhodne se k tomu nejak konkretne pri implementaci postavit.\n"
    "  if n < 0 then\n"
    "    print(\"Use an integer from 0 to 12.\\n\")\n"
    "  else\n"
    "    if n > 12 then\n"
    "      print(\"Use an integer from 0 to 12.\\n\")\n"
    "    else\n"
    "      val iterative = factorialIterative(n)\n"
    "      val recursive = factorialRecursive(n)\n"
    "      print(\"iterative: \")\n"
    "      print(iterative)\n"
    "      print(\"\\nrecursive: \")\n"
    "      print(recursive)\n"
    "      print(\"\\n\")\n")

/* basic/strings.scala */
ACCEPT(example_basic_strings,
    "// Zakladni zadani: retezce, vestavene funkce, return, implicitni konverze Int->Double\n"
    "import ifj26.*\n"
    "\n"
    "def withoutLineFeed(text: String): String =\n"
    "  val length = strLength(text)\n"
    "  if length == 0 then\n"
    "    return text\n"
    "  else\n"
    "    val last = length - 1\n"
    "    val code = ord(text, last)\n"
    "    if code == 10 then\n"
    "      return subStr(text, 0, last)\n"
    "    else\n"
    "      return text\n"
    "\n"
    "def reverse(text: String): String =\n"
    "  val length = strLength(text)\n"
    "  var index = length - 1\n"
    "  var result = \"\"\n"
    "  while index >= 0 do\n"
    "    val code = ord(text, index)\n"
    "    val character = chr(code)\n"
    "    result = result + character // konkatenace\n"
    "    index = index - 1\n"
    "  result\n"
    "\n"
    "def prefix(text: String): String =\n"
    "  val length = strLength(text)\n"
    "  var end = length\n"
    "  if length > 3 then\n"
    "    end = 3\n"
    "  else  // podminka ma v zakladnim zadani vzdy obe vetve\n"
    "    ()\n"
    "  if length == 0 then\n"
    "    return \"\"\n"
    "  else\n"
    "    return subStr(text, 0, end)\n"
    "\n"
    "// length se implicitne prevede na Double, protoze prava strana deleni\n"
    "// obsahuje Double\n"
    "def halfLength(length: Int): Double = length / 2.0\n"
    "\n"
    "def showLine(text: String): Unit =\n"
    "  print(text)\n"
    "  print(\"\\n\")\n"
    "\n"
    "@main def stringsExample(): Unit =\n"
    "  val raw = readLine()\n"
    "  val text = withoutLineFeed(raw)\n"
    "  val backwards = reverse(text)\n"
    "  val first = prefix(text)\n"
    "  val length = strLength(text)\n"
    "  val half = halfLength(length)\n"
    "  val halfText = toStr(half)\n"
    "  showLine(backwards)\n"
    "  showLine(first)\n"
    "  print(\"length: \")\n"
    "  print(length)\n"
    "  print(\"\\nhalf: \")\n"
    "  showLine(halfText)\n")

/* extensions/funexp.scala */
ACCEPT(example_funexp,
    "// Rozsireni FUNEXP\n"
    "import ifj26.*\n"
    "\n"
    "def traced(value: Int): Int =\n"
    "  print(\"[\")\n"
    "  print(value)\n"
    "  print(\"]\")\n"
    "  value\n"
    "\n"
    "@main def funexpExample(): Unit =\n"
    "  val result = traced(2) + 3 * traced(traced(4) + 1)  // vyrazy jako argumenty, volani uvnitr vyrazu\n"
    "  // na vystupu si povsimnete, v jakem poradi jsou funkce volany!\n"
    "  print(\"\\nresult: \")\n"
    "  print(toStr(result))\n"
    "  print(\"\\n\")\n")

/* extensions/boolthen.scala */
ACCEPT(example_boolthen,
    "// Rozsireni BOOLTHEN\n"
    "import ifj26.*\n"
    "\n"
    "def negate(value: Boolean): Boolean = !value\n"
    "\n"
    "@main def boolthenExample(): Unit =\n"
    "  val enabled = readBoolean()\n"
    "  var divisor = 0\n"
    "  if enabled then\n"
    "    divisor = 2\n"
    "  else\n"
    "    ()\n"
    "  val safe = divisor != 0 && (10 / divisor > 1)\n"
    "  val inverted = negate(enabled)\n"
    "  val either = enabled || inverted\n"
    "  print(\"safe: \")\n"
    "  print(safe)\n"
    "  print(\"\\neither: \")\n"
    "  print(either)\n"
    "  print(\"\\n\")\n"
    "  if safe then\n"
    "    print(\"ready\\n\")\n"
    "  else if enabled then\n"
    "    print(\"blocked\\n\")\n"
    "  else\n"
    "    print(\"disabled\\n\")\n"
    "  if !enabled then  // podpora podminek bez vetve else\n"
    "    print(\"input was false\\n\")\n")

/* extensions/control.scala */
ACCEPT(example_control,
    "// Rozsireni CONTROL (+ vyzadovane BOOLTHEN).\n"
    "import ifj26.*\n"
    "\n"
    "@main def controlExample(): Unit =\n"
    "  val limit = 9\n"
    "  val step = 2\n"
    "  val sign = if limit < 0 then -1 else if limit == 0 then 0 else 1  // podminka jako vyraz\n"
    "  var sum = 0\n"
    "  for  // for cyklus se strazemi\n"
    "    i <- 1 to limit by step\n"
    "    if i != 5\n"
    "    if i < 9\n"
    "  do\n"
    "    sum = sum + i\n"
    "  print(\"sign: \")\n"
    "  print(sign)\n"
    "  print(\"\\nsum: \")\n"
    "  print(sum)\n"
    "  print(\"\\ndescending:\")\n"
    "  for i <- 6 to 2 by -2 do\n"
    "    print(\" \")\n"
    "    print(i)\n"
    "  print(\"\\n\")\n"
    "  print(\"exclusive:\")\n"
    "  for i <- 0 until 3 do // jednoduchy for cyklus\n"
    "    print(\" \")\n"
    "    print(i)\n"
    "  print(\"\\n\")\n")

/* extensions/valmem.scala */
ACCEPT(example_valmem,
    "// Rozsireni VALMEM\n"
    "import ifj26.*\n"
    "\n"
    "@main def valmemExample(): Unit =\n"
    "  val number = -3.75\n"
    "  val truncated = number.toInt\n"
    "  val floored = number.floor\n"
    "  val floorInt = number.floor.toInt\n"
    "  val digits = truncated.toString\n"
    "  val length = \"IFJ26\".length\n"
    "  val done: Unit = ()\n"
    "  val unitText = done.toString\n"
    "  print(\"truncated: \")\n"
    "  print(digits)\n"
    "  print(\"\\nfloor: \")\n"
    "  print(floored)\n"
    "  print(\"\\nfloor Int: \")\n"
    "  print(floorInt)\n"
    "  print(\"\\nlength: \")\n"
    "  print(length)\n"
    "  print(\"\\nUnit: \")\n"
    "  print(unitText)\n"
    "  print(\"\\n\")\n")

/* extensions/interpolateds.scala */
ACCEPT(example_interpolateds,
    "// Rozsireni INTERPOLATEDS\n"
    "import ifj26.*\n"
    "\n"
    "@main def interpolatedsExample(): Unit =\n"
    "  val course = \"IFJ\"\n"
    "  val year = 26\n"
    "  val count = 2\n"
    "  val message = s\"$course$year: ${count + 1} examples cost $$0.\"\n"
    "  val multiline = s\"\"\"He said \"hello\", $course.\n"
    "Next year: ${year + 1}.\"\"\"\n"
    "  print(message)\n"
    "  print(\"\\n\")\n"
    "  print(multiline)\n"
    "  print(\"\\n\")\n")

/* extensions/extkw.scala */
ACCEPT(example_extkw,
    "// Rozsireni EXTKW\n"
    "import ifj26.*\n"
    "\n"
    "extension (value: Int)  // klicove slovo extension definuje metody na typu Int\n"
    "  def twice: Int = value * 2  // bezparametricka metoda (volana bez ())\n"
    "  def label(): String =  // metoda s prazdnym seznamem parametru (volana s ())\n"
    "    val text = toStr(value)\n"
    "    \"value=\" + text\n"
    "  def plus(other: Int): Int = value + other\n"
    "\n"
    "@main def extkwExample(): Unit =\n"
    "  val n = 6\n"
    "  val doubled = n.twice\n"
    "  val increased = n.plus(3)\n"
    "  val text = n.label()\n"
    "  print(text)\n"
    "  print(\"\\ntwice: \")\n"
    "  print(doubled)\n"
    "  print(\"\\nplus: \")\n"
    "  print(increased)\n"
    "  print(\"\\n\")\n")

/* extensions/paramlists.scala */
ACCEPT(example_paramlists,
    "// Rozsireni PARAMLISTS\n"
    "import ifj26.*\n"
    "\n"
    "// funkce bez seznamu parametru\n"
    "def answer: Int =\n"
    "  print(\"answer\\n\")\n"
    "  40\n"
    "\n"
    "// funkce se tremi seznamy parametru\n"
    "def add(left: Int)(middle: Int)(right: Int): Int = left + middle + right\n"
    "\n"
    "// funkce s jednim prazdnym seznamem parametru a druhym o jednom parametru\n"
    "def offset()(value: Int): Int = value + 1\n"
    "\n"
    "@main def paramlistsExample(): Unit =\n"
    "  // funkce 'answer' se vyhodnoti dvakrat!\n"
    "  val first = answer\n"
    "  val second = answer\n"
    "  val total = add(first)(second)(2)\n"
    "  val result = offset()(total)\n"
    "  print(result)\n"
    "  print(\"\\n\")\n")

/* ================================================================== */
/* Suite assembly                                                      */
/* ================================================================== */

static TCase *new_tcase(Suite *s, const char *name, const char *tags) {
  TCase *tc = tcase_create(name);
  tcase_set_tags(tc, tags);
  tcase_set_timeout(tc, 2); /* a hanging parser fails instead of blocking */
  suite_add_tcase(s, tc);
  return tc;
}

#define T(t) tcase_add_test(tc, t)
#define T_SYNTAX(t) tcase_add_exit_test(tc, t, SYNTAX_ERR)
#define T_LEX(t) tcase_add_exit_test(tc, t, SCANNER_ERR)

static Suite *integration_suite(void) {
  Suite *s = suite_create("scanner + parser + expression");
  TCase *tc;


  tc = new_tcase(s, "program", "base");
  T(prog_prolog_only);
  T(prog_prolog_without_newline);
  T(prog_comments_and_blank_lines);
  T(prog_one_line_function);
  T(prog_one_line_function_at_eof);
  T(prog_several_functions);
  T(prog_main_without_trailing_newline);
  T(prog_if_else_while);
  T(prog_return_without_value);
  T(prog_unit_statement);
  T_SYNTAX(prog_empty_input);
  T_SYNTAX(prog_missing_prolog);
  T_SYNTAX(prog_statement_at_top_level);
  T_SYNTAX(prog_assignment_at_top_level);
  T_SYNTAX(prog_def_missing_assign);
  T_SYNTAX(prog_unexpected_indent);
  T_SYNTAX(prog_if_missing_then);
  T_SYNTAX(prog_while_missing_do);

  tc = new_tcase(s, "id_statement", "base");
  T(id_call);
  T(id_call_identifier_arg);
  T(id_call_string_arg);
  T(id_call_no_args);
  T(id_call_two_args);
  T(id_calls_one_per_line);
  T(id_call_args_over_several_lines);
  T(tc_call_args);
  T(tc_call_args_comment);
  T(tc_params);
  T(id_call_with_comment);
  T(id_assign_literal);
  T(id_assign_self_plus_one);
  T(id_assign_call);
  T(id_assign_parens);
  T(id_assign_unary_minus);
  T(id_assign_then_call);
  T(id_assign_string);
  T(id_expr_plus);
  T(id_expr_minus_is_binary);
  T(id_expr_mul_precedence);
  T(id_expr_parens);
  T(id_expr_compare);
  T(id_expr_after_statements);
  T(id_expr_at_eof);
  T(id_bare);
  T(id_bare_at_eof);
  T(id_bare_with_comment);
  T(id_bare_then_function);
  T(id_semicolon_calls);
  T(id_semicolon_assign_call);
  T(id_semicolon_bare);
  T(id_after_if_block);
  T(id_after_while_block);
  T(id_inside_nested_blocks);
  T(id_in_if_branches_as_value);

  tc = new_tcase(s, "id_statement_errors", "base");
  T_SYNTAX(id_bad_literal_after_id);
  T_SYNTAX(id_bad_two_identifiers);
  T_SYNTAX(id_bad_call_then_call);
  T_SYNTAX(id_bad_assign_to_expression);
  T_SYNTAX(id_bad_assign_empty_rhs);
  T_SYNTAX(id_bad_assign_twice);
  T_SYNTAX(id_bad_assign_chain);
  T_SYNTAX(id_bad_compound_assign);
  T_SYNTAX(id_bad_type_annotation);
  T_SYNTAX(id_bad_trailing_operator);
  T_SYNTAX(tc_call_args_one_line);
  T_SYNTAX(tc_params_one_line);
  T_SYNTAX(tc_call_double_comma);
  T_SYNTAX(id_bad_unclosed_call);
  T_SYNTAX(id_bad_extra_paren);
  T_SYNTAX(id_bad_missing_comma);
  T_SYNTAX(id_bad_literal_assign);
  T_SYNTAX(id_bad_keyword_after_id);
  T_SYNTAX(id_bad_indent_after_id);

  tc = new_tcase(s, "lexical_errors", "base");
  T_LEX(lex_bad_char_in_expression);
  T_LEX(lex_unclosed_string);
  T_LEX(lex_bad_number);
  T_LEX(lex_single_ampersand);
  T_LEX(lex_error_after_identifier);
  T_LEX(lex_error_after_assign);
  T_LEX(lex_bad_dedent);
  T_LEX(lex_paren_continuation_not_indented);

  tc = new_tcase(s, "examples_basic", "base");
  T(example_basic_factorial);
  T(example_basic_strings);

  tc = new_tcase(s, "funexp", "FUNEXP");
  T(fx_call_statement_expr_arg);
  T(fx_call_statement_nested);
  T(fx_call_statement_many_args);
  T(fx_assign_call_in_expr);
  T(fx_id_expr_with_call);
  T_SYNTAX(fx_bad_unclosed_nested_call);

  tc = new_tcase(s, "boolthen", "BOOLTHEN");
  T(bt_assign_logic);
  T(bt_if_without_else);
  T(bt_else_if);
  T(bt_id_expr_logic);

  tc = new_tcase(s, "control", "CONTROL");
  T(ctl_assign_if_expression);
  T(ctl_one_line_for_call);
  T(ctl_for_block_with_assignment);

  tc = new_tcase(s, "valmem", "VALMEM");
  T(vm_member_in_assignment);
  T(vm_member_statement);

  tc = new_tcase(s, "extkw", "EXTKW");
  T(ext_method_call_statement);

  tc = new_tcase(s, "interpolateds", "INTERPOLATEDS");
  T(interp_call_statement);

  tc = new_tcase(s, "paramlists_funexp", "PARAMLISTS FUNEXP");
  T(pl_call_statement_lists);

  tc = new_tcase(s, "example_funexp", "FUNEXP");
  T(example_funexp);

  tc = new_tcase(s, "example_boolthen", "BOOLTHEN");
  T(example_boolthen);

  tc = new_tcase(s, "example_control", "CONTROL BOOLTHEN");
  T(example_control);

  tc = new_tcase(s, "example_valmem", "VALMEM");
  T(example_valmem);

  tc = new_tcase(s, "example_interpolateds", "INTERPOLATEDS");
  T(example_interpolateds);

  tc = new_tcase(s, "example_extkw", "EXTKW");
  T(example_extkw);

  tc = new_tcase(s, "example_paramlists", "PARAMLISTS");
  T(example_paramlists);

  return s;
}

int main(void) {
  SRunner *sr = srunner_create(integration_suite());
  /* exit()-based error reporting and the scanner's static state need fork */
  srunner_set_fork_status(sr, CK_FORK);
  /* honours CK_VERBOSITY, CK_RUN_CASE, CK_INCLUDE_TAGS, CK_EXCLUDE_TAGS */
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

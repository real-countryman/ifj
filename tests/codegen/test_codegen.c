/**
 * @file tests/codegen/test_codegen.c
 * @brief TDD tests of the code generator (Check).
 *
 * Every test is ONE IFJ26 program. It goes through the real compiler front end
 * (scanner, parser, expression parser, symtable, ast_resolve - nothing mocked),
 * codegen_generate() turns the AST into IFJcode26, the code is executed by the
 * interpreter in ic26_vm.c and its stdout / exit code are compared with what
 * Specifikace_IFJ26_a_IFJcode26.pdf says the program does. The tests do not
 * care about label names, temporaries or instruction choice.
 *
 * Stages (the prefix sN_ of a test name), from the easiest:
 *    1 skeleton     header, @main, EXIT, empty bodies
 *    2 print        print() of literals of every type, string escaping
 *    3 variables    val / var, assignment, Int -> Double, Unit values
 *    4 expressions  arithmetic, precedence, Int / Double, concatenation
 *    5 if           if-else, all relational operators, scopes
 *    6 while        loops, declarations inside loops, nested loops
 *    7 functions    parameters, return, recursion, Unit functions, frames
 *    8 builtins     readX, toStr, toInt, strLength, subStr, ord, chr
 *    9 programs     whole programs combining the above
 *   10 FUNEXP  11 BOOLTHEN  12 CONTROL  13 VALMEM  14 EXTKW  15 PARAMLISTS
 *
 * Expected Double output: print() writes floats like WRITE, i.e. "%a"
 * (1.5 -> 0x1.8p+0); toStr() / .toString use "%.2f".
 *
 * Usage (see Makefile): make tdd | make test T=s4_ | make gdb T=s4_int_div
 */

#include "cg_harness.h"

#include <check.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAIN "@main def main(): Unit =\n"
// one line of a function body (indentation 2)
#define L(x) "  " x "\n"
// prints T or F depending on a condition (base language: conditions only in if)
#define TF(cond) L("if " cond " then") L("  print(\"T\")") L("else") L("  print(\"F\")")

/* ================================================================== */
/* stage 1: program skeleton                                           */
/* ================================================================== */

CG_TEST(s1_header_is_first_line) {
  char *code = cg_compile(PROLOG MAIN L("()"));
  ck_assert_msg(strncmp(code, ".IFJcode26\n", 11) == 0,
                "the generated code must start with the line .IFJcode26, starts with: %.40s",
                code);
  free(code);
}

CG_TEST(s1_main_unit_body) {
  expect_output(PROLOG MAIN L("()"), "");
}

CG_TEST(s1_main_any_name) {
  expect_output(PROLOG "@main def run(): Unit =\n" L("()"), "");
}

CG_TEST(s1_main_annotation_on_own_line) {
  expect_output(PROLOG "@main\n"
                       "def start(): Unit =\n" L("()"),
                "");
}

CG_TEST(s1_main_one_line_body) {
  expect_output(PROLOG "@main def main(): Unit = ()\n", "");
}

// the program must not run into the code of the first function
CG_TEST(s1_main_is_not_first_function) {
  expect_output(PROLOG "def unused(): Int = 1\n" MAIN L("()"), "");
}

// Unit main: the value of the body is thrown away, exit code stays 0
CG_TEST(s1_main_body_value_is_discarded) {
  expect_output(PROLOG MAIN L("42"), "");
}

CG_TEST(s1_clean_stacks_after_main) {
  expect_clean_stacks(PROLOG MAIN L("()"), "", "");
}

/* ================================================================== */
/* stage 2: print of literals                                          */
/* ================================================================== */

CG_TEST(s2_print_int) {
  expect_output(PROLOG MAIN L("print(42)"), "42");
}

CG_TEST(s2_print_zero) {
  expect_output(PROLOG MAIN L("print(0)"), "0");
}

CG_TEST(s2_print_int_with_underscores) {
  expect_output(PROLOG MAIN L("print(1_000_000)"), "1000000");
}

CG_TEST(s2_print_string) {
  expect_output(PROLOG MAIN L("print(\"hello\")"), "hello");
}

CG_TEST(s2_print_empty_string) {
  expect_output(PROLOG MAIN L("print(\"a\")") L("print(\"\")") L("print(\"b\")"), "ab");
}

// spaces must be written as \032 in IFJcode26
CG_TEST(s2_print_string_with_spaces) {
  expect_output(PROLOG MAIN L("print(\"hello big world\")"), "hello big world");
}

// \n \t \r \" \\ of IFJ26 -> \010 \009 \013 " \092 of IFJcode26
CG_TEST(s2_print_string_escapes) {
  expect_output(PROLOG MAIN L("print(\"a\\tb\\nc\\rd \\\"q\\\" back\\\\slash\")"),
                "a\tb\nc\rd \"q\" back\\slash");
}

// '#' starts a comment in IFJcode26, it must be written as \035
CG_TEST(s2_print_string_with_hash) {
  expect_output(PROLOG MAIN L("print(\"a#b # c\")"), "a#b # c");
}

CG_TEST(s2_print_string_special_chars) {
  expect_output(PROLOG MAIN L("print(\"x@y!z?$%&*()_-+=[]{};:'.,<>/~^`|\")"),
                "x@y!z?$%&*()_-+=[]{};:'.,<>/~^`|");
}

// a String "nil" is not the Unit value
CG_TEST(s2_print_string_nil_is_not_unit) {
  expect_output(PROLOG MAIN L("print(\"nil\")"), "nil");
}

CG_TEST(s2_print_double) {
  expect_output(PROLOG MAIN L("print(1.5)"), "0x1.8p+0");
}

CG_TEST(s2_print_double_literal_forms) {
  expect_output(PROLOG MAIN L("print(3.0)") L("print(\" \")") L("print(1e3)") L("print(\" \")")
                    L("print(.5)") L("print(\" \")") L("print(2.5e-1)") L("print(\" \")")
                        L("print(1.0d)"),
                "0x1.8p+1 0x1.f4p+9 0x1p-1 0x1p-2 0x1p+0");
}

CG_TEST(s2_print_unit) {
  expect_output(PROLOG MAIN L("print(())"), "()");
}

CG_TEST(s2_print_sequence) {
  expect_output(PROLOG MAIN L("print(1)") L("print(\" \")") L("print(\"x\")") L("print(\"\\n\")"),
                "1 x\n");
}

CG_TEST(s2_statements_separated_by_semicolon) {
  expect_output(PROLOG MAIN L("print(\"a\"); print(\"b\")"), "ab");
}

// """...""" keeps everything literally, escapes are not processed
CG_TEST(s2_print_multiline_string) {
  expect_output(PROLOG MAIN L("print(\"\"\"A\nB\\t\"\"\")"), "A\nB\\t");
}

/* ================================================================== */
/* stage 3: variables                                                  */
/* ================================================================== */

CG_TEST(s3_val_int) {
  expect_output(PROLOG MAIN L("val x = 5") L("print(x)"), "5");
}

CG_TEST(s3_var_with_type) {
  expect_output(PROLOG MAIN L("var x: Int = 7") L("print(x)"), "7");
}

CG_TEST(s3_val_string) {
  expect_output(PROLOG MAIN L("val s = \"abc\"") L("print(s)"), "abc");
}

CG_TEST(s3_val_double) {
  expect_output(PROLOG MAIN L("val d = 2.5") L("print(d)"), "0x1.4p+1");
}

CG_TEST(s3_assignment) {
  expect_output(PROLOG MAIN L("var x = 1") L("x = 2") L("print(x)"), "2");
}

CG_TEST(s3_assignment_repeated) {
  expect_output(PROLOG MAIN L("var x = 1") L("print(x)") L("x = 2") L("print(x)") L("x = 3")
                    L("print(x)"),
                "123");
}

CG_TEST(s3_copy_variable) {
  expect_output(PROLOG MAIN L("val a = 4") L("val b = a") L("print(b)"), "4");
}

// values are copied, not shared
CG_TEST(s3_copy_then_change_original) {
  expect_output(PROLOG MAIN L("var a = 1") L("val b = a") L("a = 9") L("print(b)") L("print(a)"),
                "19");
}

// the only implicit conversion: Int -> Double
CG_TEST(s3_double_initialised_with_int) {
  expect_output(PROLOG MAIN L("val d: Double = 3") L("print(d)"), "0x1.8p+1");
}

CG_TEST(s3_double_assigned_int) {
  expect_output(PROLOG MAIN L("var d: Double = 1.5") L("d = 2") L("print(d)"), "0x1p+1");
}

CG_TEST(s3_unit_variable) {
  expect_output(PROLOG MAIN L("val u: Unit = ()") L("val w = ()") L("print(u)") L("print(w)"),
                "()()");
}

CG_TEST(s3_many_variables) {
  expect_output(PROLOG MAIN L("val a = 1") L("val b = \"b\"") L("var c = 3") L("val d = \"d\"")
                    L("var e = 5") L("print(a)") L("print(b)") L("print(c)") L("print(d)")
                        L("print(e)"),
                "1b3d5");
}

CG_TEST(s3_identifier_forms) {
  expect_output(PROLOG MAIN L("val _tmp = 1") L("val value2 = 2") L("val camelCase_X = 3")
                    L("print(_tmp)") L("print(value2)") L("print(camelCase_X)"),
                "123");
}

/* ================================================================== */
/* stage 4: expressions                                                */
/* ================================================================== */

CG_TEST(s4_int_add) {
  expect_output(PROLOG MAIN L("val x = 2 + 3") L("print(x)"), "5");
}

CG_TEST(s4_int_sub_negative_result) {
  expect_output(PROLOG MAIN L("val x = 3 - 10") L("print(x)"), "-7");
}

CG_TEST(s4_int_mul) {
  expect_output(PROLOG MAIN L("val x = 6 * 7") L("print(x)"), "42");
}

CG_TEST(s4_int_div) {
  expect_output(PROLOG MAIN L("val x = 7 / 2") L("print(x)"), "3");
}

// Int division rounds toward zero (Scala, IDIV)
CG_TEST(s4_int_div_negative_truncates_toward_zero) {
  expect_output(PROLOG MAIN L("val a = -7") L("val b = -2") L("val x = a / 2") L("val y = 7 / b")
                    L("val z = a / b") L("print(x)") L("print(\" \")") L("print(y)")
                        L("print(\" \")") L("print(z)"),
                "-3 -3 3");
}

CG_TEST(s4_mul_before_add) {
  expect_output(PROLOG MAIN L("val x = 2 + 3 * 4") L("print(x)"), "14");
}

CG_TEST(s4_parentheses) {
  expect_output(PROLOG MAIN L("val x = (2 + 3) * 4") L("print(x)"), "20");
}

CG_TEST(s4_sub_is_left_associative) {
  expect_output(PROLOG MAIN L("val x = 10 - 4 - 3") L("print(x)"), "3");
}

CG_TEST(s4_div_is_left_associative) {
  expect_output(PROLOG MAIN L("val x = 100 / 10 / 5") L("print(x)"), "2");
}

CG_TEST(s4_expression_with_variables) {
  expect_output(PROLOG MAIN L("val a = 6") L("val b = 4") L("val x = (a + b) * (a - b)")
                    L("print(x)"),
                "20");
}

CG_TEST(s4_complex_int_expression) {
  // 2 * 3 + (3 * (2 - 5)) / 3 = 6 + (-9) / 3 = 3
  expect_output(PROLOG MAIN L("val a = 2") L("val b = 3") L("val c = a * b + b * (a - 5) / 3")
                    L("print(c)"),
                "3");
}

CG_TEST(s4_unary_minus_literal) {
  expect_output(PROLOG MAIN L("val n = -5") L("print(n)"), "-5");
}

CG_TEST(s4_unary_minus_variable) {
  expect_output(PROLOG MAIN L("val a = 3") L("val b = -a") L("print(b)"), "-3");
}

CG_TEST(s4_unary_minus_double) {
  expect_output(PROLOG MAIN L("val d = -1.5") L("print(d)"), "-0x1.8p+0");
}

CG_TEST(s4_unary_minus_twice) {
  expect_output(PROLOG MAIN L("val a = 4") L("val b = -(-a)") L("print(b)"), "4");
}

// unary minus binds tighter than *
CG_TEST(s4_unary_minus_precedence) {
  expect_output(PROLOG MAIN L("val a = 2") L("val b = -a * 3") L("val c = -(a + 1)") L("print(b)")
                    L("print(\" \")") L("print(c)"),
                "-6 -3");
}

CG_TEST(s4_double_add) {
  expect_output(PROLOG MAIN L("val d = 1.5 + 2.25") L("print(d)"), "0x1.ep+1");
}

CG_TEST(s4_double_mul) {
  expect_output(PROLOG MAIN L("val d = 2.5 * 4.0") L("print(d)"), "0x1.4p+3");
}

CG_TEST(s4_double_div) {
  expect_output(PROLOG MAIN L("val d = 1.0 / 4.0") L("print(d)"), "0x1p-2");
}

CG_TEST(s4_mixed_int_plus_double) {
  expect_output(PROLOG MAIN L("val d = 1 + 2.5") L("print(d)"), "0x1.cp+1");
}

CG_TEST(s4_mixed_double_times_int) {
  expect_output(PROLOG MAIN L("val d = 2.5 * 2") L("print(d)"), "0x1.4p+2");
}

// a Double operand makes the division a Double division
CG_TEST(s4_mixed_division_is_double) {
  expect_output(PROLOG MAIN L("val i = 7") L("val d = i / 2.0") L("print(d)"), "0x1.cp+1");
}

CG_TEST(s4_mixed_with_variables) {
  expect_output(PROLOG MAIN L("val i = 3") L("val h = 0.5") L("val d = i * h") L("print(d)"),
                "0x1.8p+0");
}

CG_TEST(s4_concat) {
  expect_output(PROLOG MAIN L("val s = \"foo\" + \"bar\"") L("print(s)"), "foobar");
}

CG_TEST(s4_concat_chain_with_variables) {
  expect_output(PROLOG MAIN L("val a = \"x\"") L("val s = a + \"-\" + a + \"!\"") L("print(s)"),
                "x-x!");
}

CG_TEST(s4_concat_empty_strings) {
  expect_output(PROLOG MAIN L("val s = \"\" + \"a\" + \"\"") L("print(s)"), "a");
}

// integer division by zero is a run-time error of the interpreter (57)
CG_TEST(s4_int_division_by_zero) {
  expect_exit(PROLOG MAIN L("val z = 0") L("val r = 5 / z") L("print(r)"), "", 57);
}

// Double division by zero behaves like DIV: error 57
CG_TEST(s4_double_division_by_zero) {
  expect_exit(PROLOG MAIN L("val z = 0.0") L("val r = 1.0 / z") L("print(r)"), "", 57);
}

CG_TEST(s4_output_before_runtime_error_is_kept) {
  expect_exit_out(PROLOG MAIN L("print(\"before\")") L("val z = 0") L("val r = 5 / z")
                      L("print(\"after\")"),
                  "", 57, "before");
}

/* ================================================================== */
/* stage 5: if-else                                                    */
/* ================================================================== */

CG_TEST(s5_if_then_branch) {
  expect_output(PROLOG MAIN L("val x = 1") TF("x < 5"), "T");
}

CG_TEST(s5_if_else_branch) {
  expect_output(PROLOG MAIN L("val x = 10") TF("x < 5"), "F");
}

CG_TEST(s5_less_than) {
  expect_output(PROLOG MAIN TF("1 < 2") TF("2 < 2") TF("3 < 2"), "TFF");
}

CG_TEST(s5_less_or_equal) {
  expect_output(PROLOG MAIN TF("1 <= 2") TF("2 <= 2") TF("3 <= 2"), "TTF");
}

CG_TEST(s5_greater_than) {
  expect_output(PROLOG MAIN TF("1 > 2") TF("2 > 2") TF("3 > 2"), "FFT");
}

CG_TEST(s5_greater_or_equal) {
  expect_output(PROLOG MAIN TF("1 >= 2") TF("2 >= 2") TF("3 >= 2"), "FTT");
}

CG_TEST(s5_equal) {
  expect_output(PROLOG MAIN TF("1 == 2") TF("2 == 2"), "FT");
}

CG_TEST(s5_not_equal) {
  expect_output(PROLOG MAIN TF("1 != 2") TF("2 != 2"), "TF");
}

CG_TEST(s5_relations_of_negative_numbers) {
  expect_output(PROLOG MAIN L("val a = -3") L("val b = -10") TF("a > b") TF("b < a") TF("a <= b"),
                "TTF");
}

CG_TEST(s5_relations_double) {
  expect_output(PROLOG MAIN TF("1.5 < 2.5") TF("2.5 <= 2.5") TF("0.1 > 0.2") TF("3.0 == 3.0")
                    TF("3.0 != 3.0"),
                "TTFTF");
}

// Int is converted to Double for the comparison
CG_TEST(s5_relations_mixed_int_double) {
  expect_output(PROLOG MAIN L("val i = 2") TF("1 < 1.5") TF("i == 2.0") TF("3 > 2.5")
                    TF("i >= 2.5") TF("i != 2.0"),
                "TTTFF");
}

CG_TEST(s5_relations_strings_lexicographic) {
  expect_output(PROLOG MAIN TF("\"abc\" < \"abd\"") TF("\"abc\" < \"ab\"") TF("\"a\" > \"B\"")
                    TF("\"\" < \"a\"") TF("\"abc\" >= \"abc\"") TF("\"b\" <= \"a\""),
                "TFTTTF");
}

CG_TEST(s5_equality_strings) {
  expect_output(PROLOG MAIN L("val s = \"x\"") TF("s == \"x\"") TF("s != \"y\"") TF("s == \"y\""),
                "TTF");
}

CG_TEST(s5_condition_with_arithmetic) {
  expect_output(PROLOG MAIN L("val a = 3") TF("a * 2 > a + 2") TF("a - 3 == 0"), "TT");
}

CG_TEST(s5_nested_if) {
  expect_output(PROLOG MAIN L("var x = -1")
                    L("if x < 0 then")
                    L("  print(\"neg\")")
                    L("else")
                    L("  if x == 0 then")
                    L("    print(\"zero\")")
                    L("  else")
                    L("    print(\"pos\")")
                    L("x = 0")
                    L("if x < 0 then")
                    L("  print(\"neg\")")
                    L("else")
                    L("  if x == 0 then")
                    L("    print(\"zero\")")
                    L("  else")
                    L("    print(\"pos\")"),
                "negzero");
}

// a branch is a new scope: the inner x hides the outer one only there
CG_TEST(s5_shadowing_in_branch) {
  expect_output(PROLOG MAIN L("val x = 1")
                    L("if x == 1 then")
                    L("  val x = 2")
                    L("  print(x)")
                    L("else")
                    L("  print(x)")
                    L("print(x)"),
                "21");
}

// the same name in both branches: two different variables
CG_TEST(s5_same_name_declared_in_both_branches) {
  expect_output(PROLOG MAIN L("val c = 0")
                    L("if c == 0 then")
                    L("  val y = \"t\"")
                    L("  print(y)")
                    L("else")
                    L("  val y = \"e\"")
                    L("  print(y)"),
                "t");
}

CG_TEST(s5_else_with_unit_body) {
  expect_output(PROLOG MAIN L("if 1 > 2 then") L("  print(\"x\")") L("else") L("  ()")
                    L("print(\"done\")"),
                "done");
}

CG_TEST(s5_branch_assigns_outer_variable) {
  expect_output(PROLOG MAIN L("var r = 0") L("if 2 > 1 then") L("  r = 10") L("else") L("  r = 20")
                    L("print(r)"),
                "10");
}

// labels of several ifs must not clash
CG_TEST(s5_several_ifs) {
  expect_output(PROLOG MAIN TF("1 < 2") TF("1 > 2") TF("2 == 2") TF("2 != 2"), "TFTF");
}

/* ================================================================== */
/* stage 6: while                                                      */
/* ================================================================== */

CG_TEST(s6_while_counts) {
  expect_output(PROLOG MAIN L("var i = 0") L("while i < 3 do") L("  print(i)") L("  i = i + 1"),
                "012");
}

CG_TEST(s6_while_zero_iterations) {
  expect_output(PROLOG MAIN L("var i = 5") L("while i < 3 do") L("  print(i)") L("  i = i + 1")
                    L("print(\"end\")"),
                "end");
}

CG_TEST(s6_while_countdown) {
  expect_output(PROLOG MAIN L("var i = 3") L("while i > 0 do") L("  print(i)") L("  i = i - 1")
                    L("print(\"go\")"),
                "321go");
}

CG_TEST(s6_while_sum) {
  expect_output(PROLOG MAIN L("var i = 1") L("var sum = 0") L("while i <= 100 do")
                    L("  sum = sum + i") L("  i = i + 1") L("print(sum)"),
                "5050");
}

// a declaration inside the body is executed in every iteration;
// DEFVAR must not be repeated (it would be a redefinition, error 52)
CG_TEST(s6_declaration_inside_loop) {
  expect_output(PROLOG MAIN L("var i = 0")
                    L("while i < 3 do")
                    L("  val sq = i * i")
                    L("  print(sq)")
                    L("  print(\" \")")
                    L("  i = i + 1"),
                "0 1 4 ");
}

CG_TEST(s6_nested_loops) {
  expect_output(PROLOG MAIN L("var i = 1")
                    L("while i <= 2 do")
                    L("  var j = 1")
                    L("  while j <= 3 do")
                    L("    val p = i * j")
                    L("    print(p)")
                    L("    j = j + 1")
                    L("  i = i + 1"),
                "123246");
}

CG_TEST(s6_if_inside_loop) {
  expect_output(PROLOG MAIN L("var i = 0")
                    L("while i <= 6 do")
                    L("  if i - i / 2 * 2 == 0 then")
                    L("    print(i)")
                    L("  else")
                    L("    ()")
                    L("  i = i + 1"),
                "0246");
}

CG_TEST(s6_two_loops_one_after_another) {
  expect_output(PROLOG MAIN L("var i = 0") L("while i < 2 do") L("  print(i)") L("  i = i + 1")
                    L("var j = 0") L("while j < 2 do") L("  print(j)") L("  j = j + 1"),
                "0101");
}

CG_TEST(s6_build_string_in_loop) {
  expect_output(PROLOG MAIN L("var s = \"\"") L("var i = 0") L("while i < 3 do")
                    L("  s = s + \"ab\"") L("  i = i + 1") L("print(s)"),
                "ababab");
}

CG_TEST(s6_shadowing_in_loop_body) {
  expect_output(PROLOG MAIN L("val x = 100")
                    L("var i = 0")
                    L("while i < 2 do")
                    L("  val x = i")
                    L("  print(x)")
                    L("  i = i + 1")
                    L("print(x)"),
                "01100");
}

CG_TEST(s6_many_iterations_clean_stacks) {
  expect_clean_stacks(PROLOG MAIN L("var i = 0") L("var sum = 0") L("while i < 10000 do")
                          L("  i = i + 1") L("  sum = sum + i") L("print(sum)"),
                      "", "50005000");
}

/* ================================================================== */
/* stage 7: user functions                                             */
/* ================================================================== */

CG_TEST(s7_call_unit_function) {
  expect_output(PROLOG "def hello(): Unit = print(\"hi\")\n" MAIN L("hello()"), "hi");
}

CG_TEST(s7_call_twice) {
  expect_output(PROLOG "def hello(): Unit = print(\"hi\")\n" MAIN L("hello()") L("hello()"),
                "hihi");
}

CG_TEST(s7_function_returns_int) {
  expect_output(PROLOG "def five(): Int = 5\n" MAIN L("val x = five()") L("print(x)"), "5");
}

CG_TEST(s7_parameter) {
  expect_output(PROLOG "def show(x: Int): Unit = print(x)\n" MAIN L("show(7)"), "7");
}

// arguments must land in the right parameters
CG_TEST(s7_parameter_order) {
  expect_output(PROLOG "def sub(a: Int, b: Int): Int = a - b\n" MAIN L("val r = sub(10, 3)")
                    L("print(r)"),
                "7");
}

CG_TEST(s7_five_parameters_order) {
  expect_output(PROLOG
                "def digits(a: Int, b: Int, c: Int, d: Int, e: Int): Int =\n"
                L("a * 10000 + b * 1000 + c * 100 + d * 10 + e") MAIN
                    L("val r = digits(1, 2, 3, 4, 5)") L("print(r)"),
                "12345");
}

CG_TEST(s7_parameters_of_different_types) {
  expect_output(PROLOG "def f(s: String, n: Int, d: Double): Unit =\n"
                L("print(s)") L("print(n)") L("print(d)") MAIN L("f(\"a\", 2, 0.5)"),
                "a20x1p-1");
}

CG_TEST(s7_variables_as_arguments) {
  expect_output(PROLOG "def sub(a: Int, b: Int): Int = a - b\n" MAIN L("val a = 10") L("val b = 4")
                    L("val r = sub(a, b)") L("print(r)"),
                "6");
}

// the last expression of the body is the result
CG_TEST(s7_last_expression_is_result) {
  expect_output(PROLOG "def calc(x: Int): Int =\n" L("val y = x * 2") L("y + 1") MAIN
                    L("val r = calc(5)") L("print(r)"),
                "11");
}

CG_TEST(s7_return_statement) {
  expect_output(PROLOG "def triple(x: Int): Int =\n" L("return x * 3") MAIN L("val r = triple(2)")
                    L("print(r)"),
                "6");
}

CG_TEST(s7_return_from_branches) {
  expect_output(PROLOG "def sign(x: Int): Int =\n"
                L("if x < 0 then")
                L("  return -1")
                L("else")
                L("  ()")
                L("if x == 0 then")
                L("  return 0")
                L("else")
                L("  ()")
                L("1") MAIN L("val a = -5")
                L("val r1 = sign(a)")
                L("val r2 = sign(0)")
                L("val r3 = sign(9)")
                L("print(r1)")
                L("print(r2)")
                L("print(r3)"),
                "-101");
}

// return leaves the loop and the function
CG_TEST(s7_return_from_loop) {
  expect_output(PROLOG "def firstAbove(limit: Int): Int =\n"
                L("var i = 0")
                L("while i < 100 do")
                L("  if i * i > limit then")
                L("    return i")
                L("  else")
                L("    ()")
                L("  i = i + 1")
                L("return -1") MAIN L("val r = firstAbove(50)") L("print(r)"),
                "8");
}

CG_TEST(s7_function_defined_after_main) {
  expect_output(PROLOG MAIN L("val r = later(4)") L("print(r)")
                "def later(x: Int): Int = x * x\n",
                "16");
}

// a body ending with a declaration has the value ()
CG_TEST(s7_body_ending_with_declaration_returns_unit) {
  expect_output(PROLOG "def f() =\n" L("val x = 1") MAIN L("val u = f()") L("print(u)"), "()");
}

// explicit Unit: the value of the body is evaluated and thrown away
CG_TEST(s7_unit_function_discards_body_value) {
  expect_output(PROLOG "def f(): Unit = 42\n" MAIN L("val u = f()") L("print(u)"), "()");
}

// explicit Unit: this holds for return, too
CG_TEST(s7_unit_function_discards_return_value) {
  expect_output(PROLOG "def f(): Unit =\n" L("return 5") MAIN L("val u = f()") L("print(u)"),
                "()");
}

CG_TEST(s7_bare_return) {
  expect_output(PROLOG "def f(x: Int): Unit =\n"
                L("if x > 0 then")
                L("  print(\"pos\")")
                L("  return")
                L("else")
                L("  ()")
                L("print(\"non\")") MAIN L("f(1)") L("f(0)"),
                "posnon");
}

CG_TEST(s7_inferred_return_type) {
  expect_output(PROLOG "def twice(x: Int) = x * 2\n" MAIN L("val r = twice(21)") L("print(r)"),
                "42");
}

CG_TEST(s7_string_function) {
  expect_output(PROLOG "def greet(name: String): String = \"Hello, \" + name\n" MAIN
                    L("val g = greet(\"Bob\")") L("print(g)"),
                "Hello, Bob");
}

CG_TEST(s7_int_argument_for_double_parameter) {
  expect_output(PROLOG "def half(x: Double): Double = x / 2.0\n" MAIN L("val h = half(3)")
                    L("print(h)"),
                "0x1.8p+0");
}

CG_TEST(s7_int_body_of_double_function) {
  expect_output(PROLOG "def two(): Double = 2\n" MAIN L("val d = two()") L("print(d)"),
                "0x1p+1");
}

CG_TEST(s7_assign_call_result) {
  expect_output(PROLOG "def five(): Int = 5\n" MAIN L("var x = 0") L("x = five()") L("print(x)"),
                "5");
}

CG_TEST(s7_call_as_function_body) {
  expect_output(PROLOG "def five(): Int = 5\n"
                       "def g(): Int = five()\n" MAIN L("val r = g()") L("print(r)"),
                "5");
}

CG_TEST(s7_call_statement_result_is_discarded) {
  expect_clean_stacks(PROLOG "def five(): Int = 5\n" MAIN L("five()") L("print(\"ok\")"), "",
                      "ok");
}

CG_TEST(s7_same_local_names_in_functions) {
  expect_output(PROLOG "def f(): Unit =\n" L("val x = 1") L("print(x)")
                       "def g(): Unit =\n" L("val x = 2") L("print(x)") MAIN L("f()") L("g()")
                           L("f()"),
                "121");
}

CG_TEST(s7_parameter_shadowed_in_block) {
  expect_output(PROLOG "def f(x: Int): Unit =\n"
                L("if x > 0 then")
                L("  val x = 99")
                L("  print(x)")
                L("else")
                L("  ()")
                L("print(x)") MAIN L("f(1)"),
                "991");
}

// parameters are passed by value
CG_TEST(s7_caller_variable_unchanged) {
  expect_output(PROLOG "def inc(x: Int): Int = x + 1\n" MAIN L("val a = 1") L("val b = inc(a)")
                    L("print(a)") L("print(b)"),
                "12");
}

// every call has its own frame
CG_TEST(s7_callee_locals_do_not_touch_caller) {
  expect_output(PROLOG "def clobber(): Int =\n" L("var x = 0") L("x = 99") L("x") MAIN
                    L("var x = 10") L("val r = clobber()") L("print(x)") L("print(\" \")")
                        L("print(r)"),
                "10 99");
}

CG_TEST(s7_function_named_like_builtin) {
  expect_output(PROLOG "def printLine(s: String): Unit =\n" L("print(s)") L("print(\"|\")") MAIN
                    L("printLine(\"a\")") L("printLine(\"b\")"),
                "a|b|");
}

CG_TEST(s7_recursion_factorial) {
  expect_output(PROLOG "def fact(n: Int): Int =\n"
                L("if n <= 1 then")
                L("  return 1")
                L("else")
                L("  ()")
                L("val m = n - 1")
                L("val r = fact(m)")
                L("n * r") MAIN L("val f = fact(10)") L("print(f)"),
                "3628800");
}

// locals of a frame must survive the recursive calls made in between
CG_TEST(s7_recursion_fibonacci) {
  expect_output(PROLOG "def fib(n: Int): Int =\n"
                L("if n < 2 then")
                L("  return n")
                L("else")
                L("  ()")
                L("val a = n - 1")
                L("val b = n - 2")
                L("val x = fib(a)")
                L("val y = fib(b)")
                L("x + y") MAIN L("val r = fib(15)") L("print(r)"),
                "610");
}

CG_TEST(s7_recursion_string_accumulator) {
  expect_output(PROLOG "def rep(s: String, n: Int): String =\n"
                L("if n == 0 then")
                L("  return \"\"")
                L("else")
                L("  ()")
                L("val m = n - 1")
                L("val rest = rep(s, m)")
                L("s + rest") MAIN L("val r = rep(\"ab\", 3)") L("print(r)"),
                "ababab");
}

CG_TEST(s7_mutual_recursion) {
  expect_output(PROLOG "def isEven(n: Int): Int =\n"
                L("if n == 0 then")
                L("  return 1")
                L("else")
                L("  ()")
                L("val m = n - 1")
                L("return isOdd(m)")
                "def isOdd(n: Int): Int =\n"
                L("if n == 0 then")
                L("  return 0")
                L("else")
                L("  ()")
                L("val m = n - 1")
                L("return isEven(m)") MAIN L("val a = isEven(10)") L("val b = isEven(7)")
                    L("print(a)") L("print(b)"),
                "10");
}

CG_TEST(s7_deep_recursion) {
  expect_output(PROLOG "def down(n: Int): Int =\n"
                L("if n == 0 then")
                L("  return 0")
                L("else")
                L("  ()")
                L("val m = n - 1")
                L("val r = down(m)")
                L("r + 1") MAIN L("val r = down(5000)") L("print(r)"),
                "5000");
}

// calls in a loop must not leave values or frames behind
CG_TEST(s7_calls_in_loop_clean_stacks) {
  expect_clean_stacks(PROLOG "def five(): Int = 5\n"
                             "def nothing(): Unit = ()\n" MAIN L("var i = 0")
                                 L("while i < 1000 do") L("  five()") L("  nothing()")
                                     L("  val v = five()") L("  i = i + 1") L("print(\"done\")"),
                      "", "done");
}

/* ================================================================== */
/* stage 8: built-in functions                                         */
/* ================================================================== */

// readLine keeps the end of line
CG_TEST(s8_readLine_keeps_newline) {
  expect_output_in(PROLOG MAIN L("val s = readLine()") L("print(\"[\")") L("print(s)")
                       L("print(\"]\")"),
                   "hello\n", "[hello\n]");
}

CG_TEST(s8_readLine_last_line_without_newline) {
  expect_output_in(PROLOG MAIN L("val s = readLine()") L("print(\"[\")") L("print(s)")
                       L("print(\"]\")"),
                   "abc", "[abc]");
}

CG_TEST(s8_readLine_at_eof_is_empty) {
  expect_output_in(PROLOG MAIN L("val s = readLine()") L("print(\"[\")") L("print(s)")
                       L("print(\"]\")"),
                   "", "[]");
}

CG_TEST(s8_readLine_empty_line) {
  expect_output_in(PROLOG MAIN L("val s = readLine()") L("print(\"[\")") L("print(s)")
                       L("print(\"]\")"),
                   "\nx\n", "[\n]");
}

CG_TEST(s8_readLine_two_lines) {
  expect_output_in(PROLOG MAIN L("val a = readLine()") L("val b = readLine()") L("print(b)")
                       L("print(a)"),
                   "first\nsecond\n", "second\nfirst\n");
}

CG_TEST(s8_readInt) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("val m = n + 1") L("print(n)")
                       L("print(\" \")") L("print(m)"),
                   "42\n", "42 43");
}

CG_TEST(s8_readInt_negative) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), "-17\n", "-17");
}

CG_TEST(s8_readInt_without_newline) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), "7", "7");
}

CG_TEST(s8_readInt_invalid_is_zero) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), "abc\n", "0");
}

// surrounding white space is not ignored
CG_TEST(s8_readInt_with_spaces_is_zero) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), " 5\n", "0");
}

// underscores are not allowed on the input
CG_TEST(s8_readInt_with_underscore_is_zero) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), "1_000\n", "0");
}

CG_TEST(s8_readInt_decimal_text_is_zero) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), "4.5\n", "0");
}

CG_TEST(s8_readInt_at_eof_is_zero) {
  expect_output_in(PROLOG MAIN L("val n = readInt()") L("print(n)"), "", "0");
}

CG_TEST(s8_readInt_several) {
  expect_output_in(PROLOG MAIN L("val a = readInt()") L("val b = readInt()") L("val c = readInt()")
                       L("val s = a + b + c") L("print(s)"),
                   "1\n2\n3\n", "6");
}

CG_TEST(s8_readDouble) {
  expect_output_in(PROLOG MAIN L("val d = readDouble()") L("print(d)"), "2.5\n", "0x1.4p+1");
}

CG_TEST(s8_readDouble_exponent) {
  expect_output_in(PROLOG MAIN L("val d = readDouble()") L("print(d)"), "1e2\n", "0x1.9p+6");
}

CG_TEST(s8_readDouble_integer_text) {
  expect_output_in(PROLOG MAIN L("val d = readDouble()") L("print(d)"), "3\n", "0x1.8p+1");
}

CG_TEST(s8_readDouble_invalid_is_zero) {
  expect_output_in(PROLOG MAIN L("val d = readDouble()") L("print(d)"), "x\n", "0x0p+0");
}

CG_TEST(s8_readDouble_at_eof_is_zero) {
  expect_output_in(PROLOG MAIN L("val d = readDouble()") L("print(d)"), "", "0x0p+0");
}

CG_TEST(s8_toStr_int) {
  expect_output(PROLOG MAIN L("val n = -42") L("val a = toStr(7)") L("val b = toStr(n)")
                    L("print(a)") L("print(\"|\")") L("print(b)"),
                "7|-42");
}

// Double -> "%.2f"
CG_TEST(s8_toStr_double_two_decimals) {
  expect_output(PROLOG MAIN L("val a = toStr(3.14159)") L("val b = toStr(2.5)")
                    L("val c = toStr(0.0)") L("val d = toStr(1234.5678)") L("print(a)")
                        L("print(\"|\")") L("print(b)") L("print(\"|\")") L("print(c)")
                            L("print(\"|\")") L("print(d)"),
                "3.14|2.50|0.00|1234.57");
}

CG_TEST(s8_toStr_string_and_unit) {
  expect_output(PROLOG MAIN L("val a = toStr(\"abc\")") L("val b = toStr(())") L("print(a)")
                    L("print(b)"),
                "abc()");
}

CG_TEST(s8_toStr_result_is_string) {
  expect_output(PROLOG MAIN L("val s = toStr(5)") L("val t = s + \"!\"") L("print(t)"), "5!");
}

// truncation toward zero
CG_TEST(s8_toInt) {
  expect_output(PROLOG MAIN L("val m = -3.99") L("val a = toInt(3.99)") L("val b = toInt(m)")
                    L("val c = toInt(0.5)") L("print(a)") L("print(\"|\")") L("print(b)")
                        L("print(\"|\")") L("print(c)"),
                "3|-3|0");
}

CG_TEST(s8_toInt_of_int_argument) {
  expect_output(PROLOG MAIN L("val a = toInt(5)") L("print(a)"), "5");
}

CG_TEST(s8_strLength) {
  expect_output(PROLOG MAIN L("val a = strLength(\"hello\")") L("val b = strLength(\"\")")
                    L("val c = strLength(\"a\\nb\")") L("val d = strLength(\"a b\")") L("print(a)")
                        L("print(b)") L("print(c)") L("print(d)"),
                "5033");
}

CG_TEST(s8_subStr) {
  expect_output(PROLOG MAIN L("val a = subStr(\"hello\", 1, 3)") L("val b = subStr(\"hello\", 0, 5)")
                    L("val c = subStr(\"hello\", 2, 2)") L("val d = subStr(\"hello\", 4, 5)")
                        L("print(\"[\")") L("print(a)") L("print(\"][\")") L("print(b)")
                            L("print(\"][\")") L("print(c)") L("print(\"][\")") L("print(d)")
                                L("print(\"]\")"),
                "[el][hello][][o]");
}

CG_TEST(s8_subStr_with_variables) {
  expect_output(PROLOG MAIN L("val s = \"abcdef\"") L("val i = 2") L("val j = 5")
                    L("val r = subStr(s, i, j)") L("print(r)"),
                "cde");
}

// every invalid range ends the program with 40
CG_TEST(s8_subStr_start_negative) {
  expect_exit_out(PROLOG MAIN L("print(\"x\")") L("val i = -1")
                      L("val r = subStr(\"hello\", i, 2)") L("print(r)"),
                  "", 40, "x");
}

CG_TEST(s8_subStr_end_negative) {
  expect_exit(PROLOG MAIN L("val j = -1") L("val r = subStr(\"hello\", 0, j)") L("print(r)"), "",
              40);
}

CG_TEST(s8_subStr_start_after_end) {
  expect_exit(PROLOG MAIN L("val r = subStr(\"hello\", 3, 2)") L("print(r)"), "", 40);
}

CG_TEST(s8_subStr_start_at_length) {
  expect_exit(PROLOG MAIN L("val r = subStr(\"hello\", 5, 5)") L("print(r)"), "", 40);
}

CG_TEST(s8_subStr_end_after_length) {
  expect_exit(PROLOG MAIN L("val r = subStr(\"hello\", 0, 6)") L("print(r)"), "", 40);
}

// start >= strLength holds for every start of an empty string
CG_TEST(s8_subStr_of_empty_string) {
  expect_exit(PROLOG MAIN L("val r = subStr(\"\", 0, 0)") L("print(r)"), "", 40);
}

CG_TEST(s8_ord) {
  expect_output(PROLOG MAIN L("val n = -1") L("val a = ord(\"A\", 0)") L("val b = ord(\"abc\", 2)")
                    L("val c = ord(\"abc\", 3)") L("val d = ord(\"abc\", n)")
                        L("val e = ord(\"\", 0)") L("print(a)") L("print(\"|\")") L("print(b)")
                            L("print(\"|\")") L("print(c)") L("print(\"|\")") L("print(d)")
                                L("print(\"|\")") L("print(e)"),
                "65|99|-1|-1|-1");
}

CG_TEST(s8_chr) {
  expect_output(PROLOG MAIN L("val a = chr(65)") L("val b = chr(97)") L("val c = chr(32)")
                    L("val d = chr(10)") L("print(a)") L("print(b)") L("print(c)") L("print(d)"),
                "Aa \n");
}

CG_TEST(s8_chr_out_of_range) {
  expect_exit(PROLOG MAIN L("val a = chr(128)") L("print(a)"), "", 58);
}

CG_TEST(s8_chr_negative) {
  expect_exit(PROLOG MAIN L("val n = -1") L("val a = chr(n)") L("print(a)"), "", 58);
}

CG_TEST(s8_print_returns_unit) {
  expect_output(PROLOG MAIN L("val u = print(\"x\")") L("print(u)"), "x()");
}

// the example program from section 2 of the specification
CG_TEST(s8_spec_example_factorial) {
  expect_output_in(PROLOG "\n"
                          "def factorial(n: Int): Int =\n"
                          "   var result = 1\n"
                          "   var i: Int = n // type is optional\n"
                          "   while i > 1 do\n"
                          "       result = result * i\n"
                          "       i=i-1\n"
                          "   result // the last expression is the result\n"
                          "\n"
                          "@main def runFoo(): Unit =\n"
                          "   val n = readInt()\n"
                          "   val result = factorial(n)\n"
                          "   print(result)\n"
                          "   print(\"\\n\")\n",
                   "5\n", "120\n");
}

CG_TEST(s8_read_lines_until_eof) {
  expect_output_in(PROLOG MAIN L("var line = readLine()") L("while line != \"\" do")
                       L("  val n = strLength(line)") L("  print(n)") L("  line = readLine()"),
                   "ab\ncde\nx", "341");
}

/* ================================================================== */
/* stage 9: whole programs (base language)                             */
/* ================================================================== */

CG_TEST(s9_gcd) {
  expect_output(PROLOG "def gcd(a: Int, b: Int): Int =\n"
                L("if b == 0 then")
                L("  return a")
                L("else")
                L("  ()")
                L("val r = a - a / b * b")
                L("return gcd(b, r)") MAIN L("val g = gcd(48, 18)") L("print(g)"),
                "6");
}

CG_TEST(s9_primes) {
  expect_output(PROLOG MAIN L("var n = 2")
                    L("while n < 30 do")
                    L("  var d = 2")
                    L("  var prime = 1")
                    L("  while d * d <= n do")
                    L("    val q = n / d")
                    L("    if q * d == n then")
                    L("      prime = 0")
                    L("    else")
                    L("      ()")
                    L("    d = d + 1")
                    L("  if prime == 1 then")
                    L("    print(n)")
                    L("    print(\" \")")
                    L("  else")
                    L("    ()")
                    L("  n = n + 1"),
                "2 3 5 7 11 13 17 19 23 29 ");
}

CG_TEST(s9_reverse_string) {
  expect_output(PROLOG MAIN L("val s = \"hello\"")
                    L("val n = strLength(s)")
                    L("var i = n - 1")
                    L("var r = \"\"")
                    L("while i >= 0 do")
                    L("  val j = i + 1")
                    L("  val c = subStr(s, i, j)")
                    L("  r = r + c")
                    L("  i = i - 1")
                    L("print(r)"),
                "olleh");
}

CG_TEST(s9_sum_until_zero) {
  expect_output_in(PROLOG MAIN L("var sum = 0") L("var x = readInt()") L("while x != 0 do")
                       L("  sum = sum + x") L("  x = readInt()") L("print(sum)"),
                   "5\n10\n-3\n0\n99\n", "12");
}

CG_TEST(s9_average_of_doubles) {
  expect_output_in(PROLOG MAIN L("val a = readDouble()") L("val b = readDouble()")
                       L("val c = readDouble()") L("val avg = (a + b + c) / 3")
                           L("val s = toStr(avg)") L("print(s)"),
                   "1.5\n2.5\n3.5\n", "2.50");
}

CG_TEST(s9_collatz) {
  expect_output(PROLOG "def steps(start: Int): Int =\n"
                L("var n = start")
                L("var k = 0")
                L("while n != 1 do")
                L("  val half = n / 2")
                L("  if half * 2 == n then")
                L("    n = half")
                L("  else")
                L("    n = 3 * n + 1")
                L("  k = k + 1")
                L("k") MAIN L("val r = steps(27)") L("print(r)"),
                "111");
}

CG_TEST(s9_caesar_cipher) {
  expect_output(PROLOG "def shift(s: String, k: Int): String =\n"
                L("var out = \"\"")
                L("var i = 0")
                L("val n = strLength(s)")
                L("while i < n do")
                L("  var c = ord(s, i)")
                L("  if c >= 97 then")
                L("    c = c - 97 + k")
                L("    c = c - c / 26 * 26 + 97")
                L("  else")
                L("    ()")
                L("  val ch = chr(c)")
                L("  out = out + ch")
                L("  i = i + 1")
                L("out") MAIN L("val r = shift(\"hello world\", 3)") L("print(r)"),
                "khoor zruog");
}

/* ================================================================== */
/* stage 10: FUNEXP - calls inside expressions                         */
/* ================================================================== */

CG_TEST(s10_print_expression) {
  expect_output(PROLOG MAIN L("print(1 + 2)") L("print(\"a\" + \"b\")"), "3ab");
}

CG_TEST(s10_call_in_expression) {
  expect_output(PROLOG "def five(): Int = 5\n" MAIN L("val r = 2 * five() + 1") L("print(r)"),
                "11");
}

CG_TEST(s10_expressions_as_arguments) {
  expect_output(PROLOG "def sub(a: Int, b: Int): Int = a - b\n" MAIN
                    L("val r = sub(10 - 1, 2 * 2)") L("print(r)"),
                "5");
}

// example from section 5.1
CG_TEST(s10_nested_builtin_calls) {
  expect_output(PROLOG MAIN L("val result = 1")
                    L("print(toStr(result + strLength(subStr(\"abcd\", 1, 3))))"),
                "3");
}

// operands are evaluated from left to right
CG_TEST(s10_operands_left_to_right) {
  expect_output(PROLOG "def f(x: Int): Int =\n" L("print(x)") L("x") MAIN
                    L("val r = f(1) + f(2) * f(3)") L("print(\" \")") L("print(r)"),
                "123 7");
}

// arguments are evaluated from left to right
CG_TEST(s10_arguments_left_to_right) {
  expect_output(PROLOG "def f(x: Int): Int =\n" L("print(x)") L("x")
                       "def sub(a: Int, b: Int): Int = a - b\n" MAIN
                           L("val r = sub(f(1), f(2))") L("print(\" \")") L("print(r)"),
                "12 -1");
}

CG_TEST(s10_recursion_in_expression) {
  expect_output(PROLOG "def fact(n: Int): Int =\n"
                L("if n <= 1 then")
                L("  return 1")
                L("else")
                L("  ()")
                L("n * fact(n - 1)") MAIN L("print(fact(6))"),
                "720");
}

// example from section 5.1
CG_TEST(s10_spec_example_readInt_in_expression) {
  expect_output_in(PROLOG "def factorial(n: Int): Int =\n"
                   L("var result = 1")
                   L("var i = n")
                   L("while i > 1 do")
                   L("  result = result * i")
                   L("  i = i - 1")
                   L("result") MAIN L("val result = 2 * factorial(readInt() + 1)")
                       L("print(result)"),
                   "3\n", "48");
}

CG_TEST(s10_call_in_condition) {
  expect_output(PROLOG "def five(): Int = 5\n" MAIN TF("five() > 3") TF("five() == 4"), "TF");
}

CG_TEST(s10_call_in_while_condition) {
  expect_output(PROLOG "def five(): Int = 5\n" MAIN L("var i = 0") L("while i < five() do")
                    L("  i = i + 1") L("print(i)"),
                "5");
}

CG_TEST(s10_call_result_converted_to_double) {
  expect_output(PROLOG "def five(): Int = 5\n" MAIN L("val d = 0.5 + five()") L("print(d)"),
                "0x1.6p+2");
}

CG_TEST(s10_builtin_in_expression) {
  expect_output(PROLOG MAIN L("val n = strLength(\"abc\") * 2") L("print(n)"), "6");
}

/* ================================================================== */
/* stage 11: BOOLTHEN - Boolean values                                 */
/* ================================================================== */

CG_TEST(s11_print_true_false) {
  expect_output(PROLOG MAIN L("print(true)") L("print(false)"), "truefalse");
}

CG_TEST(s11_boolean_variable) {
  expect_output(PROLOG MAIN L("val a = 1 < 2") L("val b: Boolean = 2 < 1") L("print(a)")
                    L("print(b)"),
                "truefalse");
}

CG_TEST(s11_not) {
  expect_output(PROLOG MAIN L("val a = !true") L("val b = !(1 > 2)") L("print(a)") L("print(b)"),
                "falsetrue");
}

CG_TEST(s11_and_truth_table) {
  expect_output(PROLOG MAIN L("val a = true && true") L("val b = true && false")
                    L("val c = false && true") L("val d = false && false") L("print(a)")
                        L("print(b)") L("print(c)") L("print(d)"),
                "truefalsefalsefalse");
}

CG_TEST(s11_or_truth_table) {
  expect_output(PROLOG MAIN L("val a = true || true") L("val b = true || false")
                    L("val c = false || true") L("val d = false || false") L("print(a)")
                        L("print(b)") L("print(c)") L("print(d)"),
                "truetruetruefalse");
}

// ! > relational > && > ||
CG_TEST(s11_boolean_precedence) {
  expect_output(PROLOG MAIN L("val a = true || false && false") L("val b = !false && false")
                    L("val c = 1 < 2 && 3 > 4") L("val d = 1 < 2 || 3 > 4 && false") L("print(a)")
                        L("print(b)") L("print(c)") L("print(d)"),
                "truefalsefalsetrue");
}

// the right operand of && is not evaluated when the left one is false
CG_TEST(s11_and_short_circuit) {
  expect_output(PROLOG MAIN L("val z = 0") TF("false && 1 / z == 0"), "F");
}

CG_TEST(s11_or_short_circuit) {
  expect_output(PROLOG MAIN L("val z = 0") TF("true || 1 / z == 0"), "T");
}

// ...but it is evaluated when it decides
CG_TEST(s11_and_evaluates_right_operand) {
  expect_exit(PROLOG MAIN L("val z = 0") TF("true && 1 / z == 0"), "", 57);
}

CG_TEST(s11_boolean_equality) {
  expect_output(PROLOG MAIN L("val a = true == false") L("val b = true != false")
                    L("val c = false == false") L("print(a)") L("print(b)") L("print(c)"),
                "falsetruetrue");
}

CG_TEST(s11_if_without_else) {
  expect_output(PROLOG MAIN L("if 1 < 2 then") L("  print(\"a\")") L("if 1 > 2 then")
                    L("  print(\"b\")") L("print(\"c\")"),
                "ac");
}

CG_TEST(s11_boolean_variable_as_condition) {
  expect_output(PROLOG MAIN L("var go = true")
                    L("var i = 0")
                    L("while go do")
                    L("  i = i + 1")
                    L("  if i == 3 then")
                    L("    go = false")
                    L("print(i)"),
                "3");
}

CG_TEST(s11_else_if_chain) {
  expect_output(PROLOG "def cls(x: Int): Unit =\n"
                L("if x < 0 then")
                L("  print(\"neg\")")
                L("else if x == 0 then")
                L("  print(\"zero\")")
                L("else")
                L("  print(\"pos\")") MAIN L("val n = -5") L("cls(n)") L("cls(0)") L("cls(5)"),
                "negzeropos");
}

CG_TEST(s11_boolean_function_and_parameter) {
  expect_output(PROLOG "def isPos(x: Int): Boolean = x > 0\n"
                       "def neg(b: Boolean): Boolean = !b\n" MAIN L("val p = isPos(3)")
                           L("val q = neg(p)") L("print(p)") L("print(q)"),
                "truefalse");
}

CG_TEST(s11_toStr_boolean) {
  expect_output(PROLOG MAIN L("val s = toStr(true)") L("val t = toStr(false)")
                    L("val u = s + \"/\" + t") L("print(u)"),
                "true/false");
}

CG_TEST(s11_readBoolean) {
  expect_output_in(PROLOG MAIN L("val a = readBoolean()") L("val b = readBoolean()") L("print(a)")
                       L("print(b)"),
                   "true\nfalse\n", "truefalse");
}

/* ================================================================== */
/* stage 12: CONTROL - if as expression, for                           */
/* ================================================================== */

// example from section 5.3
CG_TEST(s12_if_expression_then) {
  expect_output(PROLOG MAIN L("var x = -5") L("val absolute = if x < 0 then 0 - x else x")
                    L("print(absolute)"),
                "5");
}

CG_TEST(s12_if_expression_else) {
  expect_output(PROLOG MAIN L("var x = 7") L("val absolute = if x < 0 then 0 - x else x")
                    L("print(absolute)"),
                "7");
}

CG_TEST(s12_if_expression_with_blocks) {
  expect_output(PROLOG MAIN L("var x = -5")
                    L("val abs2 = if x < 0 then")
                    L("    0 - x")
                    L("else")
                    L("    x")
                    L("print(abs2)"),
                "5");
}

CG_TEST(s12_if_expression_one_line_and_block) {
  expect_output(PROLOG MAIN L("var x = 3")
                    L("val abs3 = if x < 0 then 0 - x else")
                    L("    x")
                    L("print(abs3)"),
                "3");
}

CG_TEST(s12_if_expression_block_with_declaration) {
  expect_output(PROLOG MAIN L("val x = -5")
                    L("val r = if x < 0 then")
                    L("    val t = 0 - x")
                    L("    t * 2")
                    L("else")
                    L("    x")
                    L("print(r)"),
                "10");
}

// the Int branch is converted when the if has type Double
CG_TEST(s12_if_expression_int_branch_to_double) {
  expect_output(PROLOG MAIN L("val d = if 1 < 2 then 1 else 2.5") L("print(d)"), "0x1p+0");
}

CG_TEST(s12_if_expression_else_if) {
  expect_output(PROLOG MAIN L("val x = 0")
                    L("val s = if x < 0 then \"neg\" else if x == 0 then \"zero\" else \"pos\"")
                    L("print(s)"),
                "zero");
}

CG_TEST(s12_if_expression_as_function_body) {
  expect_output(PROLOG "def max(a: Int, b: Int): Int = if a > b then a else b\n" MAIN
                    L("val p = max(3, 9)") L("val q = max(9, 3)") L("print(p)") L("print(q)"),
                "99");
}

CG_TEST(s12_if_statement_with_one_line_branches) {
  expect_output(PROLOG MAIN L("val x = 1") L("if x > 0 then print(\"p\") else print(\"n\")"),
                "p");
}

CG_TEST(s12_for_to) {
  expect_output(PROLOG MAIN L("for i <- 1 to 5 do") L("  print(i)"), "12345");
}

CG_TEST(s12_for_until) {
  expect_output(PROLOG MAIN L("for i <- 0 until 3 do") L("  print(i)"), "012");
}

CG_TEST(s12_for_by) {
  expect_output(PROLOG MAIN L("for i <- 1 to 10 by 2 do") L("  print(i)"), "13579");
}

CG_TEST(s12_for_by_reaches_end) {
  expect_output(PROLOG MAIN L("for i <- 0 to 10 by 5 do") L("  print(i)"), "0510");
}

CG_TEST(s12_for_negative_step) {
  expect_output(PROLOG MAIN L("for i <- 5 to 1 by -1 do") L("  print(i)"), "54321");
}

CG_TEST(s12_for_negative_step_skips_end) {
  expect_output(PROLOG MAIN L("for i <- 10 to 1 by -3 do") L("  print(i)"), "10741");
}

CG_TEST(s12_for_empty_to_range) {
  expect_output(PROLOG MAIN L("for i <- 5 to 1 do") L("  print(i)") L("print(\"e\")"), "e");
}

CG_TEST(s12_for_empty_until_range) {
  expect_output(PROLOG MAIN L("for i <- 3 until 3 do") L("  print(i)") L("print(\"e\")"), "e");
}

CG_TEST(s12_for_single_iteration) {
  expect_output(PROLOG MAIN L("for i <- 3 to 3 do") L("  print(i)"), "3");
}

CG_TEST(s12_for_one_line_body) {
  expect_output(PROLOG MAIN L("for i <- 1 to 3 do print(i)"), "123");
}

// example from section 5.3
CG_TEST(s12_for_multiline_with_guards) {
  expect_output(PROLOG MAIN L("val limit = 10")
                    L("for")
                    L("  i <- 0 until limit")
                    L("  if i != 3")
                    L("  if i < 8")
                    L("do")
                    L("  print(i)"),
                "0124567");
}

// bounds and step are evaluated exactly once, before the first iteration
CG_TEST(s12_for_bounds_evaluated_once) {
  expect_output(PROLOG MAIN L("var n = 3")
                    L("for i <- 1 to n do")
                    L("  n = n + 1")
                    L("  print(i)")
                    L("print(\" \")")
                    L("print(n)"),
                "123 6");
}

CG_TEST(s12_for_step_from_variable) {
  expect_output(PROLOG MAIN L("val s = 3") L("for i <- 0 to 9 by s do") L("  print(i)"), "0369");
}

CG_TEST(s12_for_variable_is_own_scope) {
  expect_output(PROLOG MAIN L("val i = 100") L("for i <- 1 to 2 do") L("  print(i)") L("print(i)"),
                "12100");
}

CG_TEST(s12_for_declaration_in_body) {
  expect_output(PROLOG MAIN L("for i <- 1 to 3 do") L("  val sq = i * i") L("  print(sq)"), "149");
}

// the inner loop must not overwrite the bounds of the outer one
CG_TEST(s12_for_nested) {
  expect_output(PROLOG MAIN L("for i <- 1 to 2 do")
                    L("  for j <- 1 to 3 do")
                    L("    val v = i * 10 + j")
                    L("    print(v)")
                    L("    print(\" \")"),
                "11 12 13 21 22 23 ");
}

// ...not even when it is in another function
CG_TEST(s12_for_calls_function_with_for) {
  expect_output(PROLOG "def inner(): Unit =\n" L("for k <- 1 to 3 do") L("  print(\"k\")") MAIN
                    L("for i <- 1 to 2 do") L("  inner()") L("  print(i)"),
                "kkk1kkk2");
}

CG_TEST(s12_return_from_for) {
  expect_output(PROLOG "def find(): Int =\n"
                L("for i <- 1 to 10 do")
                L("  if i * i > 20 then")
                L("    return i")
                L("  else")
                L("    ()")
                L("return 0") MAIN L("val r = find()") L("print(r)"),
                "5");
}

// zero step that is not a literal: run-time error 40
CG_TEST(s12_for_zero_step_at_runtime) {
  expect_exit_out(PROLOG MAIN L("print(\"a\")") L("val z = 0") L("for i <- 1 to 5 by z do")
                      L("  print(i)"),
                  "", 40, "a");
}

CG_TEST(s12_for_many_iterations_clean_stacks) {
  expect_clean_stacks(PROLOG MAIN L("var sum = 0") L("for i <- 1 to 1000 do") L("  sum = sum + i")
                          L("print(sum)"),
                      "", "500500");
}

/* ================================================================== */
/* stage 13: VALMEM - members of values                                */
/* ================================================================== */

CG_TEST(s13_int_toString) {
  expect_output(PROLOG MAIN L("val x = 42") L("val s = x.toString") L("print(s)"), "42");
}

// IFJ26 differs from Scala here: Double.toString is "%.2f"
CG_TEST(s13_double_toString) {
  expect_output(PROLOG MAIN L("val s = (1.2345).toString") L("print(s)"), "1.23");
}

CG_TEST(s13_string_and_unit_toString) {
  expect_output(PROLOG MAIN L("val u = ()") L("val a = u.toString") L("val b = \"x\".toString")
                    L("print(a)") L("print(b)"),
                "()x");
}

CG_TEST(s13_string_length) {
  expect_output(PROLOG MAIN L("val n = \"abc\".length") L("val e = \"\".length") L("print(n)")
                    L("print(e)"),
                "30");
}

CG_TEST(s13_double_toInt) {
  expect_output(PROLOG MAIN L("val d = 3.7") L("val m = -3.7") L("val a = d.toInt")
                    L("val b = m.toInt") L("print(a)") L("print(\"|\")") L("print(b)"),
                "3|-3");
}

CG_TEST(s13_floor_positive) {
  expect_output(PROLOG MAIN L("val d = 2.7") L("val f = d.floor") L("print(f)"), "0x1p+1");
}

CG_TEST(s13_floor_negative) {
  expect_output(PROLOG MAIN L("val d = -2.5") L("val f = d.floor") L("print(f)"), "-0x1.8p+1");
}

CG_TEST(s13_floor_whole_numbers) {
  expect_output(PROLOG MAIN L("val a = 4.0") L("val b = -4.0") L("val x = a.floor")
                    L("val y = b.floor") L("print(x)") L("print(\"|\")") L("print(y)"),
                "0x1p+2|-0x1p+2");
}

CG_TEST(s13_chained_members) {
  expect_output(PROLOG MAIN L("val number = -2.5") L("val k = number.floor.toInt") L("print(k)"),
                "-3");
}

CG_TEST(s13_member_in_expression) {
  expect_output(PROLOG MAIN L("val x = 42") L("val n = \"abc\".length + 1")
                    L("val s = x.toString + \"!\"") L("print(n)") L("print(s)"),
                "442!");
}

/* ================================================================== */
/* stage 14: EXTKW - extension methods                                 */
/* ================================================================== */

#define EXT_INT                                                                \
  "extension (value: Int)\n"                                                   \
  "  def twice: Int = value * 2\n"                                             \
  "  def foo(): String = \"foo\"\n"                                            \
  "  def plus(other: Int): Int = value + other\n"                              \
  "  def minus(other: Int): Int = value - other\n"

CG_TEST(s14_method_without_parameters) {
  expect_output(PROLOG EXT_INT MAIN L("val x: Int = 6") L("val y = x.twice") L("print(y)"), "12");
}

CG_TEST(s14_method_with_empty_parameter_list) {
  expect_output(PROLOG EXT_INT MAIN L("val x: Int = 6") L("val z = x.foo()") L("print(z)"), "foo");
}

CG_TEST(s14_method_with_parameter) {
  expect_output(PROLOG EXT_INT MAIN L("val x: Int = 6") L("val w = x.plus(12)") L("print(w)"),
                "18");
}

// the receiver is the first operand, the argument the second
CG_TEST(s14_receiver_and_argument_order) {
  expect_output(PROLOG EXT_INT MAIN L("val t = 10") L("val r = t.minus(3)") L("print(r)"), "7");
}

// example from section 5.9
CG_TEST(s14_spec_example) {
  expect_output(PROLOG EXT_INT MAIN L("val x: Int = 6") L("val y = x.twice") L("val z = x.foo()")
                    L("val w = x.plus(12)") L("print(y)") L("print(z)") L("print(w)"),
                "12foo18");
}

CG_TEST(s14_method_on_string) {
  expect_output(PROLOG "extension (s: String)\n"
                       "  def shout: String = s + \"!\"\n" MAIN L("val h = \"hi\"")
                           L("val r = h.shout") L("print(r)"),
                "hi!");
}

CG_TEST(s14_method_defined_after_use) {
  expect_output(PROLOG MAIN L("val x = 4") L("val y = x.sq") L("print(y)")
                "extension (v: Int)\n"
                "  def sq: Int = v * v\n",
                "16");
}

CG_TEST(s14_method_with_loop_and_locals) {
  expect_output(PROLOG "extension (n: Int)\n"
                       "  def sumTo: Int =\n"
                       "    var s = 0\n"
                       "    var i = 1\n"
                       "    while i <= n do\n"
                       "      s = s + i\n"
                       "      i = i + 1\n"
                       "    s\n" MAIN L("val x = 5") L("val r = x.sumTo") L("print(r)"),
                "15");
}

// one name for different types is allowed, the methods must not clash
CG_TEST(s14_same_name_for_different_types) {
  expect_output(PROLOG "extension (v: Int)\n"
                       "  def describe: String = \"int\"\n"
                       "extension (v: String)\n"
                       "  def describe: String = \"str\"\n" MAIN L("val i = 1")
                           L("val s = \"a\"") L("val a = i.describe") L("val b = s.describe")
                               L("print(a)") L("print(b)"),
                "intstr");
}

/* ================================================================== */
/* stage 15: PARAMLISTS - no or several parameter lists                */
/* ================================================================== */

// example from section 5.10
CG_TEST(s15_spec_example) {
  expect_output(PROLOG "def answer: Int = 42\n"
                       "def answerWithParens(): Int = 42\n"
                       "def add(a: Int)(b: Int)(c: Int): Int = a + b + c\n"
                       "def offset()(value: Int): Int = value + 1\n" MAIN L("val x = answer")
                           L("val y = answerWithParens()") L("val sum = add(x)(y)(1)")
                               L("val result = offset()(sum)") L("print(result)"),
                "86");
}

CG_TEST(s15_function_without_parameter_list) {
  expect_output(PROLOG "def answer: Int = 42\n" MAIN L("val x = answer") L("print(x)"), "42");
}

// every use evaluates the body again
CG_TEST(s15_no_parameter_list_is_evaluated_each_time) {
  expect_output(PROLOG "def tick: Int =\n" L("print(\"t\")") L("1") MAIN L("val a = tick")
                    L("val b = tick") L("val c = a + b") L("print(c)"),
                "tt2");
}

CG_TEST(s15_three_parameter_lists) {
  expect_output(PROLOG "def add(a: Int)(b: Int)(c: Int): Int = a + b + c\n" MAIN
                    L("val r = add(1)(2)(3)") L("print(r)"),
                "6");
}

CG_TEST(s15_parameter_order_across_lists) {
  expect_output(PROLOG "def f(a: Int)(b: Int, c: Int): Int = a * 100 + b * 10 + c\n" MAIN
                    L("val r = f(1)(2, 3)") L("print(r)"),
                "123");
}

CG_TEST(s15_empty_first_list) {
  expect_output(PROLOG "def offset()(value: Int): Int = value + 1\n" MAIN L("val r = offset()(5)")
                    L("print(r)"),
                "6");
}

// allowed even without FUNEXP
CG_TEST(s15_no_parameter_list_in_expression) {
  expect_output(PROLOG "def answer: Int = 42\n" MAIN L("val y = answer + 1") L("print(y)"), "43");
}

CG_TEST(s15_no_parameter_list_as_argument) {
  expect_output(PROLOG "def answer: Int = 42\n"
                       "def show(x: Int): Unit = print(x)\n" MAIN L("show(answer)"),
                "42");
}

// arguments: left to right, list by list; then the body
CG_TEST(s15_arguments_left_to_right_by_list) {
  expect_output(PROLOG "def a: Int =\n" L("print(\"a\")") L("1")
                       "def b: Int =\n" L("print(\"b\")") L("2")
                       "def pair(x: Int)(y: Int): Int =\n" L("print(\"|\")") L("x * 10 + y") MAIN
                           L("val r = pair(a)(b)") L("print(r)"),
                "ab|12");
}

CG_TEST(s15_recursion_with_parameter_lists) {
  expect_output(PROLOG "def sumDown(n: Int)(acc: Int): Int =\n"
                L("if n == 0 then")
                L("  return acc")
                L("else")
                L("  ()")
                L("val m = n - 1")
                L("val s = acc + n")
                L("return sumDown(m)(s)") MAIN L("val r = sumDown(10)(0)") L("print(r)"),
                "55");
}

/* ================================================================== */
/* runner                                                              */
/* ================================================================== */

typedef struct {
  const TTest *test;
  const char *name;
} entry_t;

#define T(name) {name, #name}

static const struct {
  const char *tcase; // also the TCase name for CK_RUN_CASE
  const char *tag;   // CK_INCLUDE_TAGS / CK_EXCLUDE_TAGS
} STAGES[] = {
    {NULL, NULL}, // stages start at 1
    {"s1_skeleton", "base"},
    {"s2_print", "base"},
    {"s3_variables", "base"},
    {"s4_expressions", "base"},
    {"s5_if", "base"},
    {"s6_while", "base"},
    {"s7_functions", "base"},
    {"s8_builtins", "base"},
    {"s9_programs", "base"},
    {"s10_FUNEXP", "FUNEXP"},
    {"s11_BOOLTHEN", "BOOLTHEN"},
    {"s12_CONTROL", "CONTROL"},
    {"s13_VALMEM", "VALMEM"},
    {"s14_EXTKW", "EXTKW"},
    {"s15_PARAMLISTS", "PARAMLISTS"},
};
#define STAGE_CNT ((int)(sizeof(STAGES) / sizeof(STAGES[0])) - 1)

// "s12_for_to" -> 12
static int stage_of(const char *name) {
  return name[0] == 's' ? atoi(name + 1) : 0;
}

static bool exact_match(const entry_t *tests, size_t n, const char *filter) {
  for (size_t i = 0; i < n; i++) {
    if (strcmp(tests[i].name, filter) == 0) {
      return true;
    }
  }
  return false;
}

/**
 * Builds a suite of the selected tests: stage <= max_stage, only_stage (if >0),
 * and name == filter (exact) or name starting with filter.
 */
static Suite *build_suite(const entry_t *tests, size_t n, const char *filter, int max_stage,
                          int only_stage, int *selected) {
  Suite *s = suite_create("codegen");
  TCase *tcases[STAGE_CNT + 1] = {0};
  bool exact = filter != NULL && exact_match(tests, n, filter);
  *selected = 0;
  for (size_t i = 0; i < n; i++) {
    int st = stage_of(tests[i].name);
    if (st < 1 || st > STAGE_CNT || st > max_stage || (only_stage > 0 && st != only_stage)) {
      continue;
    }
    if (filter != NULL && (exact ? strcmp(tests[i].name, filter) != 0
                                 : strncmp(tests[i].name, filter, strlen(filter)) != 0)) {
      continue;
    }
    if (tcases[st] == NULL) {
      tcases[st] = tcase_create(STAGES[st].tcase);
      tcase_set_tags(tcases[st], STAGES[st].tag);
      tcase_set_timeout(tcases[st], 30);
      suite_add_tcase(s, tcases[st]);
    }
    tcase_add_test(tcases[st], tests[i].test);
    (*selected)++;
  }
  return s;
}

// one line per stage: GREEN / RED, and which stage to work on next
static int run_tdd(const entry_t *tests, size_t n) {
  setenv("CG_QUIET", "1", 1);
  int next = 0;
  printf("\n  codegen TDD stages (every test in its own process)\n\n");
  for (int st = 1; st <= STAGE_CNT; st++) {
    int total = 0, failed = 0;
    char names[200] = "";
    for (size_t i = 0; i < n; i++) {
      if (stage_of(tests[i].name) != st) {
        continue;
      }
      int selected;
      Suite *s = build_suite(tests, n, tests[i].name, STAGE_CNT, st, &selected);
      SRunner *sr = srunner_create(s);
      srunner_set_fork_status(sr, CK_FORK);
      srunner_run_all(sr, CK_SILENT);
      total++;
      if (srunner_ntests_failed(sr) > 0) {
        if (++failed <= 3) {
          strncat(names, " ", sizeof(names) - strlen(names) - 1);
          strncat(names, tests[i].name, sizeof(names) - strlen(names) - 1);
        }
      }
      srunner_free(sr);
    }
    printf("  %-16s %-10s ", STAGES[st].tcase, STAGES[st].tag);
    if (failed == 0) {
      printf("GREEN  %d/%d\n", total, total);
    } else {
      printf("RED    %d of %d fail:%s%s\n", failed, total, names, failed > 3 ? " ..." : "");
      if (next == 0) {
        next = st;
      }
    }
    fflush(stdout);
  }
  if (next != 0) {
    printf("\n  next: make test T=%.*s_   (or one test: make test T=<name>)\n",
           (int)(strchr(STAGES[next].tcase, '_') - STAGES[next].tcase), STAGES[next].tcase);
  } else {
    printf("\n  all stages GREEN\n");
  }
  return next != 0;
}

int main(int argc, char **argv) {
  const entry_t tests[] = {
      // stage 1
      T(s1_header_is_first_line), T(s1_main_unit_body), T(s1_main_any_name),
      T(s1_main_annotation_on_own_line), T(s1_main_one_line_body),
      T(s1_main_is_not_first_function), T(s1_main_body_value_is_discarded),
      T(s1_clean_stacks_after_main),
      // stage 2
      T(s2_print_int), T(s2_print_zero), T(s2_print_int_with_underscores), T(s2_print_string),
      T(s2_print_empty_string), T(s2_print_string_with_spaces), T(s2_print_string_escapes),
      T(s2_print_string_with_hash), T(s2_print_string_special_chars),
      T(s2_print_string_nil_is_not_unit), T(s2_print_double), T(s2_print_double_literal_forms),
      T(s2_print_unit), T(s2_print_sequence), T(s2_statements_separated_by_semicolon),
      T(s2_print_multiline_string),
      // stage 3
      T(s3_val_int), T(s3_var_with_type), T(s3_val_string), T(s3_val_double), T(s3_assignment),
      T(s3_assignment_repeated), T(s3_copy_variable), T(s3_copy_then_change_original),
      T(s3_double_initialised_with_int), T(s3_double_assigned_int), T(s3_unit_variable),
      T(s3_many_variables), T(s3_identifier_forms),
      // stage 4
      T(s4_int_add), T(s4_int_sub_negative_result), T(s4_int_mul), T(s4_int_div),
      T(s4_int_div_negative_truncates_toward_zero), T(s4_mul_before_add), T(s4_parentheses),
      T(s4_sub_is_left_associative), T(s4_div_is_left_associative),
      T(s4_expression_with_variables), T(s4_complex_int_expression), T(s4_unary_minus_literal),
      T(s4_unary_minus_variable), T(s4_unary_minus_double), T(s4_unary_minus_twice),
      T(s4_unary_minus_precedence), T(s4_double_add), T(s4_double_mul), T(s4_double_div),
      T(s4_mixed_int_plus_double), T(s4_mixed_double_times_int), T(s4_mixed_division_is_double),
      T(s4_mixed_with_variables), T(s4_concat), T(s4_concat_chain_with_variables),
      T(s4_concat_empty_strings), T(s4_int_division_by_zero), T(s4_double_division_by_zero),
      T(s4_output_before_runtime_error_is_kept),
      // stage 5
      T(s5_if_then_branch), T(s5_if_else_branch), T(s5_less_than), T(s5_less_or_equal),
      T(s5_greater_than), T(s5_greater_or_equal), T(s5_equal), T(s5_not_equal),
      T(s5_relations_of_negative_numbers), T(s5_relations_double),
      T(s5_relations_mixed_int_double), T(s5_relations_strings_lexicographic),
      T(s5_equality_strings), T(s5_condition_with_arithmetic), T(s5_nested_if),
      T(s5_shadowing_in_branch), T(s5_same_name_declared_in_both_branches),
      T(s5_else_with_unit_body), T(s5_branch_assigns_outer_variable), T(s5_several_ifs),
      // stage 6
      T(s6_while_counts), T(s6_while_zero_iterations), T(s6_while_countdown), T(s6_while_sum),
      T(s6_declaration_inside_loop), T(s6_nested_loops), T(s6_if_inside_loop),
      T(s6_two_loops_one_after_another), T(s6_build_string_in_loop),
      T(s6_shadowing_in_loop_body), T(s6_many_iterations_clean_stacks),
      // stage 7
      T(s7_call_unit_function), T(s7_call_twice), T(s7_function_returns_int), T(s7_parameter),
      T(s7_parameter_order), T(s7_five_parameters_order), T(s7_parameters_of_different_types),
      T(s7_variables_as_arguments), T(s7_last_expression_is_result), T(s7_return_statement),
      T(s7_return_from_branches), T(s7_return_from_loop), T(s7_function_defined_after_main),
      T(s7_body_ending_with_declaration_returns_unit), T(s7_unit_function_discards_body_value),
      T(s7_unit_function_discards_return_value), T(s7_bare_return), T(s7_inferred_return_type),
      T(s7_string_function), T(s7_int_argument_for_double_parameter),
      T(s7_int_body_of_double_function), T(s7_assign_call_result), T(s7_call_as_function_body),
      T(s7_call_statement_result_is_discarded), T(s7_same_local_names_in_functions),
      T(s7_parameter_shadowed_in_block), T(s7_caller_variable_unchanged),
      T(s7_callee_locals_do_not_touch_caller), T(s7_function_named_like_builtin),
      T(s7_recursion_factorial), T(s7_recursion_fibonacci), T(s7_recursion_string_accumulator),
      T(s7_mutual_recursion), T(s7_deep_recursion), T(s7_calls_in_loop_clean_stacks),
      // stage 8
      T(s8_readLine_keeps_newline), T(s8_readLine_last_line_without_newline),
      T(s8_readLine_at_eof_is_empty), T(s8_readLine_empty_line), T(s8_readLine_two_lines),
      T(s8_readInt), T(s8_readInt_negative), T(s8_readInt_without_newline),
      T(s8_readInt_invalid_is_zero), T(s8_readInt_with_spaces_is_zero),
      T(s8_readInt_with_underscore_is_zero), T(s8_readInt_decimal_text_is_zero),
      T(s8_readInt_at_eof_is_zero), T(s8_readInt_several), T(s8_readDouble),
      T(s8_readDouble_exponent), T(s8_readDouble_integer_text), T(s8_readDouble_invalid_is_zero),
      T(s8_readDouble_at_eof_is_zero), T(s8_toStr_int), T(s8_toStr_double_two_decimals),
      T(s8_toStr_string_and_unit), T(s8_toStr_result_is_string), T(s8_toInt),
      T(s8_toInt_of_int_argument), T(s8_strLength), T(s8_subStr), T(s8_subStr_with_variables),
      T(s8_subStr_start_negative), T(s8_subStr_end_negative), T(s8_subStr_start_after_end),
      T(s8_subStr_start_at_length), T(s8_subStr_end_after_length), T(s8_subStr_of_empty_string),
      T(s8_ord), T(s8_chr), T(s8_chr_out_of_range), T(s8_chr_negative),
      T(s8_print_returns_unit), T(s8_spec_example_factorial), T(s8_read_lines_until_eof),
      // stage 9
      T(s9_gcd), T(s9_primes), T(s9_reverse_string), T(s9_sum_until_zero),
      T(s9_average_of_doubles), T(s9_collatz), T(s9_caesar_cipher),
      // stage 10 FUNEXP
      T(s10_print_expression), T(s10_call_in_expression), T(s10_expressions_as_arguments),
      T(s10_nested_builtin_calls), T(s10_operands_left_to_right),
      T(s10_arguments_left_to_right), T(s10_recursion_in_expression),
      T(s10_spec_example_readInt_in_expression), T(s10_call_in_condition),
      T(s10_call_in_while_condition), T(s10_call_result_converted_to_double),
      T(s10_builtin_in_expression),
      // stage 11 BOOLTHEN
      T(s11_print_true_false), T(s11_boolean_variable), T(s11_not), T(s11_and_truth_table),
      T(s11_or_truth_table), T(s11_boolean_precedence), T(s11_and_short_circuit),
      T(s11_or_short_circuit), T(s11_and_evaluates_right_operand), T(s11_boolean_equality),
      T(s11_if_without_else), T(s11_boolean_variable_as_condition), T(s11_else_if_chain),
      T(s11_boolean_function_and_parameter), T(s11_toStr_boolean), T(s11_readBoolean),
      // stage 12 CONTROL
      T(s12_if_expression_then), T(s12_if_expression_else), T(s12_if_expression_with_blocks),
      T(s12_if_expression_one_line_and_block), T(s12_if_expression_block_with_declaration),
      T(s12_if_expression_int_branch_to_double), T(s12_if_expression_else_if),
      T(s12_if_expression_as_function_body), T(s12_if_statement_with_one_line_branches),
      T(s12_for_to), T(s12_for_until), T(s12_for_by), T(s12_for_by_reaches_end),
      T(s12_for_negative_step), T(s12_for_negative_step_skips_end), T(s12_for_empty_to_range),
      T(s12_for_empty_until_range), T(s12_for_single_iteration), T(s12_for_one_line_body),
      T(s12_for_multiline_with_guards),
      T(s12_for_bounds_evaluated_once), T(s12_for_step_from_variable),
      T(s12_for_variable_is_own_scope), T(s12_for_declaration_in_body), T(s12_for_nested),
      T(s12_for_calls_function_with_for), T(s12_return_from_for),
      T(s12_for_zero_step_at_runtime), T(s12_for_many_iterations_clean_stacks),
      // stage 13 VALMEM
      T(s13_int_toString), T(s13_double_toString), T(s13_string_and_unit_toString),
      T(s13_string_length), T(s13_double_toInt), T(s13_floor_positive), T(s13_floor_negative),
      T(s13_floor_whole_numbers), T(s13_chained_members), T(s13_member_in_expression),
      // stage 14 EXTKW
      T(s14_method_without_parameters), T(s14_method_with_empty_parameter_list),
      T(s14_method_with_parameter), T(s14_receiver_and_argument_order), T(s14_spec_example),
      T(s14_method_on_string), T(s14_method_defined_after_use),
      T(s14_method_with_loop_and_locals), T(s14_same_name_for_different_types),
      // stage 15 PARAMLISTS
      T(s15_spec_example), T(s15_function_without_parameter_list),
      T(s15_no_parameter_list_is_evaluated_each_time), T(s15_three_parameter_lists),
      T(s15_parameter_order_across_lists), T(s15_empty_first_list),
      T(s15_no_parameter_list_in_expression), T(s15_no_parameter_list_as_argument),
      T(s15_arguments_left_to_right_by_list), T(s15_recursion_with_parameter_lists),
  };
  const size_t n = sizeof(tests) / sizeof(tests[0]);

  const char *filter = NULL;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--list") == 0) {
      for (size_t k = 0; k < n; k++) {
        int st = stage_of(tests[k].name);
        printf("%-16s %-10s %s\n", STAGES[st].tcase, STAGES[st].tag, tests[k].name);
      }
      return 0;
    }
    if (strcmp(argv[i], "--tdd") == 0) {
      return run_tdd(tests, n);
    }
    if (strcmp(argv[i], "--help") == 0) {
      printf("usage: %s [--list | --tdd | NAME | PREFIX]\n"
             "  NAME     one test (exact name, see --list)\n"
             "  PREFIX   all tests whose name starts with it, e.g. s4_ or s7_recursion\n"
             "  env STAGE=N runs stages 1..N only; CK_FORK=no for a debugger\n",
             argv[0]);
      return 0;
    }
    filter = argv[i];
  }

  const char *stage_env = getenv("STAGE");
  int max_stage = (stage_env != NULL && *stage_env != '\0') ? atoi(stage_env) : STAGE_CNT;

  int selected;
  Suite *s = build_suite(tests, n, filter, max_stage, 0, &selected);
  if (selected == 0) {
    fprintf(stderr, "no test matches '%s' (stage <= %d); see --list\n", filter ? filter : "",
                    max_stage);
    (void)s; // Check 0.15 frees suites only through srunner_free()
    return 2;
  }
  SRunner *sr = srunner_create(s);
  if (selected > 1 && srunner_fork_status(sr) == CK_NOFORK) {
    fprintf(stderr,
            "warning: %d tests without fork - the scanner keeps static state, only the first "
            "test is reliable. Select one test or use CK_FORK=yes.\n",
            selected);
  }
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

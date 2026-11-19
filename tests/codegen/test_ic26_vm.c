/**
 * @file tests/codegen/test_ic26_vm.c
 * @brief Self-test of the test oracle ic26_vm.c (make selftest).
 *
 * Hand-written IFJcode26 programs with the result section 7 of the
 * specification requires. A codegen test is only as good as the interpreter
 * that judges it: these make sure it is not more lenient than ic26int.
 */

#include "ic26_vm.h"

#include <check.h>
#include <stdlib.h>
#include <string.h>

#define H ".IFJcode26\n"

static ic26_result_t res;

static void run(const char *code, const char *in, int exit_code, const char *out) {
  ic26_run(code, in, 100000, &res);
  ck_assert_msg(res.exit_code == exit_code, "exit %d, expected %d (%s, line %d)", res.exit_code,
                exit_code, res.error, res.error_line);
  if (out != NULL) {
    ck_assert_str_eq(res.out, out);
  }
  ic26_result_free(&res);
}

/* ---------------------------------------------------------- program form */

START_TEST(header_required) { run("WRITE int@1\n", "", 51, NULL); }
END_TEST

START_TEST(header_comments_and_case) {
  run("# comment\n.IFJcode26 # c\n\nwrite int@1 # c\nWrItE string@x\n", "", 0, "1x");
}
END_TEST

START_TEST(unknown_instruction) { run(H "FOO GF@x\n", "", 51, NULL); }
END_TEST

START_TEST(wrong_operand_count) { run(H "MOVE GF@x\n", "", 51, NULL); }
END_TEST

START_TEST(bad_constants) {
  run(H "WRITE int@1.5\n", "", 51, NULL);
}
END_TEST

START_TEST(bad_string_escape) { run(H "WRITE string@a\\1b\n", "", 51, NULL); }
END_TEST

START_TEST(frame_names_case_sensitive) { run(H "DEFVAR gf@x\n", "", 51, NULL); }
END_TEST

START_TEST(empty_program_ends_with_0) { run(H, "", 0, ""); }
END_TEST

/* ------------------------------------------------------------- frames */

START_TEST(defvar_twice_is_52) { run(H "DEFVAR GF@x\nDEFVAR GF@x\n", "", 52, NULL); }
END_TEST

START_TEST(missing_variable_is_54) { run(H "MOVE GF@x int@1\n", "", 54, NULL); }
END_TEST

START_TEST(uninitialised_read_is_56) {
  run(H "DEFVAR GF@x\nWRITE GF@x\n", "", 56, NULL);
}
END_TEST

START_TEST(lf_without_frame_is_55) { run(H "DEFVAR LF@x\n", "", 55, NULL); }
END_TEST

START_TEST(pushframe_without_createframe_is_55) { run(H "PUSHFRAME\n", "", 55, NULL); }
END_TEST

START_TEST(popframe_empty_is_55) { run(H "POPFRAME\n", "", 55, NULL); }
END_TEST

START_TEST(frames_push_pop) {
  run(H "CREATEFRAME\nDEFVAR TF@a\nMOVE TF@a int@7\nPUSHFRAME\nWRITE LF@a\n"
        "CREATEFRAME\nDEFVAR TF@a\nMOVE TF@a int@8\nPUSHFRAME\nWRITE LF@a\n"
        "POPFRAME\nWRITE LF@a\nWRITE TF@a\n",
      "", 0, "7878");
}
END_TEST

START_TEST(tf_undefined_after_pushframe) {
  run(H "CREATEFRAME\nPUSHFRAME\nDEFVAR TF@x\n", "", 55, NULL);
}
END_TEST

/* ------------------------------------------------------- stack, calls */

START_TEST(pops_empty_is_56) { run(H "DEFVAR GF@x\nPOPS GF@x\n", "", 56, NULL); }
END_TEST

START_TEST(return_without_call_is_56) { run(H "RETURN\n", "", 56, NULL); }
END_TEST

START_TEST(call_and_return) {
  run(H "CALL f\nWRITE string@b\nEXIT int@0\nLABEL f\nWRITE string@a\nRETURN\n", "", 0, "ab");
}
END_TEST

START_TEST(clears) {
  run(H "PUSHS int@1\nPUSHS int@2\nCLEARS\nDEFVAR GF@x\nPOPS GF@x\n", "", 56, NULL);
}
END_TEST

START_TEST(stack_operand_order) {
  run(H "PUSHS int@10\nPUSHS int@3\nSUBS\nDEFVAR GF@x\nPOPS GF@x\nWRITE GF@x\n", "", 0, "7");
}
END_TEST

START_TEST(stack_depth_reported) {
  ic26_run(H "PUSHS int@1\nPUSHS int@2\nCREATEFRAME\nPUSHFRAME\n", "", 0, &res);
  ck_assert_int_eq(res.exit_code, 0);
  ck_assert_uint_eq(res.data_stack_left, 2);
  ck_assert_uint_eq(res.frames_left, 1);
  ic26_result_free(&res);
}
END_TEST

/* -------------------------------------------------------- arithmetic */

START_TEST(add_mixed_types_is_53) { run(H "PUSHS int@1\nPUSHS float@0x1p+0\nADDS\n", "", 53, NULL); }
END_TEST

START_TEST(idiv_truncates_toward_zero) {
  run(H "DEFVAR GF@x\nIDIV GF@x int@-5 int@2\nWRITE GF@x\n", "", 0, "-2");
}
END_TEST

START_TEST(idiv_by_zero_is_57) { run(H "DEFVAR GF@x\nIDIV GF@x int@1 int@0\n", "", 57, NULL); }
END_TEST

START_TEST(div_by_zero_is_57) {
  run(H "DEFVAR GF@x\nDIV GF@x float@0x1p+0 float@0x0p+0\n", "", 57, NULL);
}
END_TEST

START_TEST(div_needs_floats) { run(H "DEFVAR GF@x\nDIV GF@x int@1 int@1\n", "", 53, NULL); }
END_TEST

START_TEST(float_constant_forms) {
  run(H "WRITE float@0x1.8p+1\nWRITE string@|\nWRITE float@2.5\n", "", 0, "0x1.8p+1|0x1.4p+1");
}
END_TEST

/* ------------------------------------------------ relations and bools */

START_TEST(lt_strings_lexicographic) {
  run(H "DEFVAR GF@b\nLT GF@b string@abc string@abd\nWRITE GF@b\n", "", 0, "true");
}
END_TEST

START_TEST(lt_with_nil_is_53) { run(H "DEFVAR GF@b\nLT GF@b nil@nil int@1\n", "", 53, NULL); }
END_TEST

START_TEST(lt_mixed_types_is_53) { run(H "DEFVAR GF@b\nLT GF@b int@1 string@a\n", "", 53, NULL); }
END_TEST

START_TEST(eq_with_nil_allowed) {
  run(H "DEFVAR GF@b\nEQ GF@b nil@nil int@1\nWRITE GF@b\n", "", 0, "false");
}
END_TEST

START_TEST(eq_mixed_types_is_53) { run(H "DEFVAR GF@b\nEQ GF@b int@1 float@0x1p+0\n", "", 53, NULL); }
END_TEST

START_TEST(and_needs_bools) { run(H "DEFVAR GF@b\nAND GF@b bool@true int@1\n", "", 53, NULL); }
END_TEST

START_TEST(bool_order) {
  run(H "DEFVAR GF@b\nLT GF@b bool@false bool@true\nWRITE GF@b\n", "", 0, "true");
}
END_TEST

/* --------------------------------------------------------- conversion */

START_TEST(conversions) {
  run(H "DEFVAR GF@x\n"
        "INT2FLOAT GF@x int@3\nWRITE GF@x\nWRITE string@|\n"
        "FLOAT2INT GF@x float@-3.9\nWRITE GF@x\nWRITE string@|\n"
        "FLOAT2STR GF@x float@3.14159\nWRITE GF@x\nWRITE string@|\n"
        "INT2STR GF@x int@-42\nWRITE GF@x\nWRITE string@|\n"
        "INT2CHAR GF@x int@65\nWRITE GF@x\nWRITE string@|\n"
        "STRI2INT GF@x string@abc int@1\nWRITE GF@x\n",
      "", 0, "0x1.8p+1|-3|3.14|-42|A|98");
}
END_TEST

START_TEST(int2char_range_is_58) { run(H "DEFVAR GF@x\nINT2CHAR GF@x int@128\n", "", 58, NULL); }
END_TEST

START_TEST(stri2int_range_is_58) {
  run(H "DEFVAR GF@x\nSTRI2INT GF@x string@abc int@3\n", "", 58, NULL);
}
END_TEST

/* ------------------------------------------------------------ strings */

START_TEST(string_escapes) {
  run(H "WRITE string@a\\032b\\010c\\035d\\092e\n", "", 0, "a b\nc#d\\e");
}
END_TEST

START_TEST(hash_ends_the_instruction) { run(H "WRITE string@a#b\n", "", 0, "a"); }
END_TEST

START_TEST(string_instructions) {
  run(H "DEFVAR GF@s\nDEFVAR GF@n\n"
        "CONCAT GF@s string@ab string@cd\nWRITE GF@s\nWRITE string@|\n"
        "STRLEN GF@n GF@s\nWRITE GF@n\nWRITE string@|\n"
        "GETCHAR GF@n GF@s int@2\nWRITE GF@n\nWRITE string@|\n"
        "SETCHAR GF@s int@0 string@X\nWRITE GF@s\n",
      "", 0, "abcd|4|c|Xbcd");
}
END_TEST

START_TEST(getchar_range_is_58) {
  run(H "DEFVAR GF@x\nGETCHAR GF@x string@ab int@2\n", "", 58, NULL);
}
END_TEST

START_TEST(concat_needs_strings) {
  run(H "DEFVAR GF@x\nCONCAT GF@x string@a int@1\n", "", 53, NULL);
}
END_TEST

/* ----------------------------------------------------------------- io */

START_TEST(write_formats) {
  run(H "WRITE int@-5\nWRITE bool@true\nWRITE nil@nil\nWRITE float@0x1p-1\n", "", 0,
      "-5truenil0x1p-1");
}
END_TEST

START_TEST(read_string_keeps_newline_then_nil) {
  run(H "DEFVAR GF@x\nDEFVAR GF@t\nREAD GF@x string\nWRITE GF@x\nREAD GF@x string\n"
        "TYPE GF@t GF@x\nWRITE GF@t\n",
      "ab\n", 0, "ab\nnil");
}
END_TEST

START_TEST(read_int_whole_line) {
  run(H "DEFVAR GF@x\nREAD GF@x int\nWRITE GF@x\nREAD GF@x int\nWRITE GF@x\n"
        "READ GF@x int\nWRITE GF@x\nREAD GF@x int\nWRITE GF@x\n",
      "42\n 5\n5x\n", 0, "42nilnilnil");
}
END_TEST

START_TEST(read_float) {
  run(H "DEFVAR GF@x\nREAD GF@x float\nWRITE GF@x\nREAD GF@x float\nWRITE GF@x\n"
        "READ GF@x float\nWRITE GF@x\n",
      "2.5\nnan\n1e2", 0, "0x1.4p+1nil0x1.9p+6");
}
END_TEST

/* ------------------------------------------------------------- types */

START_TEST(type_instruction) {
  run(H "DEFVAR GF@t\nDEFVAR GF@u\nTYPE GF@t GF@u\nWRITE string@[\nWRITE GF@t\n"
        "WRITE string@]\nTYPE GF@t int@1\nWRITE GF@t\nTYPE GF@t nil@nil\nWRITE GF@t\n",
      "", 0, "[]intnil");
}
END_TEST

/* -------------------------------------------------------------- jumps */

START_TEST(duplicate_label_is_52) { run(H "LABEL a\nLABEL a\n", "", 52, NULL); }
END_TEST

START_TEST(jump_to_missing_label_is_52) { run(H "JUMP nowhere\n", "", 52, NULL); }
END_TEST

// the target is checked even when the condition is false
START_TEST(conditional_jump_target_checked_first) {
  run(H "JUMPIFEQ nowhere int@1 int@2\n", "", 52, NULL);
}
END_TEST

START_TEST(jumpifeq_mixed_types_is_53) {
  run(H "LABEL l\nJUMPIFEQ l int@1 string@a\n", "", 53, NULL);
}
END_TEST

START_TEST(loop_with_jumps) {
  run(H "DEFVAR GF@i\nMOVE GF@i int@0\nLABEL top\nJUMPIFEQ end GF@i int@3\nWRITE GF@i\n"
        "ADD GF@i GF@i int@1\nJUMP top\nLABEL end\n",
      "", 0, "012");
}
END_TEST

START_TEST(stack_jumps) {
  run(H "PUSHS int@1\nPUSHS int@1\nJUMPIFNEQS skip\nWRITE string@eq\nLABEL skip\n", "", 0, "eq");
}
END_TEST

/* --------------------------------------------------------------- exit */

START_TEST(exit_code) { run(H "WRITE string@a\nEXIT int@40\nWRITE string@b\n", "", 40, "a"); }
END_TEST

START_TEST(exit_out_of_range_is_57) { run(H "EXIT int@50\n", "", 57, NULL); }
END_TEST

START_TEST(endless_loop_stops) { run(H "LABEL a\nJUMP a\n", "", IC26_STEP_LIMIT, NULL); }
END_TEST

/* ------------------------------------------------------------- arrays */

START_TEST(arrays) {
  run(H "DEFVAR GF@a\nDEFVAR GF@x\nNEWARRAY GF@a int@2\nARRAYSET GF@a int@1 string@hi\n"
        "ARRAYGET GF@x GF@a int@1\nWRITE GF@x\nARRAYGET GF@x GF@a int@0\n",
      "", 56, "hi");
}
END_TEST

START_TEST(array_size_must_be_positive) {
  run(H "DEFVAR GF@a\nNEWARRAY GF@a int@0\n", "", 57, NULL);
}
END_TEST

int main(void) {
  Suite *s = suite_create("ic26_vm");
  TCase *tc = tcase_create("ic26_vm");
  TTest const *tests[] = {
      header_required, header_comments_and_case, unknown_instruction, wrong_operand_count,
      bad_constants, bad_string_escape, frame_names_case_sensitive, empty_program_ends_with_0,
      defvar_twice_is_52, missing_variable_is_54, uninitialised_read_is_56,
      lf_without_frame_is_55, pushframe_without_createframe_is_55, popframe_empty_is_55,
      frames_push_pop, tf_undefined_after_pushframe, pops_empty_is_56, return_without_call_is_56,
      call_and_return, clears, stack_operand_order, stack_depth_reported, add_mixed_types_is_53,
      idiv_truncates_toward_zero, idiv_by_zero_is_57, div_by_zero_is_57, div_needs_floats,
      float_constant_forms, lt_strings_lexicographic, lt_with_nil_is_53, lt_mixed_types_is_53,
      eq_with_nil_allowed, eq_mixed_types_is_53, and_needs_bools, bool_order, conversions,
      int2char_range_is_58, stri2int_range_is_58, string_escapes, hash_ends_the_instruction,
      string_instructions, getchar_range_is_58, concat_needs_strings, write_formats,
      read_string_keeps_newline_then_nil, read_int_whole_line, read_float, type_instruction,
      duplicate_label_is_52, jump_to_missing_label_is_52, conditional_jump_target_checked_first,
      jumpifeq_mixed_types_is_53, loop_with_jumps, stack_jumps, exit_code,
      exit_out_of_range_is_57, endless_loop_stops, arrays, array_size_must_be_positive,
  };
  for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++) {
    tcase_add_test(tc, tests[i]);
  }
  suite_add_tcase(s, tc);
  SRunner *sr = srunner_create(s);
  srunner_run_all(sr, CK_ENV);
  int failed = srunner_ntests_failed(sr);
  srunner_free(sr);
  return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

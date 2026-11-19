#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ast/ast.h"
#include "codegen.c"
#include "codegen.h"

// Simple test counters
static int tests_total = 0;
static int tests_passed = 0;

// Compare two strings; return 1 on equal, 0 otherwise
static int str_eq(const char *a, const char *b) {
    if (!a || !b) return a == b;
    return strcmp(a, b) == 0;
}

/**
 * @brief Run a single codegen test:
 *  - build AST via builder function
 *  - run codegen into memory buffer
 *  - compare to expected output string
 */
static void run_codegen_test(
    const char *name,
    void (*build_ast)(ast_t *),
    const char *expected_output
) {
    tests_total++;

    // Prepare AST
    ast_t ast;
    ast_init(&ast);
    build_ast(&ast);

    // Use POSIX open_memstream to capture output to a dynamic buffer
    char *buf = NULL;
    size_t size = 0;
    FILE *mem = open_memstream(&buf, &size);
    if (!mem) {
        fprintf(stderr, "[FATAL] open_memstream failed in test %s\n", name);
        ast_destroy(&ast);
        return;
    }

    // Generate code
    int rc = codegen_generate(&ast, mem);
    fflush(mem);
    fclose(mem);

    ast_destroy(&ast);

    int ok = 1;

    if (rc != 0) {
        fprintf(stderr, "[FAIL] %s: codegen returned %d (expected 0)\n", name, rc);
        ok = 0;
    }

    if (!str_eq(buf, expected_output)) {
        fprintf(stderr, "[FAIL] %s: output mismatch.\n", name);
        fprintf(stderr, "----- expected -----\n%s\n", expected_output);
        fprintf(stderr, "----- actual -------\n%s\n", buf ? buf : "(null)");
        ok = 0;
    }

    if (ok) {
        tests_passed++;
        fprintf(stderr, "[OK]   %s\n", name);
    }

    free(buf);
}

/**
 * @brief Summary after all tests.
 */
static void print_summary(void) {
    fprintf(stderr, "\n==== TEST SUMMARY ====\n");
    fprintf(stderr, "Total tests : %d\n", tests_total);
    fprintf(stderr, "Passed      : %d\n", tests_passed);
    fprintf(stderr, "Failed      : %d\n", tests_total - tests_passed);
}

/***********************************************************************
 *                         TEST BUILDERS
 *
 *  Each function build_X constructs an AST_t corresponding to some
 *  source IFJ26 program we want to test.
 ***********************************************************************/

/**
 * Test 1:
 *  Simple program:
 *    import ifj26.*
 *
 *    @main def run(): Unit =
 *      ()
 *
 *  No variables, just main that returns Unit explicitly.
 */
static void build_test1_simple_main(ast_t *ast) {
    // Create function 'run'
    ast_func_t *f = ast_func_new(ast, "run");
    f->is_main = true;
    f->ret_type = VAL_UNIT;     // explicit Unit
    f->receiver = NULL;
    f->param_lists = NULL;

    // Body: single expression statement '()' (Unit literal)
    ast_block_t *body = ast_block_new(ast);
    ast_expr_t *unit_lit = ast_unit_lit(ast);
    ast_stmt_t *stmt = ast_expr_stmt(ast, unit_lit);
    ast_block_append(body, stmt);
    f->body = body;

    ast_add_func(ast, f);
}

/**
 * Test 2:
 *  main with val declaration and assignment:
 *
 *    @main def run(): Unit =
 *      var x: Int = 1
 *      x = x + 1
 */
static void build_test2_decl_assign(ast_t *ast) {
    ast_func_t *f = ast_func_new(ast, "run");
    f->is_main = true;
    f->ret_type = VAL_UNIT;
    f->receiver = NULL;
    f->param_lists = NULL;

    ast_block_t *body = ast_block_new(ast);

    // var x: Int = 1
    ast_expr_t *one = ast_int_lit(ast, 1);
    ast_stmt_t *decl = ast_var_decl(ast, "x", true, VAL_INT, one);
    decl->as.decl.var_id = 0; // simulated symtable id
    ast_block_append(body, decl);

    // x = x + 1
    ast_expr_t *var_x = ast_var(ast, "x");
    var_x->as.var.var_id = 0;

    ast_expr_t *one2 = ast_int_lit(ast, 1);
    ast_expr_t *sum = ast_binary(ast, AST_BIN_ADD, var_x, one2);
    sum->type = VAL_INT;

    ast_stmt_t *assign = ast_assign(ast, "x", sum);
    assign->as.assign.var_id = 0;
    ast_block_append(body, assign);

    f->body = body;
    ast_add_func(ast, f);
}

/**
 * Test 3:
 *  Integer expression and return:
 *
 *    def inc(x: Int): Int =
 *      x + 1
 *
 *    @main def run(): Unit =
 *      val y = inc(5)
 *      print(y)
 */
static void build_test3_func_call(ast_t *ast) {
    // Function: def inc(x: Int): Int = x + 1
    ast_func_t *inc = ast_func_new(ast, "inc");
    inc->is_main = false;
    inc->ret_type = VAL_INT;
    inc->receiver = NULL;

    // One parameter list with one parameter x: Int
    ast_paramlist_t *plist = ast_paramlist_new(ast);
    ast_param_t *px = ast_param_new(ast, "x", VAL_INT);
    px->var_id = 0;
    ast_paramlist_append(plist, px);
    inc->param_lists = plist;

    // Body: x + 1
    ast_block_t *b_inc = ast_block_new(ast);
    ast_expr_t *var_x = ast_var(ast, "x");
    var_x->as.var.var_id = 0;
    ast_expr_t *one = ast_int_lit(ast, 1);
    ast_expr_t *sum = ast_binary(ast, AST_BIN_ADD, var_x, one);
    sum->type = VAL_INT;
    ast_stmt_t *ret_expr = ast_expr_stmt(ast, sum);
    ast_block_append(b_inc, ret_expr);
    inc->body = b_inc;

    ast_add_func(ast, inc);

    // main: def run(): Unit =
    //   val y = inc(5)
    //   print(y)
    ast_func_t *run = ast_func_new(ast, "run");
    run->is_main = true;
    run->ret_type = VAL_UNIT;
    run->receiver = NULL;
    run->param_lists = NULL;

    ast_block_t *b_run = ast_block_new(ast);

    // val y = inc(5)
    // call inc(5)
    ast_arglist_t *args = ast_arglist_new(ast);
    ast_expr_t *lit5 = ast_int_lit(ast, 5);
    ast_expr_list_append(&args->args, lit5);
    ast_expr_t *call_inc = ast_call(ast, "inc", args);
    call_inc->type = VAL_INT;

    ast_stmt_t *decl_y = ast_var_decl(ast, "y", false, VAL_INT, call_inc);
    decl_y->as.decl.var_id = 1;
    ast_block_append(b_run, decl_y);

    // print(y)
    ast_expr_t *var_y = ast_var(ast, "y");
    var_y->as.var.var_id = 1;

    ast_arglist_t *pargs = ast_arglist_new(ast);
    ast_expr_list_append(&pargs->args, var_y);
    ast_expr_t *call_print = ast_call(ast, "print", pargs);
    call_print->type = VAL_UNIT;

    ast_stmt_t *s_print = ast_expr_stmt(ast, call_print);
    ast_block_append(b_run, s_print);

    run->body = b_run;
    ast_add_func(ast, run);
}

/**
 * Test 4:
 *  While loop:
 *
 *    @main def run(): Unit =
 *      var i: Int = 0
 *      while i < 3 do
 *        i = i + 1
 */
static void build_test4_while(ast_t *ast) {
    ast_func_t *run = ast_func_new(ast, "run");
    run->is_main = true;
    run->ret_type = VAL_UNIT;
    run->receiver = NULL;
    run->param_lists = NULL;

    ast_block_t *body = ast_block_new(ast);

    // var i: Int = 0
    ast_expr_t *zero = ast_int_lit(ast, 0);
    ast_stmt_t *decl_i = ast_var_decl(ast, "i", true, VAL_INT, zero);
    decl_i->as.decl.var_id = 0;
    ast_block_append(body, decl_i);

    // while i < 3 do i = i + 1
    ast_expr_t *var_i1 = ast_var(ast, "i");
    var_i1->as.var.var_id = 0;
    ast_expr_t *three = ast_int_lit(ast, 3);
    ast_expr_t *cond = ast_binary(ast, AST_BIN_LT, var_i1, three);
    cond->type = VAL_BOOLEAN;

    ast_block_t *wbody = ast_block_new(ast);
    ast_expr_t *var_i2 = ast_var(ast, "i");
    var_i2->as.var.var_id = 0;
    ast_expr_t *one = ast_int_lit(ast, 1);
    ast_expr_t *sum = ast_binary(ast, AST_BIN_ADD, var_i2, one);
    sum->type = VAL_INT;
    ast_stmt_t *assign_i = ast_assign(ast, "i", sum);
    assign_i->as.assign.var_id = 0;
    ast_block_append(wbody, assign_i);

    ast_stmt_t *w = ast_while(ast, cond, wbody);
    ast_block_append(body, w);

    run->body = body;
    ast_add_func(ast, run);
}

/**
 * @brief Main test driver.
 */
int main(void) {
    // NOTE: expected outputs sú ilustračné skeletónové – budeš ich musieť
    // upraviť podľa skutočného IFJcode26, ktoré tvoj codegen generuje.
    // Prvým krokom TDD môže byť, že spustíš testy s empty expected=""
    // a pozrieš si "actual" v logu, potom ho skopíruješ ako expected.

    const char *exp1 =
        ".IFJcode26\n"
        "DEFVAR GF@$t1\n"
        "DEFVAR GF@$t2\n"
        "DEFVAR GF@$t3\n"
        "DEFVAR GF@$t4\n"
        "DEFVAR GF@$t5\n"
        "DEFVAR GF@$t6\n"
        "DEFVAR GF@$discard\n"
        "CALL $f_run\n"
        "POPS GF@$discard\n"
        "EXIT int@0\n"
        "LABEL $f_run\n"
        "CREATEFRAME\n"
        "PUSHFRAME\n"
        // no locals
        "PUSHS nil@nil\n"  // body: () then Unit-return
        "POPS GF@$discard\n"
        "PUSHS nil@nil\n"
        "POPFRAME\n"
        "RETURN\n";

    const char *exp2 = ""; // TODO: vyplň po prvom spustení
    const char *exp3 = ""; // TODO
    const char *exp4 = ""; // TODO

    run_codegen_test("simple_main", build_test1_simple_main, exp1);
    run_codegen_test("decl_assign", build_test2_decl_assign, exp2);
    run_codegen_test("func_call",    build_test3_func_call,  exp3);
    run_codegen_test("while_loop",   build_test4_while,      exp4);

    print_summary();
    return (tests_total == tests_passed) ? 0 : 1;
}

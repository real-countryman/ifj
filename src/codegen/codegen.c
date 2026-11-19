/** Author: Marek Ivan
 * @file codegen.c
 * @brief Code generator implementation for IFJcode26
 *
 * Calling convention used throughout this file:
 *  - Arguments are pushed onto the DATA STACK, left-to-right.
 *  - The CALLED function creates and pushes its own local frame.
 *  - The result of a function is left on the DATA STACK.
 *  - Unit is represented as nil@nil.
 */

#include "codegen.h"
#include "ast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Output stream all instructions are written to.
static FILE *out = NULL;
// Global counter used to generate unique label suffixes (prevents label clashes).
static int label_counter = 0;
// Currently generated function; needed to know its return type during RETURN.
static ast_func_t *current_func = NULL;

// Forward declarations (functions call each other mutually/recursively).
static void codegen_stmt(ast_stmt_t *stmt);
static void codegen_expr(ast_expr_t *expr);
static void codegen_block(ast_block_t *block, bool keep_last_value);
static void emit_defvars_block(ast_block_t *block);
static void defvars_expr(ast_expr_t *e);

/**
 * @brief Writes a string literal using IFJcode26 escaping rules.
 *        Characters with code <= 32, '#' (35) and '\' (92) must be written
 *        as the escape sequence \xyz (decimal, exactly 3 digits).
 */
static void print_escaped_string(const char *str) {
    if (!str) return;
    for (int i = 0; str[i] != '\0'; i++) {
        unsigned char c = (unsigned char)str[i];
        // These characters are not allowed raw in an IFJcode26 string literal.
        if (c <= 32 || c == 35 || c == 92) {
            fprintf(out, "\\%03d", c);
        } else {
            fputc(c, out);
        }
    }
}

/**
 * @brief Converts the value on top of the data stack into its string form,
 *        following IFJ26 toStr semantics, based on the static type.
 *        Used by toStr(), the .toString member, and string interpolation.
 */
static void emit_tostr_by_type(val_type_t type) {
    switch (type) {
        case VAL_INT:
            // Integer -> decimal string.
            fprintf(out, "INT2STRS\n");
            break;
        case VAL_DOUBLE:
            // Double -> string formatted as %.2f (per IFJ26 toStr).
            fprintf(out, "FLOAT2STRS\n");
            break;
        case VAL_STRING:
            // Already a string: nothing to convert.
            break;
        case VAL_BOOLEAN: {
            // Produce the literal "true" or "false" depending on the value.
            int id = label_counter++;
            fprintf(out, "PUSHS bool@true\n");
            fprintf(out, "JUMPIFEQS $tostr_true_%d\n", id); // value == true ?
            fprintf(out, "PUSHS string@false\n");
            fprintf(out, "JUMP $tostr_end_%d\n", id);
            fprintf(out, "LABEL $tostr_true_%d\n", id);
            fprintf(out, "PUSHS string@true\n");
            fprintf(out, "LABEL $tostr_end_%d\n", id);
            break;
        }
        case VAL_UNIT:
        default:
            // Unit prints as "()". Discard the (nil) value and push the literal.
            fprintf(out, "POPS GF@$discard\n");
            fprintf(out, "PUSHS string@()\n");
            break;
    }
}

/**
 * @brief Recursively walks an expression and emits DEFVAR for any variable
 *        declared inside it (declarations can be nested in if-expression blocks).
 *        IFJcode26 requires every variable to be defined before first use,
 *        so all DEFVARs are emitted up-front at function start.
 */
static void defvars_expr(ast_expr_t *e) {
    if (!e) return;
    switch (e->kind) {
        case AST_EXPR_UNARY:
            // Descend into the single operand.
            defvars_expr(e->as.unary.operand);
            break;
        case AST_EXPR_BINARY:
            // Descend into both sides.
            defvars_expr(e->as.binary.lhs);
            defvars_expr(e->as.binary.rhs);
            break;
        case AST_EXPR_IF:
            // An if-expression can contain whole blocks with declarations.
            defvars_expr(e->as.if_expr.cond);
            emit_defvars_block(e->as.if_expr.then_blk);
            emit_defvars_block(e->as.if_expr.else_blk);
            break;
        case AST_EXPR_CALL: {
            // Descend into every argument of every argument list.
            ast_arglist_t *al = e->as.call.arglists;
            while (al) {
                ast_expr_t *arg = al->args.first;
                while (arg) {
                    defvars_expr(arg);
                    arg = arg->next;
                }
                al = al->next;
            }
            break;
        }
        case AST_EXPR_MEMBER:
            // Descend into the receiver and any member-call arguments.
            defvars_expr(e->as.member.receiver);
            if (e->as.member.arglists) {
                ast_arglist_t *al = e->as.member.arglists;
                while (al) {
                    ast_expr_t *arg = al->args.first;
                    while (arg) {
                        defvars_expr(arg);
                        arg = arg->next;
                    }
                    al = al->next;
                }
            }
            break;
        default:
            // Literals and simple variable references own no nested declarations.
            break;
    }
}

/**
 * @brief Emits DEFVAR for each parameter in a single parameter list.
 */
static void emit_defvars_param(ast_param_t *param) {
    while (param != NULL) {
        if (param->var_id != -1) {
            fprintf(out, "DEFVAR LF@v%d\n", param->var_id);
        }
        param = param->next;
    }
}

/**
 * @brief Emits DEFVAR for all parameters across all parameter lists
 *        (PARAMLISTS: a function may have several (a)(b)(c) lists).
 */
static void emit_defvars_paramlists(ast_paramlist_t *list) {
    while (list != NULL) {
        emit_defvars_param(list->first);
        list = list->next;
    }
}

/**
 * @brief Emits DEFVAR for every local variable introduced by a statement
 *        (and recurses into nested blocks / expressions).
 */
static void emit_defvars_stmt(ast_stmt_t *stmt) {
    if (stmt == NULL) return;
    switch (stmt->kind) {
        case AST_STMT_DECL:
            // The declared variable itself, plus any vars inside its initializer.
            if (stmt->as.decl.var_id != -1) {
                fprintf(out, "DEFVAR LF@v%d\n", stmt->as.decl.var_id);
            }
            defvars_expr(stmt->as.decl.init);
            break;
        case AST_STMT_ASSIGN:
            // The target already exists; only scan the assigned expression.
            defvars_expr(stmt->as.assign.value);
            break;
        case AST_STMT_EXPR:
            // Scan the expression (may contain if-expr blocks with decls).
            defvars_expr(stmt->as.expr);
            break;
        case AST_STMT_WHILE:
            // Condition expression + loop body block.
            defvars_expr(stmt->as.while_loop.cond);
            emit_defvars_block(stmt->as.while_loop.body);
            break;
        case AST_STMT_FOR:
            // The loop control variable, plus from/to/step and guards and body.
            if (stmt->as.for_loop.var_id != -1) {
                fprintf(out, "DEFVAR LF@v%d\n", stmt->as.for_loop.var_id);
                // Loop-private limit and step. Not GF temps: the body (print,
                // builtins, nested loops, calls) reuses those and would clobber them.
                fprintf(out, "DEFVAR LF@$for_to_%d\n", stmt->as.for_loop.var_id);
                fprintf(out, "DEFVAR LF@$for_step_%d\n", stmt->as.for_loop.var_id);
            }
            defvars_expr(stmt->as.for_loop.from);
            defvars_expr(stmt->as.for_loop.to);
            if (stmt->as.for_loop.step) defvars_expr(stmt->as.for_loop.step);
            {
                // Each guard is an expression that may itself contain declarations.
                ast_expr_t *g = stmt->as.for_loop.guards.first;
                while (g) {
                    defvars_expr(g);
                    g = g->next;
                }
            }
            emit_defvars_block(stmt->as.for_loop.body);
            break;
        case AST_STMT_RETURN:
            // Scan the returned expression.
            defvars_expr(stmt->as.expr);
            break;
        default:
            break;
    }
}

/**
 * @brief Emits DEFVAR for all variables in a block by scanning every statement.
 */
static void emit_defvars_block(ast_block_t *block) {
    if (block == NULL) return;
    ast_stmt_t *s = block->first;
    while (s != NULL) {
        emit_defvars_stmt(s);
        s = s->next;
    }
}

/**
 * @brief Pops function arguments from the data stack into the local variables.
 *        Arguments were pushed left-to-right, so the last parameter is on top
 *        and must be popped first => iterate the collected ids in reverse.
 *        Handles the EXTKW receiver (if any) as the first parameter.
 */
static void emit_pop_params(ast_func_t *f) {
    // First count how many ids we need (receiver + all params in all lists).
    int count = 0;
    if (f->receiver) count++;
    for (ast_paramlist_t *l = f->param_lists; l != NULL; l = l->next)
        for (ast_param_t *p = l->first; p != NULL; p = p->next)
            count++;

    if (count == 0) return; // Function with no parameters: nothing to pop.

    // Dynamic buffer instead of a fixed-size array (no artificial limit).
    int *ids = (int *)malloc(sizeof(int) * (size_t)count);
    if (!ids) {
        return; // Allocation failed; cannot do anything meaningful here.
    }

    // Collect ids in source order (receiver first, then each list in order).
    int n = 0;
    if (f->receiver) {
        ids[n++] = f->receiver->var_id;
    }
    for (ast_paramlist_t *l = f->param_lists; l != NULL; l = l->next) {
        for (ast_param_t *p = l->first; p != NULL; p = p->next) {
            ids[n++] = p->var_id;
        }
    }

    // Pop in reverse order so each argument lands in the right parameter.
    while (n > 0) {
        n--;
        fprintf(out, "POPS LF@v%d\n", ids[n]);
    }

    free(ids);
}

/**
 * @brief Top-level entry point. Emits the program header, the startup call to
 *        main, the terminating EXIT, and then the body of every function.
 * @return 0 on success, 99 on invalid arguments (internal error).
 */
int codegen_generate(ast_t *ast, FILE *output) {
    if (!ast || !output) return 99;
    out = output;

    // Mandatory IFJcode26 header line.
    fprintf(out, ".IFJcode26\n");
    // Global scratch variables reused by many instructions (temps + discard sink).
    fprintf(out, "DEFVAR GF@$t1\n");
    fprintf(out, "DEFVAR GF@$t2\n");
    fprintf(out, "DEFVAR GF@$t3\n");
    fprintf(out, "DEFVAR GF@$t4\n");
    fprintf(out, "DEFVAR GF@$t5\n");
    fprintf(out, "DEFVAR GF@$t6\n");
    fprintf(out, "DEFVAR GF@$discard\n");

    // Locate the @main function (program entry point).
    ast_func_t *main_func = NULL;
    ast_func_t *func = ast->first_func;
    while (func != NULL) {
        if (func->is_main) {
            main_func = func;
            break;
        }
        func = func->next;
    }

    // Start the program by calling main. main takes no args and returns Unit,
    // so its (nil) result is discarded. The callee builds its own frame.
    if (main_func != NULL) {
        fprintf(out, "CALL $f_%s\n", main_func->name);
        fprintf(out, "POPS GF@$discard\n");
    }
    // Terminate interpretation with success code before any function bodies.
    fprintf(out, "EXIT int@0\n");

    // Emit the body of every function (order from source is preserved).
    func = ast->first_func;
    while (func != NULL) {
        current_func = func; // Needed inside RETURN handling.
        fprintf(out, "LABEL $f_%s\n", func->name);

        // Each function owns its local frame (enables recursion).
        fprintf(out, "CREATEFRAME\n");
        fprintf(out, "PUSHFRAME\n");

        // Define all locals first (required before any use in IFJcode26).
        if (func->receiver) {
            // EXTKW receiver is a local like any other parameter.
            if (func->receiver->var_id != -1) {
                fprintf(out, "DEFVAR LF@v%d\n", func->receiver->var_id);
            }
        }
        emit_defvars_paramlists(func->param_lists);
        emit_defvars_block(func->body);

        // Move the pushed arguments from the data stack into local variables.
        emit_pop_params(func);

        // Generate the body; its final value is left on the data stack.
        if (func->body != NULL) {
            codegen_block(func->body, true);
        } else {
            // Empty body: produce a Unit result.
            fprintf(out, "PUSHS nil@nil\n");
        }

        // A function declared to return Unit always yields () regardless of body.
        if (func->ret_type == VAL_UNIT) {
            fprintf(out, "POPS GF@$discard\n");
            fprintf(out, "PUSHS nil@nil\n");
        }

        // Tear down the frame and return to the caller.
        fprintf(out, "POPFRAME\n");
        fprintf(out, "RETURN\n");

        func = func->next;
    }

    current_func = NULL;
    return 0;
}

/**
 * @brief Emits the statements of a block in order.
 * @param keep_last_value If true, the value of the LAST statement is left on
 *        the data stack (used for function bodies and if-expression branches).
 *        Otherwise every statement's value is discarded.
 */
static void codegen_block(ast_block_t *block, bool keep_last_value) {
    if (block == NULL) return;

    ast_stmt_t *stmt = block->first;
    while (stmt != NULL) {
        bool is_last = (stmt->next == NULL);
        if (is_last && keep_last_value) {
            if (stmt->kind == AST_STMT_EXPR) {
                // The expression's value IS the block's value: keep it on stack.
                codegen_expr(stmt->as.expr);
            } else if (stmt->kind == AST_STMT_RETURN) {
                // RETURN already emits POPFRAME/RETURN and leaves its value.
                codegen_stmt(stmt);
            } else {
                // Block ending in decl/assign/while/for has value () (Unit).
                codegen_stmt(stmt);
                fprintf(out, "PUSHS nil@nil\n");
            }
        } else {
            // Not the kept value: emit normally (value discarded if produced).
            codegen_stmt(stmt);
        }
        stmt = stmt->next;
    }
}

/**
 * @brief Emits code for a single statement.
 */
static void codegen_stmt(ast_stmt_t *stmt) {
    if (stmt == NULL) return;

    switch (stmt->kind) {
        case AST_STMT_DECL: {
            // val/var x = init : evaluate init, store into the variable.
            if (stmt->as.decl.init != NULL) {
                codegen_expr(stmt->as.decl.init);
                if (stmt->as.decl.var_id != -1) {
                    fprintf(out, "POPS LF@v%d\n", stmt->as.decl.var_id);
                } else {
                    // No slot (shouldn't normally happen): drop the value.
                    fprintf(out, "POPS GF@$discard\n");
                }
            }
            break;
        }

        case AST_STMT_ASSIGN: {
            // x = value : evaluate value, store into the existing variable.
            codegen_expr(stmt->as.assign.value);
            if (stmt->as.assign.var_id != -1) {
                fprintf(out, "POPS LF@v%d\n", stmt->as.assign.var_id);
            } else {
                fprintf(out, "POPS GF@$discard\n");
            }
            break;
        }

        case AST_STMT_RETURN: {
            // Evaluate the returned value (or push Unit for a bare return).
            if (stmt->as.expr != NULL) {
                codegen_expr(stmt->as.expr);
            } else {
                fprintf(out, "PUSHS nil@nil\n");
            }
            // Unit-returning function always returns (); discard real value.
            if (current_func && current_func->ret_type == VAL_UNIT) {
                fprintf(out, "POPS GF@$discard\n");
                fprintf(out, "PUSHS nil@nil\n");
            }
            // Leave frame and return; result stays on the data stack.
            fprintf(out, "POPFRAME\n");
            fprintf(out, "RETURN\n");
            break;
        }

        case AST_STMT_EXPR: {
            // Standalone expression statement: evaluate and throw away result.
            codegen_expr(stmt->as.expr);
            fprintf(out, "POPS GF@$discard\n");
            break;
        }

        case AST_STMT_WHILE: {
            // Standard pre-tested loop.
            int id = label_counter++;
            fprintf(out, "LABEL $while_start_%d\n", id);

            // Evaluate condition; if it is false, jump past the body.
            codegen_expr(stmt->as.while_loop.cond);
            fprintf(out, "PUSHS bool@false\n");
            fprintf(out, "JUMPIFEQS $while_end_%d\n", id);

            // Body value is not kept.
            codegen_block(stmt->as.while_loop.body, false);

            // Loop back and the exit label.
            fprintf(out, "JUMP $while_start_%d\n", id);
            fprintf(out, "LABEL $while_end_%d\n", id);
            break;
        }

        case AST_STMT_FOR: {
            // for i <- from (to|until) to [by step] [guards] : loop.
            // Evaluate bounds/step once, before the loop, into loop-private
            // locals (DEFVARed up-front, see emit_defvars_stmt).
            int vid = stmt->as.for_loop.var_id;

            // The control variable starts at 'from'. Popping straight into it
            // also keeps 'from' safe while 'to'/'step' are evaluated (calls).
            codegen_expr(stmt->as.for_loop.from);
            fprintf(out, "POPS LF@v%d\n", vid);

            codegen_expr(stmt->as.for_loop.to);
            fprintf(out, "POPS LF@$for_to_%d\n", vid); // limit

            if (stmt->as.for_loop.step != NULL) {
                codegen_expr(stmt->as.for_loop.step);
                fprintf(out, "POPS LF@$for_step_%d\n", vid); // step
            } else {
                fprintf(out, "MOVE LF@$for_step_%d int@1\n", vid); // default step = 1
            }

            // A zero step is illegal: terminate with runtime error 40.
            int step_check_id = label_counter++;
            fprintf(out, "JUMPIFNEQ $step_ok_%d LF@$for_step_%d int@0\n", step_check_id, vid);
            fprintf(out, "EXIT int@40\n");
            fprintf(out, "LABEL $step_ok_%d\n", step_check_id);

            // Pre-allocate all labels used by this loop.
            int start_label = label_counter++;
            int next_label = label_counter++;
            int end_label = label_counter++;
            int check_pos = label_counter++;
            int check_loop_body = label_counter++;

            fprintf(out, "LABEL $for_start_%d\n", start_label);

            // Branch on the sign of the step (different termination condition).
            fprintf(out, "PUSHS LF@$for_step_%d\n", vid);
            fprintf(out, "PUSHS int@0\n");
            fprintf(out, "GTS\n");                 // step > 0 ?
            fprintf(out, "PUSHS bool@true\n");
            fprintf(out, "JUMPIFEQS $for_pos_step_%d\n", check_pos);

            // --- Negative step: stop once we go past the lower limit. ---
            fprintf(out, "PUSHS LF@v%d\n", vid);
            fprintf(out, "PUSHS LF@$for_to_%d\n", vid);
            if (stmt->as.for_loop.inclusive) {
                fprintf(out, "LTS\n"); // 'to': break when var < limit
            } else {
                fprintf(out, "GTS\n");
                fprintf(out, "NOTS\n"); // 'until': break when var <= limit
            }
            fprintf(out, "PUSHS bool@true\n");
            fprintf(out, "JUMPIFEQS $for_end_%d\n", end_label);
            fprintf(out, "JUMP $for_body_%d\n", check_loop_body);

            fprintf(out, "LABEL $for_pos_step_%d\n", check_pos);
            // --- Positive step: stop once we go past the upper limit. ---
            fprintf(out, "PUSHS LF@v%d\n", vid);
            fprintf(out, "PUSHS LF@$for_to_%d\n", vid);
            if (stmt->as.for_loop.inclusive) {
                fprintf(out, "GTS\n"); // 'to': break when var > limit
            } else {
                fprintf(out, "LTS\n");
                fprintf(out, "NOTS\n"); // 'until': break when var >= limit
            }
            fprintf(out, "PUSHS bool@true\n");
            fprintf(out, "JUMPIFEQS $for_end_%d\n", end_label);

            fprintf(out, "LABEL $for_body_%d\n", check_loop_body);

            // Guards: evaluate each; if any is false, skip body (go to increment).
            ast_expr_t *guard = stmt->as.for_loop.guards.first;
            while (guard != NULL) {
                codegen_expr(guard);
                fprintf(out, "PUSHS bool@false\n");
                fprintf(out, "JUMPIFEQS $for_next_%d\n", next_label);
                guard = guard->next;
            }

            // Loop body (value not kept).
            codegen_block(stmt->as.for_loop.body, false);

            // Increment point: var += step, then re-test.
            fprintf(out, "LABEL $for_next_%d\n", next_label);
            fprintf(out, "PUSHS LF@v%d\n", vid);
            fprintf(out, "PUSHS LF@$for_step_%d\n", vid);
            fprintf(out, "ADDS\n");
            fprintf(out, "POPS LF@v%d\n", vid);

            fprintf(out, "JUMP $for_start_%d\n", start_label);
            fprintf(out, "LABEL $for_end_%d\n", end_label);
            break;
        }

        default:
            break;
    }
}

/**
 * @brief Generates code for built-in IFJ26 functions.
 * @return true if the name matched a built-in (code emitted, result on stack),
 *         false if it is a user-defined function.
 */
static bool codegen_builtin(ast_expr_t *expr) {
    const char *fname = expr->as.call.name;
    ast_arglist_t *al = expr->as.call.arglists;
    // Convenience pointers to the first three arguments (NULL if absent).
    ast_expr_t *a0 = (al && al->args.first) ? al->args.first : NULL;
    ast_expr_t *a1 = (a0) ? a0->next : NULL;
    ast_expr_t *a2 = (a1) ? a1->next : NULL;

    // --- print(value): Unit : print one value, "()" for Unit. ---
    if (strcmp(fname, "print") == 0) {
        for (ast_arglist_t *l = al; l != NULL; l = l->next) {
            for (ast_expr_t *arg = l->args.first; arg != NULL; arg = arg->next) {
                codegen_expr(arg);
                fprintf(out, "POPS GF@$t1\n");
                int id = label_counter++;
                // Unit is stored as nil@nil; detect it via its type string.
                fprintf(out, "TYPE GF@$t2 GF@$t1\n");
                fprintf(out, "JUMPIFEQ $print_nil_%d GF@$t2 string@nil\n", id);
                fprintf(out, "WRITE GF@$t1\n");           // normal value
                fprintf(out, "JUMP $print_end_%d\n", id);
                fprintf(out, "LABEL $print_nil_%d\n", id);
                fprintf(out, "WRITE string@()\n");        // Unit -> "()"
                fprintf(out, "LABEL $print_end_%d\n", id);
            }
        }
        // print returns Unit.
        fprintf(out, "PUSHS nil@nil\n");
        return true;
    }

    // --- readInt(): Int : read a line as int, 0 on error/EOF. ---
    if (strcmp(fname, "readInt") == 0) {
        int id = label_counter++;
        fprintf(out, "READ GF@$t1 int\n");
        fprintf(out, "TYPE GF@$t2 GF@$t1\n");
        // READ yields nil on bad input/EOF; map that to 0.
        fprintf(out, "JUMPIFEQ $read_nil_%d GF@$t2 string@nil\n", id);
        fprintf(out, "PUSHS GF@$t1\n");
        fprintf(out, "JUMP $read_end_%d\n", id);
        fprintf(out, "LABEL $read_nil_%d\n", id);
        fprintf(out, "PUSHS int@0\n");
        fprintf(out, "LABEL $read_end_%d\n", id);
        return true;
    }

    // --- readDouble(): Double : like readInt but float, 0.0 on error. ---
    if (strcmp(fname, "readDouble") == 0) {
        int id = label_counter++;
        fprintf(out, "READ GF@$t1 float\n");
        fprintf(out, "TYPE GF@$t2 GF@$t1\n");
        fprintf(out, "JUMPIFEQ $read_nil_%d GF@$t2 string@nil\n", id);
        fprintf(out, "PUSHS GF@$t1\n");
        fprintf(out, "JUMP $read_end_%d\n", id);
        fprintf(out, "LABEL $read_nil_%d\n", id);
        fprintf(out, "PUSHS float@0x0p+0\n");
        fprintf(out, "LABEL $read_end_%d\n", id);
        return true;
    }

    // --- readLine(): String : read a line, empty string on EOF. ---
    if (strcmp(fname, "readLine") == 0) {
        int id = label_counter++;
        fprintf(out, "READ GF@$t1 string\n");
        fprintf(out, "TYPE GF@$t2 GF@$t1\n");
        fprintf(out, "JUMPIFEQ $read_nil_%d GF@$t2 string@nil\n", id);
        fprintf(out, "PUSHS GF@$t1\n");
        fprintf(out, "JUMP $read_end_%d\n", id);
        fprintf(out, "LABEL $read_nil_%d\n", id);
        fprintf(out, "PUSHS string@\n"); // empty string
        fprintf(out, "LABEL $read_end_%d\n", id);
        return true;
    }

    // --- readBoolean(): Boolean (BOOLTHEN) : false on error/EOF. ---
    if (strcmp(fname, "readBoolean") == 0) {
        int id = label_counter++;
        fprintf(out, "READ GF@$t1 bool\n");
        fprintf(out, "TYPE GF@$t2 GF@$t1\n");
        fprintf(out, "JUMPIFEQ $read_nil_%d GF@$t2 string@nil\n", id);
        fprintf(out, "PUSHS GF@$t1\n");
        fprintf(out, "JUMP $read_end_%d\n", id);
        fprintf(out, "LABEL $read_nil_%d\n", id);
        fprintf(out, "PUSHS bool@false\n");
        fprintf(out, "LABEL $read_end_%d\n", id);
        return true;
    }

    // --- toStr(value: Any): String : convert by static type. ---
    if (strcmp(fname, "toStr") == 0) {
        if (a0) {
            codegen_expr(a0);
            emit_tostr_by_type(a0->type);
        } else {
            fprintf(out, "PUSHS string@\n");
        }
        return true;
    }

    // --- toInt(value: Double): Int : truncate towards zero. ---
    if (strcmp(fname, "toInt") == 0) {
        if (a0) {
            codegen_expr(a0);
            fprintf(out, "FLOAT2INTS\n");
        } else {
            fprintf(out, "PUSHS int@0\n");
        }
        return true;
    }

    // --- strLength(value: String): Int : number of characters. ---
    if (strcmp(fname, "strLength") == 0) {
        if (a0) {
            codegen_expr(a0);
            // No stacked STRLEN exists; use the 3-address form via a temp.
            fprintf(out, "POPS GF@$t1\n");
            fprintf(out, "STRLEN GF@$t1 GF@$t1\n");
            fprintf(out, "PUSHS GF@$t1\n");
        } else {
            fprintf(out, "PUSHS int@0\n");
        }
        return true;
    }

    // --- chr(code: Int): String : one-char string from ASCII code. ---
    if (strcmp(fname, "chr") == 0) {
        if (a0) {
            codegen_expr(a0);
            // INT2CHARS also enforces the valid 0..127 range at runtime.
            fprintf(out, "INT2CHARS\n");
        } else {
            fprintf(out, "PUSHS string@\n");
        }
        return true;
    }

    // --- ord(value: String, index: Int): Int : ASCII code or -1. ---
    if (strcmp(fname, "ord") == 0) {
        int id = label_counter++;
        if (a0 && a1) {
            codegen_expr(a0);
            fprintf(out, "POPS GF@$t1\n");        // t1 = string
            codegen_expr(a1);
            fprintf(out, "POPS GF@$t2\n");        // t2 = index
            fprintf(out, "STRLEN GF@$t3 GF@$t1\n"); // t3 = length
            // index < 0  -> -1
            fprintf(out, "LT GF@$t4 GF@$t2 int@0\n");
            fprintf(out, "JUMPIFEQ $ord_bad_%d GF@$t4 bool@true\n", id);
            // index >= length (i.e. NOT index < length) -> -1
            fprintf(out, "LT GF@$t4 GF@$t2 GF@$t3\n");
            fprintf(out, "JUMPIFEQ $ord_bad_%d GF@$t4 bool@false\n", id);
            // Valid index: fetch ASCII code.
            fprintf(out, "STRI2INT GF@$t1 GF@$t1 GF@$t2\n");
            fprintf(out, "PUSHS GF@$t1\n");
            fprintf(out, "JUMP $ord_end_%d\n", id);
            fprintf(out, "LABEL $ord_bad_%d\n", id);
            fprintf(out, "PUSHS int@-1\n");
            fprintf(out, "LABEL $ord_end_%d\n", id);
        } else {
            fprintf(out, "PUSHS int@-1\n");
        }
        return true;
    }

    // --- subStr(value, start, end): String : substring [start, end) or err 40. ---
    if (strcmp(fname, "subStr") == 0) {
        int id = label_counter++;
        if (a0 && a1 && a2) {
            codegen_expr(a0);
            fprintf(out, "POPS GF@$t1\n");         // t1 = value
            codegen_expr(a1);
            fprintf(out, "POPS GF@$t2\n");         // t2 = start / running index
            codegen_expr(a2);
            fprintf(out, "POPS GF@$t3\n");         // t3 = end
            fprintf(out, "STRLEN GF@$t4 GF@$t1\n"); // t4 = length

            // Validate all the error conditions from the spec -> EXIT 40.
            fprintf(out, "LT GF@$t5 GF@$t2 int@0\n");           // start < 0
            fprintf(out, "JUMPIFEQ $substr_err_%d GF@$t5 bool@true\n", id);
            fprintf(out, "LT GF@$t5 GF@$t3 int@0\n");           // end < 0
            fprintf(out, "JUMPIFEQ $substr_err_%d GF@$t5 bool@true\n", id);
            fprintf(out, "GT GF@$t5 GF@$t2 GF@$t3\n");          // start > end
            fprintf(out, "JUMPIFEQ $substr_err_%d GF@$t5 bool@true\n", id);
            fprintf(out, "LT GF@$t5 GF@$t2 GF@$t4\n");          // start >= len
            fprintf(out, "JUMPIFEQ $substr_err_%d GF@$t5 bool@false\n", id);
            fprintf(out, "GT GF@$t5 GF@$t3 GF@$t4\n");          // end > len
            fprintf(out, "JUMPIFEQ $substr_err_%d GF@$t5 bool@true\n", id);

            // Build the substring char by char: t6 accumulates, t2 iterates.
            fprintf(out, "MOVE GF@$t6 string@\n");
            fprintf(out, "LABEL $substr_loop_%d\n", id);
            fprintf(out, "LT GF@$t5 GF@$t2 GF@$t3\n");           // while index < end
            fprintf(out, "JUMPIFEQ $substr_done_%d GF@$t5 bool@false\n", id);
            fprintf(out, "GETCHAR GF@$t5 GF@$t1 GF@$t2\n");      // ch = value[index]
            fprintf(out, "CONCAT GF@$t6 GF@$t6 GF@$t5\n");       // append
            fprintf(out, "ADD GF@$t2 GF@$t2 int@1\n");           // index++
            fprintf(out, "JUMP $substr_loop_%d\n", id);
            fprintf(out, "LABEL $substr_done_%d\n", id);
            fprintf(out, "PUSHS GF@$t6\n");
            fprintf(out, "JUMP $substr_end_%d\n", id);

            // Any range violation lands here.
            fprintf(out, "LABEL $substr_err_%d\n", id);
            fprintf(out, "EXIT int@40\n");
            fprintf(out, "LABEL $substr_end_%d\n", id);
        } else {
            fprintf(out, "PUSHS string@\n");
        }
        return true;
    }

    return false; // Not a built-in: caller handles it as a user function.
}

/**
 * @brief Emits code for an expression. The computed value is pushed on the
 *        data stack (so parents can consume it).
 */
static void codegen_expr(ast_expr_t *expr) {
    if (expr == NULL) return;

    switch (expr->kind) {
        case AST_EXPR_INT:
            // Integer literal.
            fprintf(out, "PUSHS int@%d\n", expr->as.int_val);
            break;
        case AST_EXPR_DOUBLE:
            // Double literal printed in C hex-float (%a) form, as required.
            fprintf(out, "PUSHS float@%a\n", expr->as.double_val);
            break;
        case AST_EXPR_STRING:
            // String literal with proper IFJcode26 escaping.
            fprintf(out, "PUSHS string@");
            print_escaped_string(expr->as.str_val);
            fprintf(out, "\n");
            break;
        case AST_EXPR_BOOL:
            // Boolean literal (BOOLTHEN).
            fprintf(out, "PUSHS bool@%s\n", expr->as.bool_val ? "true" : "false");
            break;
        case AST_EXPR_UNIT:
            // Unit value is modelled as nil.
            fprintf(out, "PUSHS nil@nil\n");
            break;
        case AST_EXPR_VAR:
            // Push the current value of a local variable.
            if (expr->as.var.var_id != -1) {
                fprintf(out, "PUSHS LF@v%d\n", expr->as.var.var_id);
            }
            break;

        case AST_EXPR_UNARY:
            if (expr->as.unary.op == AST_UN_NEG) {
                // Negation via 0 - operand; zero type must match the operand.
                if (expr->type == VAL_DOUBLE) {
                    fprintf(out, "PUSHS float@0x0p+0\n");
                } else {
                    fprintf(out, "PUSHS int@0\n");
                }
                codegen_expr(expr->as.unary.operand);
                fprintf(out, "SUBS\n");
            } else if (expr->as.unary.op == AST_UN_NOT) {
                // Logical negation (BOOLTHEN).
                codegen_expr(expr->as.unary.operand);
                fprintf(out, "NOTS\n");
            } else {
                // Unary plus: no effect, just evaluate the operand.
                codegen_expr(expr->as.unary.operand);
            }
            break;

        case AST_EXPR_BINARY:
            // && with short-circuit: if lhs is false, skip rhs and yield false.
            if (expr->as.binary.op == AST_BIN_AND) {
                int id = label_counter++;
                codegen_expr(expr->as.binary.lhs);
                fprintf(out, "PUSHS bool@false\n");
                fprintf(out, "JUMPIFEQS $and_false_%d\n", id);
                codegen_expr(expr->as.binary.rhs); // lhs true -> result is rhs
                fprintf(out, "JUMP $and_end_%d\n", id);
                fprintf(out, "LABEL $and_false_%d\n", id);
                fprintf(out, "PUSHS bool@false\n");
                fprintf(out, "LABEL $and_end_%d\n", id);
                break;
            }
            // || with short-circuit: if lhs is true, skip rhs and yield true.
            if (expr->as.binary.op == AST_BIN_OR) {
                int id = label_counter++;
                codegen_expr(expr->as.binary.lhs);
                fprintf(out, "PUSHS bool@true\n");
                fprintf(out, "JUMPIFEQS $or_true_%d\n", id);
                codegen_expr(expr->as.binary.rhs); // lhs false -> result is rhs
                fprintf(out, "JUMP $or_end_%d\n", id);
                fprintf(out, "LABEL $or_true_%d\n", id);
                fprintf(out, "PUSHS bool@true\n");
                fprintf(out, "LABEL $or_end_%d\n", id);
                break;
            }

            // All other binary ops evaluate both operands first (left-to-right).
            codegen_expr(expr->as.binary.lhs);
            codegen_expr(expr->as.binary.rhs);

            switch (expr->as.binary.op) {
                case AST_BIN_ADD:
                    if (expr->type == VAL_STRING) {
                        // '+' on strings means concatenation (no stacked CONCAT).
                        fprintf(out, "POPS GF@$t2\n");
                        fprintf(out, "POPS GF@$t1\n");
                        fprintf(out, "CONCAT GF@$t1 GF@$t1 GF@$t2\n");
                        fprintf(out, "PUSHS GF@$t1\n");
                    } else {
                        // Numeric addition.
                        fprintf(out, "ADDS\n");
                    }
                    break;
                case AST_BIN_SUB: fprintf(out, "SUBS\n"); break;
                case AST_BIN_MUL: fprintf(out, "MULS\n"); break;
                case AST_BIN_DIV:
                    // Double division vs. integer division (truncating).
                    if (expr->type == VAL_DOUBLE) {
                        fprintf(out, "DIVS\n");
                    } else {
                        fprintf(out, "IDIVS\n");
                    }
                    break;
                case AST_BIN_LT:  fprintf(out, "LTS\n"); break;
                // a<=b implemented as !(a>b); a>=b as !(a<b).
                case AST_BIN_LEQ: fprintf(out, "GTS\nNOTS\n"); break;
                case AST_BIN_GT:  fprintf(out, "GTS\n"); break;
                case AST_BIN_GEQ: fprintf(out, "LTS\nNOTS\n"); break;
                case AST_BIN_EQ:  fprintf(out, "EQS\n"); break;
                // a!=b implemented as !(a==b).
                case AST_BIN_NEQ: fprintf(out, "EQS\nNOTS\n"); break;
                default: break;
            }
            break;

        case AST_EXPR_IF: {
            // if-expression (CONTROL): yields the value of the taken branch.
            int id = label_counter++;
            codegen_expr(expr->as.if_expr.cond);
            fprintf(out, "PUSHS bool@false\n");
            fprintf(out, "JUMPIFEQS $else_%d\n", id); // cond false -> else

            // then branch value is kept on the stack.
            if (expr->as.if_expr.then_blk != NULL) {
                codegen_block(expr->as.if_expr.then_blk, true);
            } else {
                fprintf(out, "PUSHS nil@nil\n");
            }
            fprintf(out, "JUMP $endif_%d\n", id);

            fprintf(out, "LABEL $else_%d\n", id);
            // else branch value kept; missing else yields Unit.
            if (expr->as.if_expr.else_blk != NULL) {
                codegen_block(expr->as.if_expr.else_blk, true);
            } else {
                fprintf(out, "PUSHS nil@nil\n");
            }
            fprintf(out, "LABEL $endif_%d\n", id);
            break;
        }

        case AST_EXPR_MEMBER: {
            // VALMEM member access on the receiver's value.
            codegen_expr(expr->as.member.receiver);
            val_type_t rtype = expr->as.member.receiver->type;

            if (strcmp(expr->as.member.name, "toString") == 0) {
                // Same conversion rules as toStr.
                emit_tostr_by_type(rtype);
            } else if (strcmp(expr->as.member.name, "toInt") == 0) {
                // Double.toInt: truncate towards zero.
                fprintf(out, "FLOAT2INTS\n");
            } else if (strcmp(expr->as.member.name, "length") == 0) {
                // String.length via 3-address STRLEN.
                fprintf(out, "POPS GF@$t1\n");
                fprintf(out, "STRLEN GF@$t1 GF@$t1\n");
                fprintf(out, "PUSHS GF@$t1\n");
            } else if (strcmp(expr->as.member.name, "floor") == 0) {
                // Double.floor: truncate, then subtract 1.0 if we rounded up
                // (needed for negative, non-integral values).
                int id = label_counter++;
                fprintf(out, "POPS GF@$t1\n");             // original double
                fprintf(out, "FLOAT2INT GF@$t2 GF@$t1\n"); // truncated int
                fprintf(out, "INT2FLOAT GF@$t2 GF@$t2\n"); // truncated as double
                fprintf(out, "LT GF@$t3 GF@$t1 GF@$t2\n"); // original < truncated ?
                fprintf(out, "JUMPIFEQ $floor_done_%d GF@$t3 bool@false\n", id);
                fprintf(out, "SUB GF@$t2 GF@$t2 float@0x1p+0\n"); // -= 1.0
                fprintf(out, "LABEL $floor_done_%d\n", id);
                fprintf(out, "PUSHS GF@$t2\n");
            }
            break;
        }

        case AST_EXPR_CALL: {
            // Built-in functions are handled specially.
            if (codegen_builtin(expr)) {
                break;
            }

            // User-defined call: push arguments left-to-right, then CALL.
            for (ast_arglist_t *al = expr->as.call.arglists; al != NULL; al = al->next) {
                for (ast_expr_t *arg = al->args.first; arg != NULL; arg = arg->next) {
                    codegen_expr(arg);
                }
            }
            // The callee builds its own frame and leaves the result on the stack.
            fprintf(out, "CALL $f_%s\n", expr->as.call.name);
            break;
        }

        default:
            break;
    }

    // If semantic analysis marked this node for Int->Double promotion,
    // convert the just-pushed value (used for implicit Int->Double coercion).
    if (expr->int2float) {
        fprintf(out, "INT2FLOATS\n");
    }
}

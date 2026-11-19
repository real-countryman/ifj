/**
 * @file codegen.c
 * @brief Code generator for IFJcode26
 */

#include "ast.h"
#include <stdio.h>
#include <stdlib.h>

// Forward declarations
void codegen_stmt(ast_stmt_t *stmt);
void codegen_expr(ast_expr_t *expr);
void codegen_block(ast_block_t *block);

// Global label counter for unique labels (loops, ifs)
static int label_counter = 0;

/**
 * 1. MAIN ENTRY POINT
 * The translation starts here.
 */
void codegen_generate(ast_t *ast) {
    // Every IFJcode26 program must start with this exact header (NO SPACE!)
    printf(".IFJcode26\n");

    // Initialize main frame and call the $main function
    printf("CREATEFRAME\n");
    printf("PUSHFRAME\n");
    printf("CALL $main\n");
    printf("EXIT int@0\n");

    // Traverse all functions in the AST.
    ast_func_t *func = ast->first_func;
    while (func != NULL) {
        // Generate a label for each function
        printf("LABEL $%s\n", func->name);

        // Create a local variable %retval in the local frame for the return value.
        printf("DEFVAR LF@%%retval\n");

        // Process function body block
        if (func->body != NULL) {
            codegen_block(func->body);
        }

        // At the end of the function, add a RETURN instruction
        printf("RETURN\n");

        // Move to the next function in the AST.
        func = func->next;
    }
}

/**
 * 2. BLOCK PROCESSING
 * A block is a list of sequential statements. Traverse them from first to last[cite: 2].
 */
void codegen_block(ast_block_t *block) {
    if (block == NULL) return;
    
    ast_stmt_t *stmt = block->first;
    while (stmt != NULL) {
        codegen_stmt(stmt);
        stmt = stmt->next;
    }
}

/**
 * 3. STATEMENTS PROCESSING
 * Use a switch-case with standardized block scopes ({}) for all statements.
 */
void codegen_stmt(ast_stmt_t *stmt) {
    if (stmt == NULL) return;

    switch (stmt->kind) {
        case AST_STMT_DECL: {
            // Variable declaration (val / var name = init):
            printf("DEFVAR LF@%s\n", stmt->as.decl.name);
            codegen_expr(stmt->as.decl.init);
            printf("POPS LF@%s\n", stmt->as.decl.name);
            break;
        }

        case AST_STMT_ASSIGN: {
            // Assignment to an existing variable (name = expression):
            codegen_expr(stmt->as.assign.value);
            printf("POPS LF@%s\n", stmt->as.assign.name);
            break;
        }

        case AST_STMT_RETURN: {
            // Function return (return expression):
            if (stmt->as.expr != NULL) {
                codegen_expr(stmt->as.expr);
                printf("POPS LF@%%retval\n");
            }
            printf("RETURN\n");
            break;
        }

        case AST_STMT_EXPR: {
            // Standalone expression:
            codegen_expr(stmt->as.expr);
            printf("CLEARS\n");
            break;
        }

        case AST_STMT_WHILE: {
            int id = label_counter++;
            printf("LABEL $while_start_%d\n", id);

            codegen_expr(stmt->as.while_loop.cond); // Pushes bool to stack
            printf("PUSHS bool@false\n");
            printf("JUMPIFEQS $while_end_%d\n", id); // Stack-based conditional jump[cite: 6]

            codegen_block(stmt->as.while_loop.body);

            printf("JUMP $while_start_%d\n", id);
            printf("LABEL $while_end_%d\n", id);
            break;
        }

        case AST_STMT_FOR: {
            int id = label_counter++;

            codegen_expr(stmt->as.for_loop.from);
            printf("DEFVAR LF@_for_to_%d\n", id);
            printf("POPS LF@_for_to_%d\n", id);

            codegen_expr(stmt->as.for_loop.to);
            printf("DEFVAR LF@_for_limit_%d\n", id);
            printf("POPS LF@_for_limit_%d\n", id);

            printf("DEFVAR LF@%s\n", stmt->as.for_loop.var);
            printf("MOVE LF@%s LF@_for_to_%d\n", stmt->as.for_loop.var, id);

            printf("LABEL $for_start_%d\n", id);
            
            printf("PUSHS LF@%s\n", stmt->as.for_loop.var);
            printf("PUSHS LF@_for_limit_%d\n", id);
            printf("GTS\n");
            printf("PUSHS bool@true\n");
            printf("JUMPIFEQS $for_end_%d\n", id);

            codegen_block(stmt->as.for_loop.body);

            if (stmt->as.for_loop.step != NULL) {
                codegen_expr(stmt->as.for_loop.step);
                printf("DEFVAR LF@_step_%d\n", id);
                printf("POPS LF@_step_%d\n", id);
                printf("PUSHS LF@%s\n", stmt->as.for_loop.var);
                printf("PUSHS LF@_step_%d\n", id);
                printf("ADDS\n");
            } else {
                printf("PUSHS LF@%s\n", stmt->as.for_loop.var);
                printf("PUSHS int@1\n");
                printf("ADDS\n");
            }
            printf("POPS LF@%s\n", stmt->as.for_loop.var);

            printf("JUMP $for_start_%d\n", id);
            printf("LABEL $for_end_%d\n", id);
            break;
        }

        default:
            break;
    }
}

/**
 * 4. EXPRESSIONS PROCESSING (codegen_expr)
 * Evaluates expressions and pushes results onto the data stack[cite: 6].
 */
void codegen_expr(ast_expr_t *expr) {
    if (expr == NULL) return;

    switch (expr->kind) {
        case AST_EXPR_INT: {
            printf("PUSHS int@%d\n", expr->as.int_val);
            break;
        }

        case AST_EXPR_DOUBLE: {
            printf("PUSHS float@%la\n", expr->as.double_val);
            break;
        }

        case AST_EXPR_STRING: {
            printf("PUSHS string@%s\n", expr->as.str_val);
            break;
        }

        case AST_EXPR_BOOL: {
            printf("PUSHS bool@%s\n", expr->as.bool_val ? "true" : "false");
            break;
        }

        case AST_EXPR_UNIT: {
            printf("PUSHS nil@nil\n");
            break;
        }

        case AST_EXPR_VAR: {
            printf("PUSHS LF@%s\n", expr->as.var.name);
            break;
        }

        case AST_EXPR_BINARY: {
            codegen_expr(expr->as.binary.lhs);
            if (expr->int2float && expr->as.binary.lhs->type == VAL_INT) {
                printf("INT2FLOATS\n");
            }

            codegen_expr(expr->as.binary.rhs);
            if (expr->int2float && expr->as.binary.rhs->type == VAL_INT) {
                printf("INT2FLOATS\n");
            }

            switch (expr->as.binary.op) {
                case AST_BIN_ADD: printf("ADDS\n"); break;
                case AST_BIN_SUB: printf("SUBS\n"); break;
                case AST_BIN_MUL: printf("MULS\n"); break;
                case AST_BIN_DIV: printf("DIVS\n"); break;
                case AST_BIN_LT:  printf("LTS\n"); break;
                case AST_BIN_GT:  printf("GTS\n"); break;
                case AST_BIN_EQ:  printf("EQS\n"); break;
                default: break;
            }
            break;
        }

        case AST_EXPR_IF: {
            int id = label_counter++;
            codegen_expr(expr->as.if_expr.cond);
            printf("PUSHS bool@false\n");
            printf("JUMPIFEQS $else_%d\n", id);

            if (expr->as.if_expr.then_blk != NULL) {
                codegen_block(expr->as.if_expr.then_blk);
            }
            printf("JUMP $endif_%d\n", id);

            printf("LABEL $else_%d\n", id);
            if (expr->as.if_expr.else_blk != NULL) {
                codegen_block(expr->as.if_expr.else_blk);
            } else {
                printf("PUSHS nil@nil\n");
            }
            printf("LABEL $endif_%d\n", id);
            break;
        }

        case AST_EXPR_CALL: {
            // --- 1. HANDLE BUILT-IN FUNCTION: print ---
            if (strcmp(expr->as.call.name, "print") == 0) {
                ast_arglist_t *al = expr->as.call.arglists;
                while (al != NULL) {
                    ast_expr_t *arg = al->args.first;
                    while (arg != NULL) {
                        // Evaluate expression and push value to stack, then write it
                        codegen_expr(arg);
                        printf("WRITES\n"); 
                        arg = arg->next;
                    }
                    al = al->next;
                }
                // Print returns nil/unit by default
                printf("PUSHS nil@nil\n");
                break;
            }

            // --- 2. HANDLE BUILT-IN FUNCTION: readInt ---
            if (strcmp(expr->as.call.name, "readInt") == 0) {
                int id = label_counter++;
                // Create temp variable, read integer from input, and push to stack
                printf("DEFVAR LF@_read_tmp_%d\n", id);
                printf("READ LF@_read_tmp_%d int\n", id);
                printf("PUSHS LF@_read_tmp_%d\n", id);
                break;
            }

            // --- 3. HANDLE BUILT-IN FUNCTION: readDouble / readFloat ---
            if (strcmp(expr->as.call.name, "readDouble") == 0 || strcmp(expr->as.call.name, "readFloat") == 0) {
                int id = label_counter++;
                // Create temp variable, read float from input, and push to stack
                printf("DEFVAR LF@_read_tmp_%d\n", id);
                printf("READ LF@_read_tmp_%d float\n", id);
                printf("PUSHS LF@_read_tmp_%d\n", id);
                break;
            }

            // --- 4. HANDLE BUILT-IN FUNCTION: readString ---
            if (strcmp(expr->as.call.name, "readString") == 0) {
                int id = label_counter++;
                // Create temp variable, read string from input, and push to stack
                printf("DEFVAR LF@_read_tmp_%d\n", id);
                printf("READ LF@_read_tmp_%d string\n", id);
                printf("PUSHS LF@_read_tmp_%d\n", id);
                break;
            }

            // --- 5. HANDLE USER-DEFINED FUNCTIONS (Arguments) ---
            ast_arglist_t *al = expr->as.call.arglists;
            while (al != NULL) {
                ast_expr_t *arg = al->args.first;
                while (arg != NULL) {
                    // Evaluate and push all arguments onto the data stack
                    codegen_expr(arg);
                    arg = arg->next;
                }
                al = al->next;
            }

            // --- 6. FRAME CREATION & FUNCTION CALL ---
            // Create and push a new local frame for the function
            printf("CREATEFRAME\n");
            printf("PUSHFRAME\n");

            // Jump to the user-defined function label
            printf("CALL $%s\n", expr->as.call.name);

            // Retrieve the return value from %retval and push it to the stack
            printf("PUSHS LF@%%retval\n");
            break;
        }

        default:
            break;
    }
}
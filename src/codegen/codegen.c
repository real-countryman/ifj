/**
 * @file codegen.c
 * @brief Code generator for IFJcode26
 */

#include "ast.h"
#include <stdio.h>
#include <stdlib.h>

static int label_counter = 0;

// Forward declarations so functions know about each other
void codegen_stmt(ast_stmt_t *stmt);
void codegen_expr(ast_expr_t *expr);
void codegen_block(ast_block_t *block);

/**
 * MAIN ENTRY POINT
 * The translation starts here.
 */
void codegen_generate(ast_t *ast) {
    // Every IFJcode26 program must start with this exact header
    printf(". IFJcode26\n");

    // Traverse all functions in the AST.
    ast_func_t *func = ast->first_func;
    while (func != NULL) {
        
        // Generate a label for each function so we can jump to it via CALL
        printf("LABEL $%s\n", func->name);

        // Create a local variable %retval in the local frame for the return value.
        printf("DEFVAR LF@%%retval\n");

        // PROCESS FUNCTION BODY:
        // Here we pass the function's body block to codegen_block, 
        // which will process all statements inside this function.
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
 * A block is just a list of sequential statements. Traverse them from first to last.
 */
void codegen_block(ast_block_t *block) {
    if (block == NULL) return;
    
    ast_stmt_t *stmt = block->first;
    while (stmt != NULL) {
        codegen_stmt(stmt); // Translate current statement
        stmt = stmt->next;  // Move to the next statement in the block
    }
}

void codegen_stmt(ast_stmt_t *stmt) {
    if (stmt == NULL) return;

    switch (stmt->kind) {
        case AST_STMT_DECL: {
            // Variable declaration (val / var name = init):
            // 1. Create variable in the local frame (LF).
            printf("DEFVAR LF@%s\n", stmt->as.decl.name);
            
            // 2. Evaluate right side (initializer expression), pushing value onto stack.
            codegen_expr(stmt->as.decl.init);
            
            // 3. Pop value from stack into our new variable.
            printf("POPS LF@%s\n", stmt->as.decl.name);
            break;
        }

        case AST_STMT_ASSIGN: {
            // Assignment to an existing variable (name = expression):
            // 1. Evaluate expression on the right side (value goes to stack).
            codegen_expr(stmt->as.assign.value);
            
            // 2. Move value from stack directly into the variable.
            printf("POPS LF@%s\n", stmt->as.assign.name);
            break;
        }

        case AST_STMT_RETURN: {
            // Function return (return expression):
            if (stmt->as.expr != NULL) {
                codegen_expr(stmt->as.expr);       // Evaluate return value (goes to stack)
                printf("POPS LF@%%retval\n");      // Store it in the special return variable
            }
            printf("RETURN\n");                    // Exit function execution
            break;
          }

        case AST_STMT_EXPR: {
            // Standalone expression (e.g., function call whose result we don't want):
            codegen_expr(stmt->as.expr);
            printf("CLEARS\n");                    // Clear unused value from stack
            break;
        }

        case AST_STMT_WHILE: {
            // While loop: while (cond) { body }
            int id = label_counter++;
            printf("LABEL $while_start_%d\n", id);

            codegen_expr(stmt->as.while_loop.cond); // Evaluate condition (pushes bool to stack)
            printf("JUMPIFEQ $while_end_%d bool@false\n", id); // Exit loop if condition is false

            codegen_block(stmt->as.while_loop.body); // Translate loop body

            printf("JUMP $while_start_%d\n", id); // Jump back to the start
            printf("LABEL $while_end_%d\n", id);
            break;
        }

        case AST_STMT_FOR: {
            // For loop (range with optional step)
            int id = label_counter++;

            // 1. Evaluate start value ('from') and store it in a temporary variable
            codegen_expr(stmt->as.for_loop.from);
            printf("DEFVAR LF@_for_to_%d\n", id);
            printf("POPS LF@_for_to_%d\n", id);

            // 2. Evaluate limit value ('to') and store it in a temporary variable
            codegen_expr(stmt->as.for_loop.to);
            printf("DEFVAR LF@_for_limit_%d\n", id);
            printf("POPS LF@_for_limit_%d\n", id);

            // 3. Initialize the loop variable with the start value
            printf("DEFVAR LF@%s\n", stmt->as.for_loop.var);
            printf("MOVE LF@%s LF@_for_to_%d\n", stmt->as.for_loop.var, id);

            // 4. Start of the loop label
            printf("LABEL $for_start_%d\n", id);
            
            // 5. Check if loop variable exceeded the limit (var > limit)
            printf("PUSHS LF@%s\n", stmt->as.for_loop.var);
            printf("PUSHS LF@_for_limit_%d\n", id);
            printf("GTS\n");
            printf("JUMPIFEQ $for_end_%d bool@true\n", id);

            // 6. Translate the loop body
            codegen_block(stmt->as.for_loop.body);

            // 7. Increment the loop variable (by step, or by 1 if step is NULL)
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

            // 8. Jump back to the start and define the end label
            printf("JUMP $for_start_%d\n", id);
            printf("LABEL $for_end_%d\n", id);
            break;
        }

        default:
            // Other statements will be added later if needed.
            break;
    }
}

/**
 * 4. EXPRESSIONS PROCESSING (codegen_expr)
 * Evaluates expressions and pushes results onto the data stack.
 */
void codegen_expr(ast_expr_t *expr) {
    if (expr == NULL) return;

    switch (expr->kind) {
        case AST_EXPR_INT: {
            // Push integer constant onto the stack
            printf("PUSHS int@%d\n", expr->as.int_val);
            break;
        }


        case AST_EXPR_DOUBLE: {
            // Push float constant using hexadecimal format (%a)
            printf("PUSHS float@%la\n", expr->as.double_val);
            break;
        }
        case AST_EXPR_STRING: {
            // Push string constant onto the stack
            printf("PUSHS string@%s\n", expr->as.str_val);
            break;
        }
        case AST_EXPR_BOOL: {
            // Push boolean value (true/false) onto the stack
            printf("PUSHS bool@%s\n", expr->as.bool_val ? "true" : "false");
            break;
        }

        case AST_EXPR_UNIT: {
            // Push unit value () represented as nil@nil
            printf("PUSHS nil@nil\n");
            break;
        }

        case AST_EXPR_VAR: {
            // Push variable value from the local frame (LF) onto the stack
            printf("PUSHS LF@%s\n", expr->as.var.name);
            break;
        }

        case AST_EXPR_BINARY: {
            // Binary operation (e.g., left + right):
            // 1. Evaluate left-hand side (result goes to the stack)
            codegen_expr(expr->as.binary.lhs);
            if (expr->int2float && expr->as.binary.lhs->type == VAL_INT) {
                printf("INT2FLOATS\n");
            }

            // 2. Evaluate right-hand side (result goes to the stack above left)
            codegen_expr(expr->as.binary.rhs);
            if (expr->int2float && expr->as.binary.rhs->type == VAL_INT) {
                printf("INT2FLOATS\n");
            }

            // 3. Execute the stack instruction for the operator
            switch (expr->as.binary.op) {
                case AST_BIN_ADD: printf("ADDS\n"); break; // Addition
                case AST_BIN_SUB: printf("SUBS\n"); break; // Subtraction
                case AST_BIN_MUL: printf("MULS\n"); break; // Multiplication
                case AST_BIN_DIV: printf("DIVS\n"); break; // Division
                case AST_BIN_LT:  printf("LTS\n"); break;  // Less than
                case AST_BIN_GT:  printf("GTS\n"); break;  // Greater than
                case AST_BIN_EQ:  printf("EQS\n"); break;  // Equals
                default: break;
            }
            break;
        }

        case AST_EXPR_IF: {
            int id = label_counter++;
            codegen_expr(expr->as.if_expr.cond);
            printf("JUMPIFEQ $else_%d bool@false\n", id);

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

        default:
            // Other expression types (like function calls or conditions) can be added here
            break;
    }
}
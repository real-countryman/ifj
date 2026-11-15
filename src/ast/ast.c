/**
 * @file src/ast/ast.c
 * @brief Implementation of AST (base + FUNEXP, BOOLTHEN, CONTROL,VALMEM, EXTKW, PARAMLISTS)
 * @author Michal Holeša <xholesm00>
 */

#include "ast.h"
#include "../global_utils/allocator/allocator.h"

#include <stdlib.h>
#include <string.h>

// Empty tree
void ast_init(ast_t *ast){
    ast->allocs = allocator_init();
    ast->first_func = NULL;
    ast->last_func = NULL;
}

// Frees everything the tree owns
void ast_destroy(ast_t *ast){
    if (ast->allocs == NULL)
        allocator_free_all(ast->allocs);
    ast->allocs = NULL;
    ast->first_func = NULL;
    ast->last_func = NULL;
}

// Memory owned by the tree
static void *ast_alloc(ast_t *ast, size_t size){
    void *ptr;
    SAFE_CALLOC(ptr, 1, size);
    allocator_insert(ptr, ast->allocs);
    return ptr;
}

// Copy of a string
char *ast_strdup(ast_t *ast, const char *s){
    size_t len = strlen(s) + 1;
    char *copy;
    SAFE_MALLOC(copy, len);
    memcpy(copy, s, len);
    allocator_insert(copy, ast->allocs);
    return copy;
}
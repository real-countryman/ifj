//author: Marek Ivan

#ifndef PARSER_H
#define PARSER_H

#include <stdio.h>
#include <stdbool.h>
#include "scanner.h"
#include "error.h" // Parser needs to work with tokens from the lexer


#define PARSER_OK  0


// Datatypes supported by IFJ26
typedef enum {
    VAL_TYPE_INT,
    VAL_TYPE_DOUBLE,
    VAL_TYPE_STRING,
    VAL_TYPE_UNIT,
    VAL_TYPE_UNKNOWN
} symbol_type_t;

// Metadata stored for a variable or parameter
typedef struct {
    symbol_type_t data_type;
} var_metadata_t;

// Metadata stored for a function (can be expanded with parameters later)
typedef struct {
    symbol_type_t return_type;
    int param_count;
    // symbol_type_t param_types[MAX_PARAMS]; 
} func_metadata_t;  

/**
 * Starts the syntactic analysis of the program.
 * Uses recursive descent for structure and precedence analysis for expressions.
 * 
 * @return int Returns 0 on success, otherwise the respective error code.
 */
int parse_program(void);

#endif 
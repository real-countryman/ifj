//author: Marek Ivan

#ifndef PARSER_H
#define PARSER_H

#include <stdio.h>
#include <stdbool.h>
#include "scanner.h"
#include "error.h" // Parser needs to work with tokens from the lexer


#define PARSER_OK             0  // Success

/**
 * Starts the syntactic analysis of the program.
 * Uses recursive descent for structure and precedence analysis for expressions.
 * 
 * @return int Returns 0 on success, otherwise the respective error code.
 */
int parse_program(void);

#endif 
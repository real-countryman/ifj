//author: Marek Ivan

#ifndef PARSER_H
#define PARSER_H

#include <stdio.h>
#include <stdbool.h>
#include "scanner.h" // Parser needs to work with tokens from the lexer


#define PARSER_OK             0  // Success
#define ERR_SYNTAX            2  // Syntax error (Wrong syntax, missing prologue, structure)
#define ERR_INTERNAL         99  // Internal compiler error (e.g., memory allocation failure)

/**
 * Starts the syntactic analysis of the program.
 * Uses recursive descent for structure and precedence analysis for expressions.
 * 
 * @return int Returns 0 on success, otherwise the respective error code.
 */
int parse_program(void);

#endif 
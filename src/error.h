/**
 * @file error.h
 * @brief Defines error code macros for IFJ26 compiler
 * @author Dávid Novák
 * @author Ha Pham
 * @author Michal Holeša
 * @author Marek Ivan
 */

#ifndef _ERROR_H
#define _ERROR_H

// Error during lexical analysis - Invalid lexem/comment structure...
#define SCANNER_ERR 1

// Error during syntax analysis - Wrong syntax, missing prologue, structure
// violation...
#define SYNTAX_ERR 2

// Error during semantic analysis - Usage of an undefined variable or
// function...
#define SEM_ERR_UNDEF 3

// Error during semantic analysis - Redefenition of an already defined variable
// or function...
#define SEM_ERR_REDEF 4

// Error during semantic analysis - Passing wrong amount of arguments or wrong
// types of arguments...
#define SEM_ERR_ARGS 5

// Error during semantic analysis - Invalid type compatibility...
#define SEM_ERR_COMP 6

// Error during semantic analysis - Attempt of modifying a constant type...
#define SEM_ERR_UNMOD 7

// Error during semantic analysis - Other errors...
#define SEM_ERR_OTHER 10

// Intern error - Mainly failed allocation...
#define INTERN_ERR 99

#endif

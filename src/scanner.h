/**
 * @file src/scanner.h
 * @brief Header file for scanner, defines interface for lexical analysis
 * @author Ha Pham
 */

#ifndef _SCANNER_H
#define _SCANNER_H
#include "dstring.h"
#include "hashtable/include/htab.h"

typedef enum {
  TYPE_IDENTIFIER,
  TYPE_KEYWORD,
  TYPE_INT,
  TYPE_DOUBLE,
  TYPE_STRING,
  TYPE_UNIT,
  TYPE_EOF,
  TYPE_LF,
  TYPE_SEPERATOR,
  TYPE_INDENT,
  // Operators
  TYPE_PLUS,
  TYPE_MINUS,
  TYPE_MUL,
  TYPE_DIV,
  TYPE_LT,
  TYPE_LEQ,
  TYPE_GT,
  TYPE_GEQ,
  TYPE_EQ,
  TYPE_NEQ,
  TYPE_ASSIGN,
  TYPE_LPAREN,
  TYPE_RPAREN

} TokenType;

typedef enum {
  KEYWORD_DEF,
  KEYWORD_DO,
  KEYWORD_DOUBLE,
  KEYWORD_ELSE,
  KEYWORD_IF,
  KEYWORD_IMPORT,
  KEYWORD_INT,
  KEYWORD_RETURN,
  KEYWORD_STRING,
  KEYWORD_THEN,
  KEYWORD_UNIT,
  KEYWORD_VAL,
  KEYWORD_VAR,
  KEYWORD_WHILE,
} Keyword;

typedef enum {
  START,

  // Identifier
  STATE_IDENTIFIER,
  // Number literals
  NUM_ZERO,
  DOT,
  NUM_INT,
  UNDERSCORE_INT,
  EXPONENTIAL,
  EXPONENT,
  AFTER_EXP_NUM,
  SIGN_EXP,
  DOUBLE_SUFIX,
  UNDERSCORE_EXP,
  UNDERSCORE_AFTER_EXP,
  // String literals
  FIRST_QUOTES,
  SECOND_QUOTES,
  FIRST_QUOTES_END,
  SECOND_QUOTES_END,
  IN_MULTILINE_STRING,
  IN_STRING,
  ESCAPE,
  STRING_FINAL,
  MULTILINE_STRING_FINAL
} State;

#define KEYWORD_CNT 14
#define KEYWORD_SIZE 4
#define ASCII_MIN_PRINTABLE 32
typedef union {
  char *string;
  int integer;
  double decimal;
  Keyword keyword;
} Attribute;

typedef struct {
  TokenType type;
  Attribute att;
} token_t;

int init_ht_keyword(htab_t *htab_ptr);

/**
 * @brief Main scanning function
 * @param token_ptr Writes output to this adress
 * @return 0 on success, SCANNER_ERR on failure
 */
int get_next_token(token_t *token_ptr);

#endif

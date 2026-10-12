/**
 * @file src/scanner.h
 * @brief Header file for scanner, defines interface for lexical analysis
 * @author Ha Pham <xphamha00> & Michal Holeša <xholesm00>
 */

#ifndef _SCANNER_H
#define _SCANNER_H
#include "dstring.h"
#include "hashtable/include/htab.h"

#define MAX_INDENTS 100

typedef enum {
  TYPE_IDENTIFIER,
  TYPE_INT,
  TYPE_DOUBLE,
  TYPE_STRING,
  TYPE_UNIT,
  TYPE_EOF,
  TYPE_LF,
  TYPE_SEPERATOR,
  TYPE_INDENT,
  TYPE_DEDENT,
  TYPE_COLON,
  TYPE_DOT,
  TYPE_SEMICOLON,
  TYPE_AT,
  TYPE_ARROW,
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
  TYPE_RPAREN,
  TYPE_NOT,
  TYPE_AND,
  TYPE_OR,
  // Keywords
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
  KEYWORD_CASE,
  KEYWORD_CLASS,
  KEYWORD_MATCH,
  KEYWORD_TYPE,
  KEYWORD_LIST,
  KEYWORD_BOOLEAN,
  KEYWORD_TRUE,
  KEYWORD_FALSE,
  KEYWORD_FOR,
  KEYWORD_EXTENSION
} TokenTypeKeyword;

typedef TokenTypeKeyword Keyword;
typedef TokenTypeKeyword TokenType;

typedef enum {
  START,
  // Identifier
  STATE_IDENTIFIER,
  STATE_UNDERSCORE,
  // Operator
  GREATER_THAN,
  LESS_THAN,
  FIRST_EQ,
  EXCLAMATION_MARK,
  FIRST_AMPERSAND,
  FIRST_VERTILINE,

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
  MULTILINE_STRING_FINAL,
  // Comments
  FIRST_SLASH,
  IN_ONELINE_COM,
  IN_BLOCK_COM,
  BLOCK_COM_STAR,
  BLOCK_COM_SLASH,
  BLOCK_COM_END
} State;

#define KEYWORD_CNT 24
#define KEYWORD_SIZE 4
#define ASCII_MIN_PRINTABLE 32
typedef union {
  char *string;
  int integer;
  double decimal;
} Attribute;

typedef struct {
  TokenTypeKeyword type;
  Attribute att;
} token_t;

typedef struct {
  unsigned row;
  unsigned col;
} source_pos;
/**
 * @brief Create a token object with a string attribute (identifier, string...)
 *
 * @param token_ptr [OUT] pointer to token object
 * @param dstr_ptr [IN] pointer to dynamic string object
 * @param type [IN] type of token
 * @return int EXIT_SUCCESS on success, INTERN_ERR on failure
 */
int create_token_str_attr(token_t *token_ptr, dstring_t *dstr_ptr,
                          TokenTypeKeyword type);

/**
 * @brief Initializes the hash table with keywords.
 * This function populates the provided hash table with predefined keywords in
 * keyword_array and keyword_keys
 * @param htab_ptr Pointer to the hash table
 * @return EXIT_SUCCESS if all keywords were inserted
 * @return INTERN_ERR if the insertion fails
 */
int init_ht_keyword(htab_t *htab_ptr);

/**
 * @brief Extracts the next token from the stdin
 * Implementation of FSM that reads characters using getchar() and transitions
 * between states get_next_token handles whitespace and EOF skipping,
 * identifier/keyword recognition, number parsing and string parsing The
 * function maintains a hash table for identifiers and a dynamic string buffer
 * that are initialized and preserved
 * @param token_ptr Pointer to the token structure with type and attributes
 * @return EXIT_SUCCESS if a token is successfully recognized
 * @return SCANNER_ERR if a lexical error happens
 * @return INTERN_ERR if an internal error happens
 */
int get_next_token(token_t *token_ptr);

/**
 * @brief Helper function for obtaining position in source code, contains a
 * single static variable
 *
 * @return pointer to source_pos structure
 */
source_pos *get_source_pos();

#endif

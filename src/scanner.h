/**
 * @file src/scanner.h
 * @brief Header file for scanner, defines interface for lexical analysis
 * @author Ha Pham <xphamha00> & Michal Holeša <xholesm00>
 */

#ifndef _SCANNER_H
#define _SCANNER_H
#include "dstring.h"
#include <stdbool.h>
#include "hashtable/include/htab.h"

#define MAX_INDENTS 100

typedef enum {
  TYPE_IDENTIFIER, // foo
  TYPE_INT,        // 67
  TYPE_DOUBLE,     // 3.14
  TYPE_STRING,     // "loremipsum"
  TYPE_UNIT,       // unused "()" is LPAREN RPAREN
  TYPE_EOF,        // EOF
  TYPE_LF,         // \n
  TYPE_SEPERATOR,  // ,
  TYPE_INDENT,     //  text
  TYPE_DEDENT,     // text
  TYPE_COLON,      // :
  TYPE_DOT,        // .
  TYPE_SEMICOLON,  // ;
  TYPE_AT,         // @
  TYPE_ARROW,      // <-
  // Operators
  TYPE_PLUS,   // +
  TYPE_MINUS,  // -
  TYPE_MUL,    // *
  TYPE_DIV,    // /
  TYPE_LT,     // <
  TYPE_LEQ,    // <=
  TYPE_GT,     // >
  TYPE_GEQ,    // >=
  TYPE_EQ,     // ==
  TYPE_NEQ,    // !=
  TYPE_ASSIGN, // =
  TYPE_LPAREN, // (
  TYPE_RPAREN, // )
  TYPE_NOT,    // !
  TYPE_AND,    // &&
  TYPE_OR,     // ||
  // Keywords
  KEYWORD_DEF,      // def
  KEYWORD_DO,       // do
  KEYWORD_DOUBLE,   // Double
  KEYWORD_ELSE,     // else
  KEYWORD_IF,       // if
  KEYWORD_IMPORT,   // import
  KEYWORD_INT,      // Int
  KEYWORD_RETURN,   // return
  KEYWORD_STRING,   // String
  KEYWORD_THEN,     // then
  KEYWORD_UNIT,     // Unit
  KEYWORD_VAL,      // val
  KEYWORD_VAR,      // var
  KEYWORD_WHILE,    // while
  KEYWORD_CASE,     // case
  KEYWORD_CLASS,    // class
  KEYWORD_MATCH,    // match
  KEYWORD_TYPE,     // type
  KEYWORD_LIST,     // List
  KEYWORD_BOOLEAN,  // Boolean
  KEYWORD_TRUE,     // true
  KEYWORD_FALSE,    // false
  KEYWORD_FOR,      // for
  KEYWORD_EXTENSION // extension
} TokenTypeKeyword;

typedef TokenTypeKeyword Keyword;
typedef TokenTypeKeyword TokenType;

typedef enum {
  START,
  // Identifier
  STATE_IDENTIFIER, // foo
  STATE_UNDERSCORE, // _
  // Operator
  GREATER_THAN,     // >
  LESS_THAN,        // <
  FIRST_EQ,         // =
  EXCLAMATION_MARK, // !
  FIRST_AMPERSAND,  // &
  FIRST_VERTILINE,  // |

  // Number literals
  NUM_ZERO,             // 0
  DOT,                  // . (1.)
  NUM_INT,              // 67
  UNDERSCORE_INT,       // 1_
  EXPONENTIAL,          // 3.14
  EXPONENT,             // 1e
  AFTER_EXP_NUM,        // 1e5
  SIGN_EXP,             // 1e+
  DOUBLE_SUFIX,         // 1.5d
  UNDERSCORE_EXP,       // 3.1_
  UNDERSCORE_AFTER_EXP, // 1e5_
  // String literals
  FIRST_QUOTES,           // "
  SECOND_QUOTES,          // ""
  FIRST_QUOTES_END,       // """abc"
  SECOND_QUOTES_END,      // """abc""
  IN_MULTILINE_STRING,    // """abc
  IN_STRING,              // "abc
  ESCAPE,                 // "abc\  //
  STRING_FINAL,           // "abc"
  MULTILINE_STRING_FINAL, // """abc"""
  // Comments
  FIRST_SLASH,     // /
  IN_ONELINE_COM,  // e.g.: // text
  IN_BLOCK_COM,    // /* text
  BLOCK_COM_STAR,  // /* text *
  BLOCK_COM_SLASH, // /* text /
  BLOCK_COM_END    // /* a\nb */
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
  bool nl_before; // LF inside () was skipped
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

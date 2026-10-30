// Author: Dávid Novák

/**
 * @brief Macros for generating functions representing non-terminals and
 * matching terminals
 *
 * EXPRESSION -> TYPE_LPAREN | TYPE_INTEGER // rule to represent in code
 *
 * RULE(expression,
 *          CASE(
 *              TYPE_LPAREN,
 *
 *              TERMINAL(TYPE_LPAREN),      // matches terminal token
 *              NON_TERMINAL(expression),   // calls another non-terminal
 * function TERMINAL(TYPE_RPAREN)
 *              )
 *
 *          CASE(
 *              TYPE_INTEGER,
 *
 *              TERMINAL(TYPE_INTEGER)      // matches terminal token
 *              )
 *      )
 */

#ifndef PARSER_UTILS_H__
#define PARSER_UTILS_H__

#include <string.h> // strcmp

// next_token already a pointer when macro is used
#define TERMINAL(token) match(token, next_token)
#define NON_TERMINAL(name) parse_##name(next_token)

#define TERMINAL_STRING(expected_string)                                       \
  do {                                                                         \
    if (next_token->type != TYPE_STRING ||                                      \
        strcmp((expected_string), next_token->att.string) != 0) {               \
      syntax_error("Unexpected string");                                       \
    } else {                                                                   \
      TERMINAL(TYPE_STRING);                                                   \
    }                                                                          \
  } while (0)

#define TERMINAL_IDENTIFIER(expected_identifier)                               \
  do {                                                                         \
    if (next_token->type != TYPE_IDENTIFIER ||                                  \
        strcmp((expected_identifier), next_token->att.string) != 0) {           \
      syntax_error("Unexpected identifier");                                   \
    } else {                                                                   \
      TERMINAL(TYPE_IDENTIFIER);                                               \
    }                                                                          \
  } while (0)

#endif
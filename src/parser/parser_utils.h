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

#define RULE(name, ...)                                                        \
  static void parse_##name(void) {                                             \
    switch (next_token.type) {                                                 \
      __VA_ARGS__                                                              \
    default:                                                                   \
      syntax_error(#name);                                                     \
    }                                                                          \
  }

#define CASE(token, ...)                                                       \
  case token: {                                                                \
    __VA_ARGS__                                                                \
    break;                                                                     \
  }

/**
 * example use:
 *
 * RULE_NO_TERMINALS(name_of_rule,
 *  NON_TERMINAL(TYPE_INT);
 *  NON_TERMINAL(TYPE_STRING);
 * )
 *
 */
#define RULE_NO_CASES(name, ...)                                               \
  static void parse_##name(void) { __VA_ARGS__ }

#define TERMINAL(token) match(token)
#define NON_TERMINAL(name) parse_##name()

#define TERMINAL_STRING(expected_string)                                       \
  do {                                                                         \
    if (next_token.type != TYPE_STRING ||                                      \
        strcmp((expected_string), next_token.att.string) != 0) {               \
      syntax_error("Unexpected string");                                       \
    } else {                                                                   \
      TERMINAL(TYPE_STRING);                                                   \
    }                                                                          \
  } while (0)

#define TERMINAL_IDENTIFIER(expected_identifier)                               \
  do {                                                                         \
    if (next_token.type != TYPE_IDENTIFIER ||                                      \
        strcmp((expected_identifier), next_token.att.string) != 0) {           \
      syntax_error("Unexpected identifier");                                   \
    } else {                                                                   \
      TERMINAL(TYPE_IDENTIFIER);                                               \
    }                                                                          \
  } while (0)

#endif
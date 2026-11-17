
/**
 * @file src/scanner.c
 * @brief Implementation of lexer
 * @author Ha Pham <xphamha00> & Michal Holeša <xholesm00>
 */

#include "scanner.h"
#include "error.h"
#include "global_utils/allocator/allocator.h"
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int create_token_str_attr(token_t *token_ptr, dstring_t *dstr_ptr,
                          TokenTypeKeyword type) {
  if (token_ptr == NULL || dstr_ptr == NULL) {
    fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
    return INTERN_ERR;
  }

  token_ptr->type = type;
  token_ptr->att.string = strdup_safe(dstr_ptr->string, get_alloc_list());
  if (token_ptr->att.string == NULL)
    return INTERN_ERR;
  return EXIT_SUCCESS;
}

source_pos *get_source_pos() {
  static source_pos position = {.row = 1, .col = 0};
  return &position;
}

int init_ht_keyword(htab_t *htab_ptr) {
  // Next two arrays are static because hash table pairs points to them
  static TokenTypeKeyword keyword_array[KEYWORD_CNT] = {
      KEYWORD_DEF,    KEYWORD_DO,     KEYWORD_DOUBLE, KEYWORD_ELSE,
      KEYWORD_IF,     KEYWORD_IMPORT, KEYWORD_INT,    KEYWORD_RETURN,
      KEYWORD_STRING, KEYWORD_THEN,   KEYWORD_UNIT,   KEYWORD_VAL,
      KEYWORD_VAR,    KEYWORD_WHILE,  KEYWORD_CASE,   KEYWORD_CLASS,
      KEYWORD_MATCH,  KEYWORD_TYPE,   KEYWORD_LIST,   KEYWORD_BOOLEAN,
      KEYWORD_TRUE,   KEYWORD_FALSE,  KEYWORD_FOR,    KEYWORD_EXTENSION};

  static htab_key_t keyword_keys[KEYWORD_CNT] = {
      "def",  "do",      "Double", "else",  "if",    "import",
      "Int",  "return",  "String", "then",  "Unit",  "val",
      "var",  "while",   "case",   "class", "match", "type",
      "List", "Boolean", "true",   "false", "for",   "extension"};

  // Helper temporary variable to insert pairs
  htab_pair_t insert_pair;

  for (int pair = 0; pair < KEYWORD_CNT; pair++) {

    // Key is a string (char*) pointing to a member in keyword_keys
    insert_pair.key = keyword_keys[pair];

    // Value is a void pointer pointing to a member in keyword_array => will
    // require type casting
    insert_pair.value = &keyword_array[pair];

    // Insert the pair and check for errors
    if (htab_insert(htab_ptr, insert_pair, KEYWORD_SIZE) == false) {
      fprintf(stderr, "Could not insert key: %s\n", insert_pair.key);
      return INTERN_ERR;
    }
  }
  return EXIT_SUCCESS;
}

int get_next_token(token_t *token_ptr) {
  // Check for NULL
  if (token_ptr == NULL) {
    fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
    return (INTERN_ERR);
  }
  token_ptr->nl_before = false;

  // Initialize hash_table for identifiers
  static htab_t *ht_identifiers = NULL;

  if (ht_identifiers == NULL) {
    ht_identifiers = htab_init(KEYWORD_CNT);
    if (ht_identifiers == NULL) {
      return INTERN_ERR;
    }

    if (init_ht_keyword(ht_identifiers) == INTERN_ERR) {
      htab_destroy(ht_identifiers);
      ht_identifiers = NULL;
      return INTERN_ERR;
    }
  }

  // Initialize dynamic buffer
  static dstring_t dynamic_string;
  static bool dstring_initialized = false;
  if (dstring_initialized == false) {
    if (init_dstring(&dynamic_string) == INTERN_ERR)
      return INTERN_ERR;
    dstring_initialized = true;
  }

  // Must clear between calls
  clear_dstring(&dynamic_string);

  // Beginning state
  State current_state = START;

  // Helper variables for block comments
  int comment_depth = 0;
  bool comment_has_lf = false;

  // Helper variables for keeping track of indents/dedents
  static bool at_line_start = true;
  static int current_number_of_spaces = 0;
  static int indent_track[MAX_INDENTS] = {0};
  static int indent_latest = 0;
  static bool invalid_indent = false;
  static int dedents = 0;
  bool after_comment = false;

  // Helper variables for handling parentheses
  static int paren_depth = 0;
  static int logic_indent = 0;

  // A check to not lose dedents
  if (dedents > 0) {
    dedents--;
    token_ptr->type = TYPE_DEDENT;
    return EXIT_SUCCESS;
  }

  // Variable for keeping position in source file
  source_pos *position_ptr = get_source_pos();
  while (1) {
    // Load a symbol from stream
    int loaded_symbol = getchar();

    // Moved in source -> increment column variable
    position_ptr->col++;
    // Change state according to current state + loaded symbol
    switch (current_state) {

    case START:

      // Only at start of new line we do indent checks
      if (at_line_start) {
        if (loaded_symbol == ' ') {
          if (!after_comment)
            current_number_of_spaces++;
          continue;
        } else if (loaded_symbol == '\t') {
          if (!after_comment)
            invalid_indent = true;
          continue;
        } else if (loaded_symbol == '\r') {
          continue;
        } else if (loaded_symbol == '\n') {
          current_number_of_spaces = 0;
          invalid_indent = false;
          after_comment = false;
          position_ptr->col = 0;
          position_ptr->row++;
          continue;
          // Possible comment line
        } else if (loaded_symbol == '/') {
          after_comment = true;
          current_state = FIRST_SLASH;
          continue;
        }
        // If line is not empty, we start to count indents
        else if (loaded_symbol != EOF) {
          // Check if Tab was used as indent
          if (invalid_indent) {
            invalid_indent = false;

            // Reset
            at_line_start = true;
            current_number_of_spaces = 0;
            indent_latest = 0;
            return SCANNER_ERR;
          }

          at_line_start = false;

          if (paren_depth > 0) {
            // Must be indented more than the start of logical line
            if (current_number_of_spaces <= logic_indent)
              return SCANNER_ERR;
            current_number_of_spaces = 0;
          } else {
            logic_indent = current_number_of_spaces; // Remember indentation of
                                                     // logical line

            // If current number of spaces is higher than the latest indent
            // value, we count an indent
            if (current_number_of_spaces > indent_track[indent_latest]) {
              if (indent_latest + 1 >= MAX_INDENTS) {
                fprintf(stderr, "Indent limit reached: %d\n", MAX_INDENTS);
                return INTERN_ERR;
              }
              indent_latest++;
              indent_track[indent_latest] = current_number_of_spaces;

              ungetc(loaded_symbol, stdin);
              position_ptr->col--;

              token_ptr->type = TYPE_INDENT;
              current_number_of_spaces = 0;
              return EXIT_SUCCESS;
            }

            // Dedent
            else if (current_number_of_spaces < indent_track[indent_latest]) {
              while (indent_latest > 0 &&
                     current_number_of_spaces < indent_track[indent_latest]) {
                indent_latest--;
                dedents++;
              }

              // Verify number of spaces matches
              if (current_number_of_spaces != indent_track[indent_latest]) {
                return SCANNER_ERR;
              }
              ungetc(loaded_symbol, stdin);
              position_ptr->col--;

              current_number_of_spaces = 0;
              dedents--;
              token_ptr->type = TYPE_DEDENT;
              return EXIT_SUCCESS;
            }
            current_number_of_spaces = 0;
          }
        }
      }

      if (loaded_symbol == '\n') {
        at_line_start = true;
        position_ptr->col = 0;
        position_ptr->row++;
        if (paren_depth > 0) {
          token_ptr->nl_before = true;
          current_number_of_spaces = 0;
          invalid_indent = false;
          continue;
        }
        token_ptr->type = TYPE_LF;
        return EXIT_SUCCESS;
      }
      // Skip spaces - start
      else if (isspace(loaded_symbol) != 0 || loaded_symbol == '\t') {
        continue;
      }
      // EOF token
      else if (loaded_symbol == EOF) {
        if (indent_latest > 0) {
          indent_latest--;
          token_ptr->type = TYPE_DEDENT;
          return EXIT_SUCCESS;
        }
        token_ptr->type = TYPE_EOF;

        // Reset
        at_line_start = true;
        invalid_indent = false;
        current_number_of_spaces = 0;
        indent_latest = 0;
        indent_track[0] = 0;
        after_comment = false;
        paren_depth = 0;
        logic_indent = 0;
        return EXIT_SUCCESS;
      }

      else if (loaded_symbol == '_') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = STATE_UNDERSCORE;
        continue;
      }
      // Identifier
      else if (isalpha(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = STATE_IDENTIFIER;
        continue;
      }
      // Digit - start
      else if (loaded_symbol == '0') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = NUM_ZERO;
        continue;
      } else if (isdigit(loaded_symbol) && loaded_symbol != '0') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = NUM_INT;
        continue;
      } else if (loaded_symbol == '.') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = DOT;
        continue;
      }
      // String - start
      else if (loaded_symbol == '"') {
        current_state = FIRST_QUOTES;
        continue;
      }
      // Comment
      else if (loaded_symbol == '/') {
        current_state = FIRST_SLASH;
        continue;
      }

      // Operators
      else if (loaded_symbol == '+') {
        token_ptr->type = TYPE_PLUS;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == '-') {
        token_ptr->type = TYPE_MINUS;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == '/') {
        token_ptr->type = TYPE_DIV;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == '*') {
        token_ptr->type = TYPE_MUL;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == '<') {
        current_state = LESS_THAN;
        continue;
      } else if (loaded_symbol == '>') {
        current_state = GREATER_THAN;
        continue;
      } else if (loaded_symbol == '=') {
        current_state = FIRST_EQ;
        continue;
      } else if (loaded_symbol == '!') {
        current_state = EXCLAMATION_MARK;
        continue;
      } else if (loaded_symbol == '(') {
        paren_depth++;
        token_ptr->type = TYPE_LPAREN;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == ')') {
        if (paren_depth > 0)
          paren_depth--;
        token_ptr->type = TYPE_RPAREN;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == ':') {
        token_ptr->type = TYPE_COLON;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == ',') {
        token_ptr->type = TYPE_SEPERATOR;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == ';') {
        token_ptr->type = TYPE_SEMICOLON;
        return EXIT_SUCCESS;
      } else if (loaded_symbol == '&') {
        current_state = FIRST_AMPERSAND;
        continue;
      } else if (loaded_symbol == '|') {
        current_state = FIRST_VERTILINE;
        continue;
      }

      else if (loaded_symbol == '@') {
        int next = getchar();
        if (next != EOF)
          ungetc(next, stdin);
        if (!(isalpha(next) || next == '_'))
          return SCANNER_ERR;
        token_ptr->type = TYPE_AT;
        return EXIT_SUCCESS;
      }

      // Error - start
      else {
        return SCANNER_ERR;
      }
    case LESS_THAN:
      if (loaded_symbol == '=') {
        token_ptr->type = TYPE_LEQ;
        return EXIT_SUCCESS;
      }
      if (loaded_symbol == '-') {
        token_ptr->type = TYPE_ARROW;
        return EXIT_SUCCESS;
      }
      if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
        position_ptr->col--;
      }
      token_ptr->type = TYPE_LT;
      return EXIT_SUCCESS;

    case GREATER_THAN:
      if (loaded_symbol == '=') {
        token_ptr->type = TYPE_GEQ;
        return EXIT_SUCCESS;
      }
      if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
        position_ptr->col--;
      }
      token_ptr->type = TYPE_GT;
      return EXIT_SUCCESS;

    case FIRST_EQ:
      if (loaded_symbol == '=') {
        token_ptr->type = TYPE_EQ;
        return EXIT_SUCCESS;
      }
      if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
        position_ptr->col--;
      }
      token_ptr->type = TYPE_ASSIGN;
      return EXIT_SUCCESS;

    case EXCLAMATION_MARK:
      if (loaded_symbol == '=') {
        token_ptr->type = TYPE_NEQ;
        return EXIT_SUCCESS;
      }
      if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
        position_ptr->col--;
      }
      token_ptr->type = TYPE_NOT;
      return EXIT_SUCCESS;

      // Identifier
    case STATE_IDENTIFIER:
      // If loaded symbol is another valid identifier symbol
      if (isalpha(loaded_symbol) || isdigit(loaded_symbol) ||
          loaded_symbol == '_') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      }
      // Return either TYPE_IDENTIFIER or TYPE_KEYWORD
      else {
        // First return the loaded symbol for next function call
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        // Check if the string is a keyword
        htab_pair_t *ret_pair_ptr =
            htab_find(ht_identifiers, dynamic_string.string);
        if (ret_pair_ptr != NULL) {
          token_ptr->type = *(TokenTypeKeyword *)ret_pair_ptr->value;
          ;
          return EXIT_SUCCESS;
        }

        // If not a keyword -> identifier
        if (create_token_str_attr(token_ptr, &dynamic_string,
                                  TYPE_IDENTIFIER) != EXIT_SUCCESS)
          return INTERN_ERR;

        return EXIT_SUCCESS;
      }
    case STATE_UNDERSCORE:
      if (isalnum(loaded_symbol) || loaded_symbol == '_') {
        current_state = STATE_IDENTIFIER;
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Operators
    case FIRST_AMPERSAND:
      if (loaded_symbol == '&') {
        token_ptr->type = TYPE_AND;
        return EXIT_SUCCESS;
      } else {
        return SCANNER_ERR;
      }
    case FIRST_VERTILINE:
      if (loaded_symbol == '|') {
        token_ptr->type = TYPE_OR;
        return EXIT_SUCCESS;
      } else {
        return SCANNER_ERR;
      }

      // Digit
      // First loaded symbol was a zero
    case NUM_ZERO:

      // Loaded a dot
      if (loaded_symbol == '.') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = DOT;
        continue;
        // Exponent
      } else if (loaded_symbol == 'e' || loaded_symbol == 'E') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENT;
        continue;
        // Return error for invalid symbols
      } else if (isdigit(loaded_symbol) || isalpha(loaded_symbol) ||
                 loaded_symbol == '_') {
        return SCANNER_ERR;
      }
      // Takes operators into account
      else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        token_ptr->att.integer = 0;
        token_ptr->type = TYPE_INT;
        return EXIT_SUCCESS;
      }
      // Integer body
    case NUM_INT:

      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      }
      // Dont append - because of later conversion
      else if (loaded_symbol == '_') {
        current_state = UNDERSCORE_INT;
        continue;
      } else if (loaded_symbol == '.') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = DOT;
        continue;
      } else if (loaded_symbol == 'e' || loaded_symbol == 'E') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENT;
        continue;
      }
      // Invalid symbols
      else if (isalpha(loaded_symbol) && loaded_symbol != 'e' &&
               loaded_symbol != 'E') {
        return SCANNER_ERR;
      }
      // Takes operators into account
      else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        token_ptr->type = TYPE_INT;
        errno = 0;
        char *end_ptr;
        token_ptr->att.integer = strtol(dynamic_string.string, &end_ptr, 10);
        if (errno == ERANGE || end_ptr == dynamic_string.string ||
            *end_ptr != '\0') {
          return SCANNER_ERR;
        }
        return EXIT_SUCCESS;
      }
      // Only accepts numbers, for example 2_2 but 2__2 is invalid
    case UNDERSCORE_INT:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = NUM_INT;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Accepts digit symbols (e.g. .2, 3.14) and standalone dot (.), but 2.e
      // is invalid
    case DOT:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENTIAL;
        continue;
      } else if (strcmp(dynamic_string.string, ".") == 0) {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        token_ptr->type = TYPE_DOT;
        return EXIT_SUCCESS;
      } else {
        return SCANNER_ERR;
      }
      // Decimal part of number
    case EXPONENTIAL:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      } else if (loaded_symbol == 'e' || loaded_symbol == 'E') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENT;
        continue;
      } else if (loaded_symbol == 'd' || loaded_symbol == 'D') {
        current_state = DOUBLE_SUFIX;
        continue;
      } else if (loaded_symbol == '_') {
        current_state = UNDERSCORE_EXP;
        continue;
      } else if (isalpha(loaded_symbol) && loaded_symbol != 'e' &&
                 loaded_symbol != 'E' && loaded_symbol != 'd' &&
                 loaded_symbol != 'D') {
        return SCANNER_ERR;
      }
      // Takes operators into account
      else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        token_ptr->type = TYPE_DOUBLE;
        char *end_ptr;
        errno = 0;
        token_ptr->att.decimal = strtod(dynamic_string.string, &end_ptr);
        if (errno == ERANGE || end_ptr == dynamic_string.string ||
            *end_ptr != '\0') {
          return SCANNER_ERR;
        }
        return EXIT_SUCCESS;
      }
      // Receiving an underscore during decimal part
    case UNDERSCORE_EXP:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENTIAL;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Receiving e or E in decimal part of number
    case EXPONENT:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = AFTER_EXP_NUM;
        continue;
      } else if (loaded_symbol == '+' || loaded_symbol == '-') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = SIGN_EXP;
        continue;
      } else if (loaded_symbol == 'd' || loaded_symbol == 'D') {
        current_state = DOUBLE_SUFIX;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // After exponent, only digits allowed after sign
    case SIGN_EXP:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = AFTER_EXP_NUM;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // State after receiving e or E in decimal part
    case AFTER_EXP_NUM:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      } else if (loaded_symbol == 'd' || loaded_symbol == 'D') {
        current_state = DOUBLE_SUFIX;
        continue;
      } else if (isalpha(loaded_symbol) && loaded_symbol != 'd' &&
                 loaded_symbol != 'D') {
        return SCANNER_ERR;
      } else if (loaded_symbol == '_') {
        current_state = UNDERSCORE_AFTER_EXP;
        continue;
      } else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        token_ptr->type = TYPE_DOUBLE;
        char *end_ptr;
        errno = 0;
        token_ptr->att.decimal = strtod(dynamic_string.string, &end_ptr);
        if (errno == ERANGE || end_ptr == dynamic_string.string ||
            *end_ptr != '\0') {
          return SCANNER_ERR;
        }
        return EXIT_SUCCESS;
      }
      // Underscore after EXPONENT (e or E)
    case UNDERSCORE_AFTER_EXP:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = AFTER_EXP_NUM;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Final state - double number ending with d or D, not appending due to
      // conversion
    case DOUBLE_SUFIX:
      if (isalpha(loaded_symbol) || isdigit(loaded_symbol) ||
          loaded_symbol == '_') {
        return SCANNER_ERR;
      } else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        token_ptr->type = TYPE_DOUBLE;
        char *end_ptr;
        errno = 0;
        token_ptr->att.decimal = strtod(dynamic_string.string, &end_ptr);
        if (errno == ERANGE || end_ptr == dynamic_string.string ||
            *end_ptr != '\0') {
          return SCANNER_ERR;
        }
        return EXIT_SUCCESS;
      }

      // String
      // Received 1st quotes
    case FIRST_QUOTES:
      if (loaded_symbol == '"') {
        current_state = SECOND_QUOTES;
        continue;
      }

      else if (loaded_symbol != '"' && loaded_symbol != '\\' &&
               loaded_symbol != '\n' && loaded_symbol != '\r' &&
               loaded_symbol != EOF && loaded_symbol >= ASCII_MIN_PRINTABLE) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = IN_STRING;
        continue;
      } else if (loaded_symbol == '\\') {
        current_state = ESCAPE;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Received 2nd quotes
    case SECOND_QUOTES:
      if (loaded_symbol == '"') {
        current_state = IN_MULTILINE_STRING;
        continue;
      } else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        if (create_token_str_attr(token_ptr, &dynamic_string, TYPE_STRING) !=
            EXIT_SUCCESS)
          return INTERN_ERR;
        return EXIT_SUCCESS;
      }
      // When inside a multiline string body state
    case IN_MULTILINE_STRING:
      if (loaded_symbol != '"' && loaded_symbol != EOF &&
          (loaded_symbol >= ASCII_MIN_PRINTABLE || loaded_symbol == '\n' ||
           loaded_symbol == '\t')) {
        if (loaded_symbol == '\n') {
          position_ptr->col = 0;
          position_ptr->row++;
        }
        append_char_dstring(&dynamic_string, (char)loaded_symbol);
        continue;
      } else if (loaded_symbol == '"') {
        current_state = FIRST_QUOTES_END;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Received 1st end quotes
    case FIRST_QUOTES_END:
      if (loaded_symbol == '"') {
        current_state = SECOND_QUOTES_END;
        continue;
      } else if (loaded_symbol != '"' && loaded_symbol != EOF &&
                 (loaded_symbol >= ASCII_MIN_PRINTABLE ||
                  loaded_symbol == '\n' || loaded_symbol == '\t')) {
        if (loaded_symbol == '\n') {
          position_ptr->col = 0;
          position_ptr->row++;
        }
        append_char_dstring(&dynamic_string, '"');
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = IN_MULTILINE_STRING;
        continue;
      } else {
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }

        append_char_dstring(&dynamic_string, '"');
        current_state = IN_MULTILINE_STRING;
        continue;
      }
      // Received 2nd end quotes
    case SECOND_QUOTES_END:
      if (loaded_symbol == '"') {
        current_state = MULTILINE_STRING_FINAL;
        continue;
      } else {
        append_char_dstring(&dynamic_string, '"');
        append_char_dstring(&dynamic_string, '"');
        if (loaded_symbol != EOF) {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
        current_state = IN_MULTILINE_STRING;
        continue;
      }
      // Final state for multiline string
    case MULTILINE_STRING_FINAL:

      if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
        position_ptr->col--;
      }
      if (create_token_str_attr(token_ptr, &dynamic_string, TYPE_STRING) !=
          EXIT_SUCCESS)
        return INTERN_ERR;
      return EXIT_SUCCESS;

      // When inside a string body state
    case IN_STRING:
      // If loaded symbol is a valid string symbol (and printable)
      if (loaded_symbol != '"' && loaded_symbol != '\\' &&
          loaded_symbol != '\n' && loaded_symbol != '\r' &&
          loaded_symbol != EOF && loaded_symbol >= ASCII_MIN_PRINTABLE) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      } else if (loaded_symbol == '"') {
        current_state = STRING_FINAL;
        continue;
      } else if (loaded_symbol == '\\') {
        current_state = ESCAPE;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // State for escape sequences - if correct sequence, append it to buffer
    case ESCAPE:
      if (loaded_symbol == '\\') {
        append_char_dstring(&dynamic_string, '\\');
        current_state = IN_STRING;
        continue;
      } else if (loaded_symbol == '"') {
        append_char_dstring(&dynamic_string, '"');
        current_state = IN_STRING;
        continue;
      } else if (loaded_symbol == 'n') {
        append_char_dstring(&dynamic_string, '\n');
        current_state = IN_STRING;
        continue;
      } else if (loaded_symbol == 'r') {
        append_char_dstring(&dynamic_string, '\r');
        current_state = IN_STRING;
        continue;
      } else if (loaded_symbol == 't') {
        append_char_dstring(&dynamic_string, '\t');
        current_state = IN_STRING;
        continue;
      } else {
        return SCANNER_ERR;
      }
      // Final state for one-line strings
    case STRING_FINAL:
      if (loaded_symbol != EOF) {
        {
          ungetc(loaded_symbol, stdin);
          position_ptr->col--;
        }
      }
      if (create_token_str_attr(token_ptr, &dynamic_string, TYPE_STRING) !=
          EXIT_SUCCESS)
        return INTERN_ERR;
      return EXIT_SUCCESS;

      // Comments
    case FIRST_SLASH:
      if (loaded_symbol == '/') {
        current_state = IN_ONELINE_COM;
        continue;
      }
      if (loaded_symbol == '*') {
        comment_depth = 1;
        comment_has_lf = false;
        current_state = IN_BLOCK_COM;
        continue;
      }
      if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
        position_ptr->col--;
      }
      at_line_start = false;
      current_number_of_spaces = 0;
      token_ptr->type = TYPE_DIV;
      return EXIT_SUCCESS;

    case IN_ONELINE_COM:
      if (loaded_symbol == '\n' || loaded_symbol == EOF) {
        position_ptr->col = 0;
        position_ptr->row++;

        // Line contains only the comment or inside parentheses
        if (paren_depth > 0)
          token_ptr->nl_before = true;
        if (at_line_start || paren_depth > 0) {
          at_line_start = true;
          current_number_of_spaces = 0;
          invalid_indent = false;
          after_comment = false;
          current_state = START;
          continue;
        }
        at_line_start = true;
        token_ptr->type = TYPE_LF;
        return EXIT_SUCCESS;
      } else {
        continue;
      }

      // Inside block comment
    case IN_BLOCK_COM:
      if (loaded_symbol == EOF)
        return SCANNER_ERR;
      if (loaded_symbol == '\n') {
        position_ptr->col = 0;
        position_ptr->row++;
        comment_has_lf = true;
      } else if (loaded_symbol == '*')
        current_state = BLOCK_COM_STAR;
      else if (loaded_symbol == '/')
        current_state = BLOCK_COM_SLASH;
      continue;

      // Asterisk inside block comment
    case BLOCK_COM_STAR:
      if (loaded_symbol == EOF)
        return SCANNER_ERR;
      if (loaded_symbol == '/') {
        comment_depth--;
        if (comment_depth > 0) {
          current_state = IN_BLOCK_COM;
        } else if (comment_has_lf) {
          current_state = BLOCK_COM_END;
        } else {
          current_state = START;
        }
        continue;
      }

      if (loaded_symbol == '\n') {
        position_ptr->col = 0;
        position_ptr->row++;
        comment_has_lf = true;
      }
      if (loaded_symbol != '*')
        current_state = IN_BLOCK_COM;
      continue;

      // Slash inside block comment
    case BLOCK_COM_SLASH:
      if (loaded_symbol == EOF)
        return SCANNER_ERR;
      if (loaded_symbol == '*') {
        comment_depth++;
        current_state = IN_BLOCK_COM;
        continue;
      }
      if (loaded_symbol == '\n') {
        position_ptr->col = 0;
        position_ptr->row++;
        comment_has_lf = true;
      }
      if (loaded_symbol != '/')
        current_state = IN_BLOCK_COM;
      continue;

    case BLOCK_COM_END:
      if (loaded_symbol == ' ' || loaded_symbol == '\t')
        continue;
      if (loaded_symbol == '\n' || loaded_symbol == EOF) {
        position_ptr->col = 0;
        position_ptr->row++;
        
        if (paren_depth > 0)
          token_ptr->nl_before = true;
        if (at_line_start || paren_depth > 0) {
          at_line_start = true;
          current_number_of_spaces = 0;
          invalid_indent = false;
          after_comment = false;
          current_state = START;
          continue;
        }
        at_line_start = true;
        token_ptr->type = TYPE_LF;
        return EXIT_SUCCESS;
      }
      return SCANNER_ERR;
    }
  }
}


/**
 * @file src/scanner.c
 * @brief Implementation of lexer
 * @author Ha Pham
 */

#include "scanner.h"
#include "error.h"
#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

int init_ht_keyword(htab_t *htab_ptr) {

  static Keyword keyword_array[KEYWORD_CNT] = {
      KEYWORD_DEF,    KEYWORD_DO,  KEYWORD_DOUBLE, KEYWORD_ELSE,   KEYWORD_IF,
      KEYWORD_IMPORT, KEYWORD_INT, KEYWORD_RETURN, KEYWORD_STRING, KEYWORD_THEN,
      KEYWORD_UNIT,   KEYWORD_VAL, KEYWORD_VAR,    KEYWORD_WHILE};

  static htab_key_t keyword_keys[KEYWORD_CNT] = {
      "def",    "do",     "Double", "else", "if",  "import", "Int",
      "return", "String", "then",   "Unit", "val", "var",    "while"};

  htab_pair_t insert_pair;

  for (int pair = 0; pair < KEYWORD_CNT; pair++) {
    insert_pair.key = keyword_keys[pair];
    insert_pair.value = &keyword_array[pair];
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
  // Initialize hash_table for identifiers
  static htab_t *ht_identifiers = NULL;

  if (ht_identifiers == NULL) {
    ht_identifiers = htab_init(KEYWORD_CNT);
    if (ht_identifiers == NULL) {
      return SCANNER_ERR;
    }

    if (init_ht_keyword(ht_identifiers) == INTERN_ERR) {
      htab_destroy(ht_identifiers);
      return SCANNER_ERR;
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

  clear_dstring(&dynamic_string);

  State current_state = START;

  while (1) {
    int loaded_symbol = getchar();
    switch (current_state) {

    case START:
      // Skip spaces
      if (isspace(loaded_symbol) != 0) {
        continue;
        // EOF token
      } else if (loaded_symbol == EOF) {
        token_ptr->type = TYPE_EOF;
        return EXIT_SUCCESS;
        // Identifier
      } else if (loaded_symbol == '_' || isalpha(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = STATE_IDENTIFIER;
        continue;
      }
      // Number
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
      // String
      else if (loaded_symbol == '"') {
        current_state = FIRST_QUOTES;
        continue;
      }
      // Error
      else {
        return SCANNER_ERR;
      }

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
        if (loaded_symbol != EOF)
          ungetc(loaded_symbol, stdin);

        // Check if the string is a keyword
        htab_pair_t *ret_pair_ptr =
            htab_find(ht_identifiers, dynamic_string.string);
        if (ret_pair_ptr != NULL) {
          token_ptr->type = TYPE_KEYWORD;
          token_ptr->att.keyword = *(Keyword *)ret_pair_ptr->value;
          return EXIT_SUCCESS;
        }

        // If not a keyword -> identifier
        token_ptr->type = TYPE_IDENTIFIER;
        token_ptr->att.string = strdup(dynamic_string.string);
        if (token_ptr->att.string == NULL)
          return INTERN_ERR;

        return EXIT_SUCCESS;
      }
    case NUM_ZERO:
      if (loaded_symbol == '.') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = DOT;
        continue;
      } else if (loaded_symbol == 'e' || loaded_symbol == 'E') {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENT;
        continue;
      } else if (isdigit(loaded_symbol) || isalpha(loaded_symbol) ||
                 loaded_symbol == '_') {
        return SCANNER_ERR;
      } else {
        if (loaded_symbol != EOF)
          ungetc(loaded_symbol, stdin);
        token_ptr->att.integer = 0;
        token_ptr->type = TYPE_INT;
        return EXIT_SUCCESS;
      }
    case NUM_INT:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        continue;
      } else if (loaded_symbol == '_') {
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
      } else if (isalpha(loaded_symbol) && loaded_symbol != 'e' &&
                 loaded_symbol != 'E') {
        return SCANNER_ERR;
      } else {
        if (loaded_symbol != EOF)
          ungetc(loaded_symbol, stdin);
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
    case UNDERSCORE_INT:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = NUM_INT;
        continue;
      } else {
        return SCANNER_ERR;
      }
    case DOT:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENTIAL;
        continue;
      } else {
        return SCANNER_ERR;
      }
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
      } else {
        if (loaded_symbol != EOF)
          ungetc(loaded_symbol, stdin);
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
    case UNDERSCORE_EXP:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = EXPONENTIAL;
        continue;
      } else {
        return SCANNER_ERR;
      }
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
    case SIGN_EXP:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = AFTER_EXP_NUM;
        continue;
      } else {
        return SCANNER_ERR;
      }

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
        if (loaded_symbol != EOF)
          ungetc(loaded_symbol, stdin);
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
    case UNDERSCORE_AFTER_EXP:
      if (isdigit(loaded_symbol)) {
        append_char_dstring(&dynamic_string, loaded_symbol);
        current_state = AFTER_EXP_NUM;
        continue;
      } else {
        return SCANNER_ERR;
      }
    case DOUBLE_SUFIX:
      if (isalpha(loaded_symbol) || loaded_symbol == '_') {
        return SCANNER_ERR;
      } else {
        if (loaded_symbol != EOF)
          ungetc(loaded_symbol, stdin);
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
    case FIRST_QUOTES:
    if(loaded_symbol == '"')
    {
      current_state = SECOND_QUOTES;
      continue;
    }

    else if(loaded_symbol != '"' && loaded_symbol != '\\' &&
          loaded_symbol != '\n' && loaded_symbol != '\r' &&
          loaded_symbol != EOF && loaded_symbol >= ASCII_MIN_PRINTABLE)
    {
      append_char_dstring(&dynamic_string, loaded_symbol);
      current_state = IN_STRING;
      continue;
    }
    else if(loaded_symbol == '\\')
    {
      current_state = ESCAPE;
      continue;
    }
    else
    {
      return SCANNER_ERR;
    }
    
    case SECOND_QUOTES:
    if(loaded_symbol == '"')
    {
      current_state = IN_MULTILINE_STRING;
      continue;
    }
    else if(loaded_symbol == EOF || isspace(loaded_symbol))
    {
      if(loaded_symbol != EOF) ungetc(loaded_symbol, stdin);
      token_ptr->type = TYPE_STRING;
      token_ptr->att.string = strdup(dynamic_string.string);
        if (token_ptr->att.string == NULL) return INTERN_ERR;
        return EXIT_SUCCESS;
    }
    else
    {
      return SCANNER_ERR;
    }
    case IN_MULTILINE_STRING:
    if (loaded_symbol != '"' && loaded_symbol != EOF && (loaded_symbol >= 32 || loaded_symbol == '\n' || loaded_symbol == '\t'))
    {
      append_char_dstring(&dynamic_string, (char)loaded_symbol);
      continue;
    }
    else if(loaded_symbol == '"')
    {
      current_state = FIRST_QUOTES_END;
      continue;
    } 
    else
    {
      return SCANNER_ERR;
    }
    case FIRST_QUOTES_END:
    if(loaded_symbol == '"')
    {
      current_state = SECOND_QUOTES_END;
      continue;
    }
    else if(loaded_symbol != '"' && loaded_symbol != EOF && (loaded_symbol >= 32 || loaded_symbol == '\n' || loaded_symbol == '\t'))
    {
      current_state = IN_MULTILINE_STRING;
      continue;
    }
    else
    {
      return SCANNER_ERR;
    }
    case SECOND_QUOTES_END:
    if(loaded_symbol == '"')
    {
      current_state = MULTILINE_STRING_FINAL;
      continue;
    }
    else
    {
      return SCANNER_ERR;
    }
    case MULTILINE_STRING_FINAL:
       if(loaded_symbol == EOF || isspace(loaded_symbol)){
        if(loaded_symbol != EOF) ungetc(loaded_symbol, stdin);
        token_ptr->type = TYPE_STRING;
        token_ptr->att.string = strdup(dynamic_string.string);
        if (token_ptr->att.string == NULL) return INTERN_ERR;
        return EXIT_SUCCESS;
       }
       else
       {
        return SCANNER_ERR;
       }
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
    case STRING_FINAL:
    if (loaded_symbol != EOF) {
        ungetc(loaded_symbol, stdin);
      }
      token_ptr->type = TYPE_STRING;
      token_ptr->att.string = strdup(dynamic_string.string);
      if (token_ptr->att.string == NULL) return INTERN_ERR;
      return EXIT_SUCCESS;
    }
  }
}

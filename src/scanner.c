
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

int init_ht_keyword(htab_t* htab_ptr)
{

static Keyword keyword_array[KEYWORD_CNT] = {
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
    KEYWORD_WHILE
};

static htab_key_t keyword_keys[KEYWORD_CNT] = {
    "def",
    "do",
    "Double",
    "else",
    "if",
    "import",
    "Int",
    "return",
    "String",
    "then",
    "Unit",
    "val",
    "var",
    "while"
};
    
    htab_pair_t insert_pair;

    for(int pair = 0; pair < KEYWORD_CNT; pair++)
    {
        insert_pair.key = keyword_keys[pair];
        insert_pair.value = &keyword_array[pair];
        if(htab_insert(htab_ptr,insert_pair, KEYWORD_SIZE) == false)
        {
            fprintf(stderr, "Could not insert key: %s\n", insert_pair.key);
            return INTERN_ERR;
        }
    }
    return EXIT_SUCCESS;
}

int
get_next_token (token_t *token_ptr)
{
    //Check for NULL
  if (token_ptr == NULL)
    {
      fprintf (stderr, "Passed NULL into %s\n", __FUNCTION__);
      return (INTERN_ERR);
    }
    //Initialize hash_table for identifiers
    static htab_t* ht_identifiers = NULL;
    
    if(ht_identifiers == NULL)
    {
        ht_identifiers = htab_init(KEYWORD_CNT);
        if(ht_identifiers == NULL)
        {
            return SCANNER_ERR;
        }

        if(init_ht_keyword(ht_identifiers) == INTERN_ERR)
        {
            htab_destroy(ht_identifiers);
            return SCANNER_ERR;
        }
    }

    
    //Initialize dynamic buffer
  static dstring_t dynamic_string;
  static bool dstring_initialized = false;
  if (dstring_initialized == false)
    {
      if (init_dstring (&dynamic_string) == INTERN_ERR)
        return INTERN_ERR;
      dstring_initialized = true;
    }

  clear_dstring (&dynamic_string);

  State current_state = START;

  while (1)
    {
      int loaded_char = getchar ();
      switch (current_state)
        {

        case START:
          if (isspace (loaded_char) != 0)
            {
              continue;
            }
          else if (loaded_char == EOF)
            {
              token_ptr->type = TYPE_EOF;
              return EXIT_SUCCESS;
            }
          else if (loaded_char == '_' || isalpha (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = STATE_IDENTIFIER;
              continue;
            }

          // Number literals
          else if (loaded_char == '0')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = NUM_ZERO;
              continue;
            }
          else if (isdigit (loaded_char) && loaded_char != '0')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = NUM_INT;
              continue;
            }
          else if (loaded_char == '.')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = DOT;
              continue;
            }
          else
            return SCANNER_ERR;
        case STATE_IDENTIFIER:
          if (isalpha (loaded_char) || isdigit (loaded_char)
              || loaded_char == '_')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              continue;
            }
          else
            {

              if (loaded_char != EOF)
                ungetc (loaded_char, stdin);
                
                htab_pair_t* ret_pair_ptr = htab_find(ht_identifiers, dynamic_string.string);
                if(ret_pair_ptr != NULL)
                {
                    token_ptr->type = TYPE_KEYWORD;
                    token_ptr->att.keyword = *(Keyword *)ret_pair_ptr->value;
                    return EXIT_SUCCESS;
                }
                token_ptr->type = TYPE_IDENTIFIER;
                token_ptr->att.string = strdup(dynamic_string.string);
                if (token_ptr->att.string == NULL) return INTERN_ERR;

              return EXIT_SUCCESS;
            }
        case NUM_ZERO:
          if (loaded_char == '.')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = DOT;
              continue;
            }
          else if (loaded_char == 'e' || loaded_char == 'E')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = EXPONENT;
              continue;
            }
          else if (isdigit (loaded_char) || isalpha (loaded_char)
                   || loaded_char == '_')
            {
              return SCANNER_ERR;
            }
          else
            {
              if (loaded_char != EOF)
                ungetc (loaded_char, stdin);
              token_ptr->att.integer = 0;
              token_ptr->type = TYPE_INT;
              return EXIT_SUCCESS;
            }
        case NUM_INT:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              continue;
            }
          else if (loaded_char == '_')
            {
              current_state = UNDERSCORE_INT;
              continue;
            }
          else if (loaded_char == '.')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = DOT;
              continue;
            }
          else if (loaded_char == 'e' || loaded_char == 'E')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = EXPONENT;
              continue;
            }
          else if (isalpha (loaded_char) && loaded_char != 'e'
                   && loaded_char != 'E')
            {
              return SCANNER_ERR;
            }
          else
            {
              if (loaded_char != EOF)
                ungetc (loaded_char, stdin);
              token_ptr->type = TYPE_INT;
              errno = 0;
              char *end_ptr;
              token_ptr->att.integer
                  = strtol (dynamic_string.string, &end_ptr, 10);
              if (errno == ERANGE || end_ptr == dynamic_string.string
                  || *end_ptr != '\0')
                {
                  return SCANNER_ERR;
                }
              return EXIT_SUCCESS;
            }
        case UNDERSCORE_INT:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = NUM_INT;
              continue;
            }
          else
            {
              return SCANNER_ERR;
            }
        case DOT:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = EXPONENTIAL;
              continue;
            }
          else
            {
              return SCANNER_ERR;
            }
        case EXPONENTIAL:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              continue;
            }
          else if (loaded_char == 'e' || loaded_char == 'E')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = EXPONENT;
              continue;
            }
          else if (loaded_char == 'd' || loaded_char == 'D')
            {
              current_state = DOUBLE_SUFIX;
              continue;
            }
          else if (loaded_char == '_')
            {
              current_state = UNDERSCORE_EXP;
              continue;
            }
          else if (isalpha (loaded_char) && loaded_char != 'e'
                   && loaded_char != 'E' && loaded_char != 'd'
                   && loaded_char != 'D')
            {
              return SCANNER_ERR;
            }
          else
            {
              if (loaded_char != EOF)
                ungetc (loaded_char, stdin);
              token_ptr->type = TYPE_DOUBLE;
              char *end_ptr;
              errno = 0;
              token_ptr->att.decimal
                  = strtod (dynamic_string.string, &end_ptr);
              if (errno == ERANGE || end_ptr == dynamic_string.string
                  || *end_ptr != '\0')
                {
                  return SCANNER_ERR;
                }
              return EXIT_SUCCESS;
            }
        case UNDERSCORE_EXP:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = EXPONENTIAL;
              continue;
            }
          else
            {
              return SCANNER_ERR;
            }
        case EXPONENT:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = AFTER_EXP_NUM;
              continue;
            }
          else if (loaded_char == '+' || loaded_char == '-')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = SIGN_EXP;
              continue;
            }
          else if (loaded_char == 'd' || loaded_char == 'D')
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = DOUBLE_SUFIX;
              continue;
            }
          else
            {
              return SCANNER_ERR;
            }
        case SIGN_EXP:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = AFTER_EXP_NUM;
              continue;
            }
          else
            {
              return SCANNER_ERR;
            }

        case AFTER_EXP_NUM:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              continue;
            }
          else if (loaded_char == 'd' || loaded_char == 'D')
            {
              current_state = DOUBLE_SUFIX;
              continue;
            }
          else if (isalpha (loaded_char) && loaded_char != 'd'
                   && loaded_char != 'D')
            {
              return SCANNER_ERR;
            }
          else if (loaded_char == '_')
            {
              current_state = UNDERSCORE_AFTER_EXP;
              continue;
            }
          else
            {
              if (loaded_char != EOF)
                ungetc (loaded_char, stdin);
              token_ptr->type = TYPE_DOUBLE;
              char *end_ptr;
              errno = 0;
              token_ptr->att.decimal
                  = strtod (dynamic_string.string, &end_ptr);
              if (errno == ERANGE || end_ptr == dynamic_string.string
                  || *end_ptr != '\0')
                {
                  return SCANNER_ERR;
                }
              return EXIT_SUCCESS;
            }
        case UNDERSCORE_AFTER_EXP:
          if (isdigit (loaded_char))
            {
              append_char_dstring (&dynamic_string, loaded_char);
              current_state = AFTER_EXP_NUM;
              continue;
            }
          else
            {
              return SCANNER_ERR;
            }
        case DOUBLE_SUFIX:
          if (isalpha (loaded_char) || loaded_char == '_')
            {
              return SCANNER_ERR;
            }
          else
            {
              if (loaded_char != EOF)
                ungetc (loaded_char, stdin);
              token_ptr->type = TYPE_DOUBLE;
              char *end_ptr;
              errno = 0;
              token_ptr->att.decimal
                  = strtod (dynamic_string.string, &end_ptr);
              if (errno == ERANGE || end_ptr == dynamic_string.string
                  || *end_ptr != '\0')
                {
                  return SCANNER_ERR;
                }
              return EXIT_SUCCESS;
            }
        }
    }
}

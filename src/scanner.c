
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

int
get_next_token (token_t *token_ptr)
{
  if (token_ptr == NULL)
    {
      fprintf (stderr, "Passed NULL into %s\n", __FUNCTION__);
      return (INTERN_ERR);
    }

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

              if (init_dstring (&token_ptr->att.string) != 0)
                return INTERN_ERR;

              if (cpy_const_dstring (&dynamic_string, &token_ptr->att.string)
                  != 0)
                return INTERN_ERR;

              token_ptr->type = TYPE_IDENTIFIER;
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

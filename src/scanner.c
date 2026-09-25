/**
 * @file src/scanner.c
 * @brief Implementation of lexer
 * @author Ha Pham
 */

#include "scanner.h"
#include "error.h"
#include <ctype.h>
#include <stdlib.h>
#include <stdbool.h>
int get_next_token(token_t* token_ptr)
{
    if(token_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        return (INTERN_ERR);
    }

    State current_state =  START;

    static dstring_t dynamic_string;
    static bool dstring_initialized = false;
    if(dstring_initialized == false)
    {
        if(init_dstring(&dynamic_string) == INTERN_ERR)return INTERN_ERR;
        dstring_initialized = true;
    }
    clear_dstring(&dynamic_string);
    while(1)
    {
        int loaded_char = getchar();
        switch(current_state)
        {
            
            case START:
                if(isspace(loaded_char) != 0)
                {
                    continue;
                }
                else if(loaded_char == EOF)
                {
                    token_ptr->type = TYPE_EOF;
                    return EXIT_SUCCESS;
                }
                else if(loaded_char == '_' || isalpha(loaded_char))
                {
                    append_char_dstring(&dynamic_string,loaded_char);
                    current_state = STATE_IDENTIFIER;
                    continue;
                }
                else return SCANNER_ERR;
                break;
            case STATE_IDENTIFIER:
                if(isalpha(loaded_char) || isdigit(loaded_char) || loaded_char == '_')
                {
                    append_char_dstring(&dynamic_string, loaded_char);
                    continue;
                }
                else
                {
                    if(loaded_char != EOF)ungetc(loaded_char, stdin);
                    
                    if(cpy_const_dstring(&dynamic_string, &token_ptr->att.string) != 0)return INTERN_ERR;

                    token_ptr->type = TYPE_IDENTIFIER;
                    return EXIT_SUCCESS;
                }
            break;

        }
    }
}


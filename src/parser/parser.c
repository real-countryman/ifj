// authors: Marek Ivan, Dávid Novák

// Rules:
/**
 * import -> KEYWORD_IMPORT TYPE_STRING(ifj26) TYPE_DOT TYPE_MUL TYPE_LF
 * def_or_main
 *
 * def_or_main -> TYPE_AT KEYWORD_STRING(main) KEYWORD_DEF subprogram |
 * KEYWORD_DEF def_function
 *
 * def_function -> TYPE_IDENTIFIER parentheses TYPE_COLON type
 * TYPE_ASSIGN expression
 *
 * parentheses -> TYPE_LPAREN parameters TYPE_RPAREN
 * parentheses | TYPE_COLON
 *
 * parameters -> TYPE_IDENTIFIER TYPE_COLON type comma
 * | TYPE_RPAREN
 *
 * comma -> TYPE_SEPERATOR parameters | TYPE_RPAREN
 *
 * type -> KEYWORD_INT | KEYWORD_DOUBLE | KEYWORD_STRING | KEYWORD_UNIT |
 * TYPE_IDENTIFIER
 *
 * for_loop -> KEYWORD_FOR TYPE_IDENTIFIER TYPE_ARROW TYPE_INT
 * TYPE_STRING(to) TYPE_INT TYPE_STRING(by) TYPE_INT KEYWORD_DO TYPE_LF
 * TYPE_INDENT subprogram
 *
 * subprogram -> func_call | var_definition| val_definition | for_loop |
 * if_statement | while_loop
 *
 * expression -> TYPE_INTEGER expr_op | TYPE_DOUBLE expr_op | TYPE_STRING
 * expr_op | TYPE_IDENTIFIER expr_op | TYPE_LPAREN expression TYPE_RPAREN
 * expr_op
 *
 * // add boolean operators. +,-,*,/,||... should be a NON_TERMINAL for simplicity
 * expr_op -> TYPE_PLUS expression | TYPE_MINUS expression | TYPE_MUL expression
 * | TYPE_DIV expression | TYPE_RPAREN | TYPE_LF
 *
 * function_call -> TYPE_ID TYPE_LPAREN argument_list TYPE_RPAREN
 *
 * argument_list -> TYPE_INT expression argument_tail | TYPE_DOUBLE expression
 * argument_tail | TYPE_STRING expression argument_tail | TYPE_IDENTIFIER
 * expression argument_tail | TYPE_LPAREN expression argument_tail | TYPE_RPAREN
 *
 * var_definition -> KEYWORD_VAR TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN expression      
 * val_definition -> KEYWORD_VAL TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN expression
 * var_val_ids -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 * 
 * while_loop -> 
 * 
 * 
 * 
 */

#include "../error.h"
#include "../scanner.h"
#include "parser_p.h"
#include "parser_utils.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

static token_t next_token;

static void syntax_error(const char *msg) {
  source_pos *pos = get_source_pos();
  fprintf(stderr, "Syntax error at %u:%u: %s\n", pos->row, pos->col, msg);
  exit(SYNTAX_ERR);
}

static int match(TokenTypeKeyword token) {
  if (token == next_token.type) {

    // todo: don't exit right away, write out every error
    if (get_next_token(&next_token) != EXIT_SUCCESS) {
      exit(SCANNER_ERR);
    };

    return EXIT_SUCCESS;
  }
  exit(SYNTAX_ERR);
}

// clang-format off
RULE(import, 
    CASE(
        KEYWORD_IMPORT,

        TERMINAL(KEYWORD_IMPORT);
        TERMINAL_STRING("ifj26"); 
        TERMINAL(TYPE_DOT); 
        TERMINAL(TYPE_MUL);
        TERMINAL(TYPE_LF); 
        NON_TERMINAL(def_or_main);
        )
    )

RULE(def_or_main,
    CASE(
        TYPE_AT,

        TERMINAL(TYPE_AT);
        TERMINAL_STRING("main");
        TERMINAL(KEYWORD_DEF);
        NON_TERMINAL(def_function);
        )

    CASE(
        KEYWORD_DEF,

        TERMINAL(KEYWORD_DEF);
        NON_TERMINAL(def_function);
        )
    )

RULE(def_function,
    CASE(
        TYPE_IDENTIFIER,

        TERMINAL(TYPE_IDENTIFIER);
        NON_TERMINAL(parentheses); 
        TERMINAL(TYPE_COLON); 
        NON_TERMINAL(type);
        TERMINAL(TYPE_ASSIGN); 
        NON_TERMINAL(expression);
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(subprogram);
        TERMINAL(TYPE_DEDENT);
        NON_TERMINAL(def_or_main);
        )
    )

RULE(function_call,
        CASE(
            TYPE_IDENTIFIER,

            TERMINAL(TYPE_IDENTIFIER);
            TERMINAL(TYPE_LPAREN);
            NON_TERMINAL(argument_list);
            TERMINAL(TYPE_RPAREN);
        )
    )

RULE(argument_list,
        CASE(
            TYPE_INT,
            NON_TERMINAL(expression);       
            NON_TERMINAL(argument_tail);   
        )
        CASE(
            TYPE_DOUBLE,
            NON_TERMINAL(expression);
            NON_TERMINAL(argument_tail);
        )
        CASE(
            TYPE_STRING,
            NON_TERMINAL(expression);
            NON_TERMINAL(argument_tail);
        )
        CASE(
            TYPE_IDENTIFIER,
            NON_TERMINAL(expression);
            NON_TERMINAL(argument_tail);
        )
        CASE(
            TYPE_LPAREN,
            NON_TERMINAL(expression);
            NON_TERMINAL(argument_tail);
        )
        
        CASE(
            TYPE_RPAREN
            
        )
    )   

RULE(argument_tail,
        CASE(
            TYPE_SEPERATOR,
            TERMINAL(TYPE_SEPERATOR);
            NON_TERMINAL(expression);
            NON_TERMINAL(argument_list);
        )
        CASE(
            TYPE_RPAREN
            
        )
    )

RULE(parentheses, 
    CASE(
        TYPE_LPAREN,

        TERMINAL(TYPE_LPAREN);
        NON_TERMINAL(parameters); 
        TERMINAL(TYPE_RPAREN);
        NON_TERMINAL(parentheses);
        ) 

    CASE(
        TYPE_COLON // epsilon rule
        )
    )

RULE(parameters, 
    CASE(
        TYPE_IDENTIFIER,

        TERMINAL(TYPE_IDENTIFIER);
        TERMINAL(TYPE_COLON); 
        NON_TERMINAL(type);
        NON_TERMINAL(comma);
        ) 
    CASE(
        TYPE_RPAREN
        )
    )

RULE(type, 
    CASE(KEYWORD_INT,

        TERMINAL(KEYWORD_INT);
        ) 
        
    CASE(KEYWORD_STRING,

        TERMINAL(KEYWORD_STRING);
        )
        
    CASE(KEYWORD_BOOLEAN,

        TERMINAL(KEYWORD_BOOLEAN);
        )

    CASE(KEYWORD_DOUBLE,

        TERMINAL(KEYWORD_DOUBLE);
        )

    CASE(KEYWORD_UNIT,

        TERMINAL(KEYWORD_UNIT);
        )
    )

RULE(comma, 
    CASE(
        TYPE_SEPERATOR,

        TERMINAL(TYPE_SEPERATOR);
        NON_TERMINAL(parameters);
        )

    CASE(
        TYPE_RPAREN,

        TERMINAL(TYPE_RPAREN);
        )
    )

RULE(for_loop, 
    CASE(
        KEYWORD_FOR,

        TERMINAL(KEYWORD_FOR);
        TERMINAL(TYPE_IDENTIFIER); 
        TERMINAL(TYPE_ARROW); 
        TERMINAL(TYPE_INT); // should be expression_or_id
        TERMINAL_STRING("to");
        TERMINAL(TYPE_INT); // expression or id
        TERMINAL_STRING("by");
        TERMINAL(TYPE_INT); // expression or id
        TERMINAL(KEYWORD_DO); 
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT); 
        NON_TERMINAL(subprogram);
        )
    // another case for multiline for
    )

RULE(subprogram, 
    CASE(
        TYPE_IDENTIFIER,

        NON_TERMINAL(function_call);
        ) 

    CASE(
        KEYWORD_VAR,

        NON_TERMINAL(var_definition);
        )

    CASE(
        KEYWORD_VAL,

        NON_TERMINAL(val_definition);
        )

    CASE(
        KEYWORD_FOR,

        NON_TERMINAL(for_loop);
        )

    CASE(
        KEYWORD_IF,

        NON_TERMINAL(if_statement);
        )

    CASE(
        KEYWORD_WHILE,

        NON_TERMINAL(while_loop);
        )
    )

RULE(expression, 
        CASE(
            TYPE_INT,
            TERMINAL(TYPE_INT);
            NON_TERMINAL(expr_op);
        )
        CASE(
            TYPE_DOUBLE,
            TERMINAL(TYPE_DOUBLE);
            NON_TERMINAL(expr_op);
        )
        CASE(
            TYPE_STRING,
            TERMINAL(TYPE_STRING);
            NON_TERMINAL(expr_op);
        )
        CASE(
            TYPE_IDENTIFIER,
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(expr_op);
        )
        CASE(
            TYPE_LPAREN,
            TERMINAL(TYPE_LPAREN);
            NON_TERMINAL(expression);
            TERMINAL(TYPE_RPAREN);
            NON_TERMINAL(expr_op); 
        )
        CASE(
            KEYWORD_IF,

            NON_TERMINAL(if_statement);
        )
        CASE(
            TYPE_LF,
        )
)

RULE(expr_op,
        CASE(
            TYPE_PLUS, 
            TERMINAL(TYPE_PLUS);
            NON_TERMINAL(expression); 
        )
        CASE(
            TYPE_MINUS,
            TERMINAL(TYPE_MINUS);
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_MUL,
            TERMINAL(TYPE_MUL);
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_DIV,
            TERMINAL(TYPE_DIV);
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_LT, 
            
            TERMINAL(TYPE_LT); 
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_LEQ, 
            
            TERMINAL(TYPE_LEQ); 
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_GT, 
            
            TERMINAL(TYPE_GT); 
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_GEQ, 
            
            TERMINAL(TYPE_GEQ); 
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_EQ, 
            
            TERMINAL(TYPE_EQ); 
            NON_TERMINAL(expression);
        )
        CASE(
            TYPE_NEQ, 
            
            TERMINAL(TYPE_NEQ); 
            NON_TERMINAL(expression);
        )
        CASE(TYPE_RPAREN,)
        CASE(TYPE_LF,)
        CASE(TYPE_SEPERATOR,)
    )

RULE(if_statement,
        CASE(
            KEYWORD_IF,

            TERMINAL(KEYWORD_IF);
            NON_TERMINAL(expression);
            TERMINAL(KEYWORD_THEN);
            NON_TERMINAL(if_body);
            TERMINAL(KEYWORD_ELSE);
            NON_TERMINAL(if_body);
        )
    )

RULE(if_body,
    
    CASE(
        TYPE_INT,
        NON_TERMINAL(expression);
    )
    CASE(
        TYPE_DOUBLE,
        NON_TERMINAL(expression);
    )
    CASE(
        TYPE_STRING,
        NON_TERMINAL(expression);
    )
    CASE(
        TYPE_IDENTIFIER,
        NON_TERMINAL(expression);
    )
    CASE(
        TYPE_LPAREN,
        NON_TERMINAL(expression);
    )
    
    CASE(
        TYPE_LF,
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(subprogram); 
        TERMINAL(TYPE_DEDENT);
    )
)

RULE(var_definition,
        CASE(
            KEYWORD_VAR,

            TERMINAL(KEYWORD_VAR);
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(var_val_ids);
            TERMINAL(TYPE_ASSIGN);
            NON_TERMINAL(expression);
        )
    )

RULE(val_definition,
        CASE(
            KEYWORD_VAL,

            TERMINAL(KEYWORD_VAL);
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(var_val_ids);
            TERMINAL(TYPE_ASSIGN);
            NON_TERMINAL(expression);
        )
    )

RULE(var_val_ids,
        CASE(
            TYPE_COLON,

            TERMINAL(TYPE_COLON);
            NON_TERMINAL(type);
        )
        CASE(
            TYPE_ASSIGN
        )
    )

RULE(while_loop,
        CASE(
            KEYWORD_WHILE,

            TERMINAL(KEYWORD_WHILE);
            NON_TERMINAL(expression);
            TERMINAL(KEYWORD_DO);
            TERMINAL(TYPE_LF);
            TERMINAL(TYPE_INDENT);
            NON_TERMINAL(subprogram);
        )

    )
    
// clang-format on

// todo: don't exit right away!
int parse() {
  if (get_next_token(&next_token) != EXIT_SUCCESS) {
    exit(SCANNER_ERR);
  };

  parse_import();

  return EXIT_SUCCESS;
}

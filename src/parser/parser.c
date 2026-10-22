// authors: Marek Ivan, Dávid Novák

// Rules:
/**
 * prolog -> KEYWORD_IMPORT TYPE_IDENTIFIER("ifj26") TYPE_DOT TYPE_MUL TYPE_LF
 * def_or_main
 *
 * ---------------------------------------------------------------------
 *
 * // todo | type
 * def_or_main -> def_main | def_non_main
 *
 * // number of parameters handles semantic analyzer
 * def_main -> TYPE_AT TYPE_IDENTIFIER("main") lf_or_def
 *
 * lf_or_def -> TYPE_LF def_non_main | def_non_main
 *
 * def_non_main -> KEYWORD_DEF TYPE_IDENTIFIER parentheses omit_return_type
 * TYPE_ASSIGN block_or_oneline
 *
 * omit_return_type -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 *
 * ---------------------------------------------------------------------
 *
 * parentheses -> TYPE_LPAREN parameters TYPE_RPAREN parentheses_or_eps
 *
 * parentheses_or_eps -> parentheses | epsilon(TYPE_COLON) |
 *                    epsilon(TYPE_ASSIGN) // return type ommited
 *
 * parameters -> TYPE_IDENTIFIER TYPE_COLON type comma | epsilon(TYPE_RPAREN)
 *
 * // todo def(x, newline_y, newline_z,)
 * comma -> TYPE_SEPERATOR parameters | epsilon(TYPE_RPAREN)
 *
 * block_or_oneline -> TYPE_LF block | expression
 *
 * ---------------------------------------------------------------------
 *
 * type -> KEYWORD_INT | KEYWORD_DOUBLE | KEYWORD_STRING | KEYWORD_UNIT |
 *
 * for_loop -> KEYWORD_FOR TYPE_IDENTIFIER TYPE_ARROW TYPE_IDENTIFIER
 * TYPE_IDENTIFIER("to") expression TYPE_IDENTIFIER("by") expression KEYWORD_DO
 * TYPE_LF TYPE_INDENT block
 *
 * block -> function_call | var_definition | val_definition | for_loop |
 * if_statement | while_loop
 *
 * block_tail -> TYPE_LF block | TYPE_SEMICOLON block | epsilon(TYPE_DEDENT)
 *
 * expression -> TYPE_INTEGER expr_op | TYPE_DOUBLE expr_op | TYPE_STRING
 * expr_op | TYPE_IDENTIFIER expr_op | TYPE_LPAREN expression TYPE_RPAREN
 * expr_op | TYPE_LPAREN TYPE_RPAREN expr_op | function_call expr_op |
 * epsilon(TYPE_LF)
 *
 * // add boolean operators. +,-,*,/,||... should be a NON_TERMINAL for
 * // simplicity
 * expr_op -> TYPE_PLUS expression | TYPE_MINUS expression | TYPE_MUL
 *            expression | TYPE_DIV expression | TYPE_LT expression | TYPE_LEQ
 *            expression | TYPE_GT expression | TYPE_GEQ expression | TYPE_EQ
 *            expression | TYPE_NEQ expression | epxilon(TYPE_RPAREN) |
 *            epsilon(TYPE_LF) | epsilon(TYPE_SEPARATOR)
 *
 * function_call -> TYPE_IDENTIFIER TYPE_LPAREN argument_list TYPE_RPAREN
 *
 * argument_list -> expression argument_tail | epsilon(TYPE_RPAREN)
 *
 * argument_tail -> TYPE_SEPARATOR expression argument_list |
 * epsilon(TYPE_RPAREN)
 *
 * var_definition -> KEYWORD_VAR TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 * expression val_definition -> KEYWORD_VAL TYPE_IDENTIFIER var_val_ids
 * TYPE_ASSIGN expression var_val_ids -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 *
 * if_statement -> KEYWORD_IF expression KEYWORD_THEN if_body KEYWORD_ELSE
 * if_body
 *
 * if_body -> expression | TYPE_LF TYPE_INDENT block TYPE_DEDENT
 *
 * // refactor
 * var_definition -> KEYWORD_VAR TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 * expression
 *
 * val_definition -> KEYWORD_VAL TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 * expression
 *
 * var_val_ids -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 *
 * while_loop -> KEYWORD_WHILE expression KEYWORD_DO TYPE_LF TYPE_INDENT block
 *
 */

#include "../error.h"
#include "../scanner.h"
#include "parser_p.h"
#include "parser_utils.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

token_t next_token; // extern global variable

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
RULE_NO_CASES(prolog,
    TERMINAL(KEYWORD_IMPORT);
    TERMINAL_IDENTIFIER("ifj26");
    TERMINAL(TYPE_DOT);
    TERMINAL(TYPE_MUL);
    TERMINAL(TYPE_LF);
    NON_TERMINAL(def_or_main);
)

RULE(def_or_main, 
    CASE(
        TYPE_AT,

        NON_TERMINAL(def_main);
        NON_TERMINAL(def_or_main);
        )

    CASE(
        KEYWORD_DEF,

        NON_TERMINAL(def_non_main);
        NON_TERMINAL(def_or_main);
    )
    CASE(
        TYPE_LF,

        TERMINAL(TYPE_LF);
        NON_TERMINAL(def_or_main);
    )
    CASE(
        TYPE_EOF,
    )
)

RULE_NO_CASES(def_main,
    TERMINAL(TYPE_AT);
    TERMINAL_IDENTIFIER("main");
    NON_TERMINAL(lf_or_def);
)

RULE(lf_or_def,
    CASE(
        TYPE_LF,

        TERMINAL(TYPE_LF);
        NON_TERMINAL(def_non_main);
    )

    CASE(
        KEYWORD_DEF,

        NON_TERMINAL(def_non_main);
    )
)

RULE_NO_CASES(def_non_main,
    TERMINAL(KEYWORD_DEF);
    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(parentheses);
    NON_TERMINAL(omit_return_type);
    TERMINAL(TYPE_ASSIGN);
    NON_TERMINAL(block_or_oneline);
    
)

RULE(omit_return_type,
    CASE(
        TYPE_COLON,

        TERMINAL(TYPE_COLON);
        NON_TERMINAL(type);
    )

    CASE(
        TYPE_ASSIGN
    )
)

RULE_NO_CASES(parentheses, 
    TERMINAL(TYPE_LPAREN);
    NON_TERMINAL(parameters); 
    TERMINAL(TYPE_RPAREN);
    NON_TERMINAL(parentheses_or_eps);
)

RULE_NO_CASES(call_args,
    TERMINAL(TYPE_LPAREN);
    NON_TERMINAL(argument_list);
    TERMINAL(TYPE_RPAREN);
)

RULE(parentheses_or_eps,
    CASE(
        TYPE_LPAREN,
        
        NON_TERMINAL(parentheses);
    )

    CASE(
        TYPE_COLON // eps rule
    )

    CASE(
        TYPE_ASSIGN // return type omited
    )
)

// we do not implement LIST for now
RULE(type, 
    CASE(
        KEYWORD_INT,

        TERMINAL(KEYWORD_INT);
        ) 
        
    CASE(
        KEYWORD_STRING,

        TERMINAL(KEYWORD_STRING);
        )

    CASE(
        KEYWORD_DOUBLE,

        TERMINAL(KEYWORD_DOUBLE);
        )

    CASE(
        KEYWORD_UNIT,

        TERMINAL(KEYWORD_UNIT);
        )

    CASE(
        KEYWORD_BOOLEAN,

        TERMINAL(KEYWORD_BOOLEAN);
    )
)

RULE(block_or_oneline,
    CASE(
        TYPE_LF,

        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(block);
    )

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
        TYPE_MINUS,
        NON_TERMINAL(expression);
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
            NON_TERMINAL(argument_tail);
        )
        CASE(
            TYPE_RPAREN
            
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

RULE(comma, 
    CASE(
        TYPE_SEPERATOR,

        TERMINAL(TYPE_SEPERATOR);
        NON_TERMINAL(parameters);
        )

    CASE(
        TYPE_RPAREN,
        )
    )

RULE(for_loop, 
    CASE(
        KEYWORD_FOR,

        TERMINAL(KEYWORD_FOR);
        TERMINAL(TYPE_IDENTIFIER); 
        TERMINAL(TYPE_ARROW); 
        TERMINAL(TYPE_IDENTIFIER);
        TERMINAL_IDENTIFIER("to");
        NON_TERMINAL(expression);
        TERMINAL_IDENTIFIER("by");
        NON_TERMINAL(expression);
        TERMINAL(KEYWORD_DO); 
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT); 
        NON_TERMINAL(block);
        )
    // another case for multiline for
    )

RULE_NO_CASES(return_statement,
    TERMINAL(KEYWORD_RETURN);
    if (next_token.type != TYPE_LF && next_token.type != TYPE_SEMICOLON &&
        next_token.type != TYPE_DEDENT && next_token.type != TYPE_EOF) {
        NON_TERMINAL(expression);
    }
)

RULE(block, 

    CASE(
        TYPE_IDENTIFIER,

        NON_TERMINAL(identifier_statement);
        NON_TERMINAL(block_tail);
    ) 

    CASE(
        KEYWORD_VAR,

        NON_TERMINAL(var_definition);
        NON_TERMINAL(block_tail);
    )

    CASE(
        KEYWORD_VAL,

        NON_TERMINAL(val_definition);
        NON_TERMINAL(block_tail);
    )

    CASE(
        KEYWORD_FOR,

        NON_TERMINAL(for_loop);
        NON_TERMINAL(block_cont);
    )

    CASE(
        KEYWORD_IF,

        NON_TERMINAL(if_statement);
        NON_TERMINAL(block_cont);
    )

    CASE(
        KEYWORD_WHILE,

        NON_TERMINAL(while_loop);
        NON_TERMINAL(block_cont);
        
    )

    CASE(
        TYPE_INT,
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    )
    CASE(
        TYPE_DOUBLE,
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    )
    CASE(
        TYPE_STRING,
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    )
    CASE(
        TYPE_LPAREN,
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    )
    CASE(
        TYPE_MINUS,
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    )

    CASE(
        KEYWORD_RETURN,

        NON_TERMINAL(return_statement);
        NON_TERMINAL(block_tail);
    )

    
)

RULE(block_tail,
    CASE(
        TYPE_LF,
        TERMINAL(TYPE_LF);
        NON_TERMINAL(block_cont); 
    )
    CASE(
        TYPE_SEMICOLON,
        TERMINAL(TYPE_SEMICOLON);
        NON_TERMINAL(block); 
    )
    CASE(
        TYPE_DEDENT,
        TERMINAL(TYPE_DEDENT);
    )
)

RULE_NO_CASES(block_cont,
    switch (next_token.type) {
    case TYPE_LF:
        TERMINAL(TYPE_LF);
        NON_TERMINAL(block_cont);
        break;
    case TYPE_DEDENT:
        TERMINAL(TYPE_DEDENT);
        break;
    case TYPE_IDENTIFIER: 
    case KEYWORD_VAR: 
    case KEYWORD_VAL:
    case KEYWORD_RETURN: 
    case KEYWORD_FOR: 
    case KEYWORD_IF:
    case KEYWORD_WHILE: 
    case TYPE_INT: 
    case TYPE_DOUBLE:
    case TYPE_STRING: 
    case TYPE_LPAREN: 
    case TYPE_MINUS:
        NON_TERMINAL(block);
        break;
    default:
        syntax_error("block_cont");
    }
)

RULE(identifier_statement,
    CASE(
        TYPE_IDENTIFIER,
        TERMINAL(TYPE_IDENTIFIER); 
        NON_TERMINAL(identifier_tail); 
    )
)

RULE(identifier_tail,
    CASE(
        TYPE_ASSIGN,
        TERMINAL(TYPE_ASSIGN);    
        NON_TERMINAL(expression); 
    )
    CASE(
        TYPE_LPAREN,
        NON_TERMINAL(call_args);
        NON_TERMINAL(expr_op);
    )
    
    CASE(
        TYPE_PLUS,
        NON_TERMINAL(expr_op);
    )
    CASE(
        TYPE_MINUS,
        NON_TERMINAL(expr_op);
    )
    CASE(
        TYPE_MUL,
        NON_TERMINAL(expr_op);
    )
    CASE(
        TYPE_DIV,
        NON_TERMINAL(expr_op);
    )
    CASE(
        TYPE_LF,
        
    )
    CASE(
        TYPE_SEMICOLON,
        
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
            if (next_token.type == TYPE_LPAREN) {
                NON_TERMINAL(call_args);
            }
            NON_TERMINAL(expr_op);
        )
        CASE(
            TYPE_LPAREN,
            TERMINAL(TYPE_LPAREN);
            if (next_token.type != TYPE_RPAREN) {
                NON_TERMINAL(expression);
            }
            TERMINAL(TYPE_RPAREN);
            NON_TERMINAL(expr_op); 
        )
        CASE(
            KEYWORD_IF,

            NON_TERMINAL(if_statement);
        )

        CASE(
            TYPE_MINUS,
            TERMINAL(TYPE_MINUS);
            NON_TERMINAL(expression);
            NON_TERMINAL(expr_op); 
        )
        // todo function_call expr_op CASE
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
        CASE(TYPE_RPAREN)
        CASE(TYPE_LF)
        CASE(TYPE_SEPERATOR)
        CASE(KEYWORD_DO)
        CASE(KEYWORD_THEN)
        CASE(KEYWORD_ELSE)
        CASE(TYPE_SEMICOLON)
        CASE(TYPE_DEDENT)
        CASE(TYPE_EOF);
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
        NON_TERMINAL(block); 
        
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
            NON_TERMINAL(block);
           
        )
    )

// clang-format on

// todo: don't exit right away!
int parse() {
  if (get_next_token(&next_token) != EXIT_SUCCESS) {
    exit(SCANNER_ERR);
  };

  parse_prolog();

  return EXIT_SUCCESS;
}

// authors: Marek Ivan, Dávid Novák

// Rules (kept in sync with the RULE macros below):
/**
 * prolog -> KEYWORD_IMPORT TYPE_IDENTIFIER("ifj26") TYPE_DOT TYPE_MUL lf_or_eof
 *
 * lf_or_eof -> TYPE_EOF // program ends right away
 *            | TYPE_LF def_or_main_or_extension
 *
 * ---------------------------------------------------------------------
 *
 * def_or_main_or_extension -> def_main def_or_main_or_extension
 *                           | def_non_main def_or_main_or_extension
 *                           | extension def_or_main_or_extension
 *                           | TYPE_LF def_or_main_or_extension
 *                           | TYPE_EOF
 *
 * // number of parameters is checked by the semantic analyzer
 * def_main -> TYPE_AT TYPE_IDENTIFIER("main") lf_or_def
 *
 * lf_or_def -> TYPE_LF def_non_main | def_non_main
 *
 * def_non_main -> KEYWORD_DEF TYPE_IDENTIFIER omit_parentheses omit_return_type
 *                 TYPE_ASSIGN block_or_oneline
 *
 * omit_return_type -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 * 
 * ---------------------------------------------------------------------
 * 
 * extension -> KEYWORD_EXTENSION extension_paren TYPE_LF TYPE_INDENT methods
 * 
 * extension_paren -> TYPE_LPAREN TYPE_IDENTIFIER TYPE_COLON type TYPE_RPAREN
 * 
 * methods -> extension_def methods_tail
 * 
 * methods_tail -> methods | TYPE_DEDENT def_or_main_or_extension | TYPE_LF methods_tail
 * 
 * extension_def -> KEYWORD_DEF TYPE_IDENTIFIER omit_parentheses omit_return_type
 *                  TYPE_ASSIGN block_or_oneline 
 * 
 * omit_parentheses -> parentheses | eps(TYPE_COLON | TYPE_ASSIGN)
 * 
 * ---------------------------------------------------------------------
 *
 * parentheses -> TYPE_LPAREN parameters TYPE_RPAREN parentheses_or_eps
 *
 * parentheses_or_eps -> parentheses
 *                     | epsilon(TYPE_COLON)
 *                     | epsilon(TYPE_ASSIGN) // return type omitted
 *
 * parameters -> TYPE_IDENTIFIER TYPE_COLON type comma | epsilon(TYPE_RPAREN)
 *
 * comma -> TYPE_SEPERATOR parameters | epsilon(TYPE_RPAREN)
 *
 * // expression = whole expression, parsed by expression.c
 * block_or_oneline -> TYPE_LF TYPE_INDENT block | ternary_or_expression
 *
 * ---------------------------------------------------------------------
 *
 * // LIST is not implemented for now
 * type -> KEYWORD_INT | KEYWORD_STRING | KEYWORD_DOUBLE | KEYWORD_UNIT
 *       | KEYWORD_BOOLEAN
 *
 * ---------------------------------------------------------------------
 *
 * block -> identifier_statement block_tail
 *        | var_definition block_tail
 *        | val_definition block_tail
 *        | return_statement block_tail
 *        | expression block_tail      // starts with INT, DOUBLE, STRING,
 *                                     // LPAREN or MINUS (not an identifier)
 *        | for_loop block_cont
 *        | if_statement block_cont
 *        | while_loop block_cont
 *
 * block_tail -> TYPE_LF block_cont
 *             | TYPE_SEMICOLON block
 *             | TYPE_DEDENT
 *
 * block_cont -> TYPE_LF block_cont
 *             | TYPE_DEDENT
 *             | block
 *
 * return_statement -> KEYWORD_RETURN ternary_or_expression
 *                   | KEYWORD_RETURN // followed by LF, ';', DEDENT or EOF
 *
 * ---------------------------------------------------------------------
 *
 * identifier_statement -> TYPE_IDENTIFIER identifier_statement_tail
 *
 * identifier_statement_tail -> TYPE_ASSIGN ternary_or_expression  // assignment
 *                          // anything else: print(x), ommited return, etc.
 *                            | expression_after_id
 *
 * ---------------------------------------------------------------------
 *
 * for_loop -> KEYWORD_FOR for_rest
 *
 * for_rest -> TYPE_LF TYPE_INDENT IDENTIFIER ARROW expression (to | until)
 *             expression [by expression] TYPE_LF { IF expression TYPE_LF }
 *             TYPE_DEDENT KEYWORD_DO (TYPE_LF TYPE_INDENT block | expression)
 *
 *           | IDENTIFIER ARROW expression (to | until) expression
 *             [by expression] KEYWORD_DO
 *                          (TYPE_LF TYPE_INDENT block | expression)
 *
 *
 * while_loop -> KEYWORD_WHILE expression KEYWORD_DO TYPE_LF TYPE_INDENT block
 *
 * if_statement -> KEYWORD_IF expression KEYWORD_THEN if_body
 *                 | KEYWORD_IF expression KEYWORD_THEN if_body
 *                   KEYWORD_ELSE if_statement   // else if
 *
 * if_body -> TYPE_LF TYPE_INDENT block | expression
 *
 * ---------------------------------------------------------------------
 *
 * var_definition -> KEYWORD_VAR TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 *                   ternary_or_expression
 *
 * val_definition -> KEYWORD_VAL TYPE_IDENTIFIER var_val_ids TYPE_ASSIGN
 *                   ternary_or_expression
 *
 * var_val_ids -> TYPE_COLON type | epsilon(TYPE_ASSIGN)
 * 
 * ternary_or_expression -> expression
 *                        | KEYWORD_IF expression KEYWORD_THEN omit_lf_expression
 *                          omit_lf_else else_branch
 *
 *          else_branch -> ternary_or_expression   // when next is KEYWORD_IF   (part of the ternary_or_expression)
 *                         | omit_lf_expression end_on_indent
 * 
 * omit_lf_expression -> TYPE_LF TYPE_INDENT expression 
 *                     | expression
 * 
 * omit_lf_else -> KEYWORD_ELSE
 *               | TYPE_LF TYPE_DEDENT KEYWORD_ELSE
 * 
 * end_on_indent -> if yes, then EOF | block_cont
 *                  if not, then eps
 * 
 * else_end_on_indent -> TYPE_LF else_end_on_indent
 *                     | TYPE_DEDENT block
 */

#include "../error.h"
#include "../scanner.h"
#include "expression.h"
#include "parser_p.h"
#include "parser_utils.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>

token_t next_token;

static void syntax_error(const char *msg) {
  source_pos *pos = get_source_pos();
  fprintf(stderr, "Syntax error at %u:%u: %s\n", pos->row, pos->col, msg);
  exit(SYNTAX_ERR);
}

static int match(TokenTypeKeyword token) {
  if (token == next_token.type) {
    int rc = get_next_token(&next_token);
    if (rc != EXIT_SUCCESS) {
      exit(rc);               
    }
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
    NON_TERMINAL(lf_or_eof);
)

RULE(lf_or_eof,
    CASE(
        TYPE_EOF,
        TERMINAL(TYPE_EOF);
    )
    CASE(
        TYPE_LF,
        TERMINAL(TYPE_LF);
        NON_TERMINAL(def_or_main_or_extension);
    )

)

RULE(def_or_main_or_extension, 
    CASE(
        TYPE_AT,

        NON_TERMINAL(def_main);
        NON_TERMINAL(def_or_main_or_extension);
        )

    CASE(
        KEYWORD_DEF,

        NON_TERMINAL(def_non_main);
        NON_TERMINAL(def_or_main_or_extension);
    )
    CASE(
        TYPE_LF,

        TERMINAL(TYPE_LF);
        NON_TERMINAL(def_or_main_or_extension);
    )
    CASE(KEYWORD_EXTENSION,
        NON_TERMINAL(extension);
        NON_TERMINAL(def_or_main_or_extension);
    )
    CASE(
        TYPE_EOF,
        TERMINAL(TYPE_EOF);
    )
)

RULE_NO_CASES(extension,
    TERMINAL(KEYWORD_EXTENSION);
    NON_TERMINAL(extension_paren);
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    NON_TERMINAL(methods);
)

RULE_NO_CASES(extension_paren,
    TERMINAL(TYPE_LPAREN);
    TERMINAL(TYPE_IDENTIFIER);
    TERMINAL(TYPE_COLON);
    NON_TERMINAL(type);
    TERMINAL(TYPE_RPAREN);
)

RULE_NO_CASES(methods,
    NON_TERMINAL(extension_def);
    NON_TERMINAL(methods_tail);
)

RULE(methods_tail,
    CASE(KEYWORD_DEF,
        NON_TERMINAL(methods);
    )
    CASE(TYPE_DEDENT,
        TERMINAL(TYPE_DEDENT);
        NON_TERMINAL(def_or_main_or_extension);
    )
    CASE(TYPE_LF,
        TERMINAL(TYPE_LF);
        NON_TERMINAL(methods_tail);
    )
)

RULE_NO_CASES(extension_def,
    TERMINAL(KEYWORD_DEF);
    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(omit_parentheses);
    NON_TERMINAL(omit_return_type);
    TERMINAL(TYPE_ASSIGN);
    NON_TERMINAL(block_or_oneline);
)

RULE(omit_parentheses,
    CASE(TYPE_LPAREN,
        NON_TERMINAL(parentheses);
    )
    CASE(TYPE_COLON) // eps
    CASE(TYPE_ASSIGN) // eps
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
    NON_TERMINAL(omit_parentheses);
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

RULE_NO_CASES(block_or_oneline,
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(block);
    } else {
        NON_TERMINAL(ternary_or_expression);
    }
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
RULE(for_rest,
    CASE(
        TYPE_LF, // NEW LINE AFTER KEYWORD FOR
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        
        TERMINAL(TYPE_IDENTIFIER); 
        TERMINAL(TYPE_ARROW);      
        NON_TERMINAL(expression); 
        
        if (next_token.type == TYPE_IDENTIFIER && strcmp(next_token.att.string, "to") == 0) {
            TERMINAL_IDENTIFIER("to");
        } else {
            TERMINAL_IDENTIFIER("until");
        }
        NON_TERMINAL(expression);  
        
        if (next_token.type != TYPE_LF) {
            TERMINAL_IDENTIFIER("by");
            NON_TERMINAL(expression);
        }
        TERMINAL(TYPE_LF);

        while (next_token.type == KEYWORD_IF) { 
            TERMINAL(KEYWORD_IF);
            NON_TERMINAL(expression);
            TERMINAL(TYPE_LF);
        }

        TERMINAL(TYPE_DEDENT);
        TERMINAL(KEYWORD_DO);
        
        if (next_token.type == TYPE_LF) { //EXPRESSIONS ON NEW LINE, DEDENT
            TERMINAL(TYPE_LF);
            TERMINAL(TYPE_INDENT);
            NON_TERMINAL(block);
        } else {
            NON_TERMINAL(expression);     //ONE LINE FOR LOOP
        }
    )

    CASE(
        TYPE_IDENTIFIER, // CONDITIONS IN SAME LINE AS FOR KEYWORD
        TERMINAL(TYPE_IDENTIFIER); 
        TERMINAL(TYPE_ARROW);      
        NON_TERMINAL(expression);  
        
        if (next_token.type == TYPE_IDENTIFIER && strcmp(next_token.att.string, "to") == 0) {
            TERMINAL_IDENTIFIER("to");
        } else {
            TERMINAL_IDENTIFIER("until");
        }
        NON_TERMINAL(expression);  
        
        if (next_token.type != KEYWORD_DO && next_token.type != TYPE_LF) {
            TERMINAL_IDENTIFIER("by");
            NON_TERMINAL(expression); 
        }

        TERMINAL(KEYWORD_DO); 
        
        if (next_token.type == TYPE_LF) {
            TERMINAL(TYPE_LF);
            TERMINAL(TYPE_INDENT);
            NON_TERMINAL(block);
        } else {
            NON_TERMINAL(expression); 
        }
    )
)

RULE(for_loop,
    CASE(
        KEYWORD_FOR,
        TERMINAL(KEYWORD_FOR);
        NON_TERMINAL(for_rest);
    )
)

RULE_NO_CASES(return_statement,
    TERMINAL(KEYWORD_RETURN);
    if (next_token.type != TYPE_LF && next_token.type != TYPE_SEMICOLON &&
        next_token.type != TYPE_DEDENT && next_token.type != TYPE_EOF) {
        NON_TERMINAL(ternary_or_expression);
    }
)

static bool ternary_end_on_indent = false;

RULE_NO_CASES(block,
    switch (next_token.type) {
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
        if (ternary_end_on_indent) {
            NON_TERMINAL(block_cont);
        } else {
            NON_TERMINAL(block_tail);
        }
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
        KEYWORD_RETURN,

        NON_TERMINAL(return_statement);
        NON_TERMINAL(block_tail);
    )

    default: // anything else is up to expression.c
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    }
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
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        NON_TERMINAL(block_cont);
    } else if (next_token.type == TYPE_DEDENT) {
        TERMINAL(TYPE_DEDENT);
    } else {
        NON_TERMINAL(block);
    }
)

RULE_NO_CASES(identifier_statement,
    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(identifier_statement_tail);
)

RULE_NO_CASES(identifier_statement_tail,
    if (next_token.type == TYPE_ASSIGN) {
        TERMINAL(TYPE_ASSIGN);
        NON_TERMINAL(ternary_or_expression);
    } else {
        NON_TERMINAL(expression_after_id);
    }
)

RULE(if_statement,
        CASE(
            KEYWORD_IF,

            TERMINAL(KEYWORD_IF);
            NON_TERMINAL(expression);
            TERMINAL(KEYWORD_THEN);
            NON_TERMINAL(if_body);
            if (next_token.type == KEYWORD_ELSE) {
                TERMINAL(KEYWORD_ELSE);
                if (next_token.type == KEYWORD_IF) {
                    NON_TERMINAL(if_statement); // else if
                } else {
                    NON_TERMINAL(if_body);
                }
            }
        )
    )

RULE_NO_CASES(if_body,
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(block);
    } else {
        NON_TERMINAL(expression);
    }
)

RULE(var_definition,
        CASE(
            KEYWORD_VAR,

            TERMINAL(KEYWORD_VAR);
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(var_val_ids);
            TERMINAL(TYPE_ASSIGN);
            NON_TERMINAL(ternary_or_expression);
        )
    )

RULE(val_definition,
        CASE(
            KEYWORD_VAL,

            TERMINAL(KEYWORD_VAL);
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(var_val_ids);
            TERMINAL(TYPE_ASSIGN);
            NON_TERMINAL(ternary_or_expression);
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

// CONTROL
RULE_NO_CASES(ternary_or_expression,
    ternary_end_on_indent = false;
    if (next_token.type == KEYWORD_IF) {
        TERMINAL(KEYWORD_IF);
        NON_TERMINAL(expression);
        TERMINAL(KEYWORD_THEN);
        NON_TERMINAL(omit_lf_expression);
        NON_TERMINAL(omit_lf_else);

        if (next_token.type == KEYWORD_IF) {
            // else if: the nested ternary handles its own end_on_indent
            NON_TERMINAL(ternary_or_expression);
        } else {
            NON_TERMINAL(omit_lf_expression);
            NON_TERMINAL(end_on_indent);
        }
    } else {
        NON_TERMINAL(expression);
    }
)

RULE_NO_CASES(omit_lf_expression,
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(expression);

        ternary_end_on_indent = true;
    } else {
        NON_TERMINAL(expression);

        ternary_end_on_indent = false;
    }
)

RULE(omit_lf_else,
    CASE(KEYWORD_ELSE,
        TERMINAL(KEYWORD_ELSE);
    )
    CASE(TYPE_LF,
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_DEDENT);
        TERMINAL(KEYWORD_ELSE);
    )
)

RULE_NO_CASES(end_on_indent,
    if (ternary_end_on_indent) {
        switch (next_token.type) {
        CASE(TYPE_EOF,
            TERMINAL(TYPE_EOF);
        )

        CASE(TYPE_LF,
            NON_TERMINAL(else_end_on_indent);
        )

        default:
            syntax_error("end_on_indent");
        }
    } else {
        // continue
    }
)

RULE(else_end_on_indent,
    CASE(TYPE_LF,
        TERMINAL(TYPE_LF);
        NON_TERMINAL(else_end_on_indent);
    )
    CASE(TYPE_DEDENT,
        TERMINAL(TYPE_DEDENT);
    )
)

// clang-format on

// todo: don't exit right away!
int parse() {
  int rc = get_next_token(&next_token);
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }

  parse_prolog();
  return EXIT_SUCCESS;
}

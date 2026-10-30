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

static void parse_prolog() {
    TERMINAL(KEYWORD_IMPORT);
    TERMINAL_IDENTIFIER("ifj26");
    TERMINAL(TYPE_DOT);
    TERMINAL(TYPE_MUL);
    NON_TERMINAL(lf_or_eof);
}

static void parse_lf_or_eof() {
    switch (next_token.type){
        case TYPE_EOF:
            TERMINAL(TYPE_EOF);
            break;
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            NON_TERMINAL(def_or_main_or_extension);
            break;
        default:
            syntax_error("parse_lf_or_eof");
    }
}

static void parse_def_or_main_or_extension(void) {
    switch (next_token.type) {
        case TYPE_AT:
            NON_TERMINAL(def_main);
            NON_TERMINAL(def_or_main_or_extension);
            break;

        case KEYWORD_DEF:
            NON_TERMINAL(def_non_main);
            NON_TERMINAL(def_or_main_or_extension);
            break;
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            NON_TERMINAL(def_or_main_or_extension);
            break;
        case KEYWORD_EXTENSION:
            NON_TERMINAL(extension);
            NON_TERMINAL(def_or_main_or_extension);
            break;
        case TYPE_EOF:
            TERMINAL(TYPE_EOF);
            break;
        default:
            syntax_error("def_or_main_or_extension");
    }
}

static void parse_extension(void) {
    TERMINAL(KEYWORD_EXTENSION);
    NON_TERMINAL(extension_paren);
    TERMINAL(TYPE_LF);
    TERMINAL(TYPE_INDENT);
    NON_TERMINAL(methods);
}

static void parse_extension_paren(void) {
    TERMINAL(TYPE_LPAREN);
    TERMINAL(TYPE_IDENTIFIER);
    TERMINAL(TYPE_COLON);
    NON_TERMINAL(type);
    TERMINAL(TYPE_RPAREN);
}

static void parse_methods(void) {
    NON_TERMINAL(extension_def);
    NON_TERMINAL(methods_tail);
}

static void parse_methods_tail(void) {
    switch (next_token.type) {
        case KEYWORD_DEF:
            NON_TERMINAL(methods);
            break;
        case TYPE_DEDENT:
            TERMINAL(TYPE_DEDENT);
            NON_TERMINAL(def_or_main_or_extension);
            break;
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            NON_TERMINAL(methods_tail);
            break;
        default:
            syntax_error("methods_tail");
    }
}

static void parse_extension_def(void) {
    TERMINAL(KEYWORD_DEF);
    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(omit_parentheses);
    NON_TERMINAL(omit_return_type);
    TERMINAL(TYPE_ASSIGN);
    NON_TERMINAL(block_or_oneline);
}

static void parse_omit_parentheses(void) {
    switch (next_token.type) {
        case TYPE_LPAREN:
            NON_TERMINAL(parentheses);
            break;
        case TYPE_COLON: // eps
            break;
        case TYPE_ASSIGN: // eps
            break;
        default:
            syntax_error("omit_parentheses");
    }
}

static void parse_def_main(void) {
    TERMINAL(TYPE_AT);
    TERMINAL_IDENTIFIER("main");
    NON_TERMINAL(lf_or_def);
}

static void parse_lf_or_def(void) {
    switch (next_token.type) {
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            NON_TERMINAL(def_non_main);
            break;

        case KEYWORD_DEF:
            NON_TERMINAL(def_non_main);
            break;
        default:
            syntax_error("lf_or_def");
    }
}

static void parse_def_non_main(void) {
    TERMINAL(KEYWORD_DEF);
    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(omit_parentheses);
    NON_TERMINAL(omit_return_type);
    TERMINAL(TYPE_ASSIGN);
    NON_TERMINAL(block_or_oneline);
}

static void parse_omit_return_type(void) {
    switch (next_token.type) {
        case TYPE_COLON:
            TERMINAL(TYPE_COLON);
            NON_TERMINAL(type);
            break;

        case TYPE_ASSIGN:
            break;
        default:
            syntax_error("omit_return_type");
    }
}

static void parse_parentheses(void) {
    TERMINAL(TYPE_LPAREN);
    NON_TERMINAL(parameters);
    TERMINAL(TYPE_RPAREN);
    NON_TERMINAL(parentheses_or_eps);
}

static void parse_parentheses_or_eps(void) {
    switch (next_token.type) {
        case TYPE_LPAREN:
            NON_TERMINAL(parentheses);
            break;

        case TYPE_COLON: // eps rule
            break;

        case TYPE_ASSIGN: // return type omited
            break;
        default:
            syntax_error("parentheses_or_eps");
    }
}

// we do not implement LIST for now
static void parse_type(void) {
    switch (next_token.type) {
        case KEYWORD_INT:
            TERMINAL(KEYWORD_INT);
            break;

        case KEYWORD_STRING:
            TERMINAL(KEYWORD_STRING);
            break;

        case KEYWORD_DOUBLE:
            TERMINAL(KEYWORD_DOUBLE);
            break;

        case KEYWORD_UNIT:
            TERMINAL(KEYWORD_UNIT);
            break;

        case KEYWORD_BOOLEAN:
            TERMINAL(KEYWORD_BOOLEAN);
            break;
        default:
            syntax_error("type");
    }
}

static void parse_block_or_oneline(void) {
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(block);
    } else {
        NON_TERMINAL(ternary_or_expression);
    }
}

static void parse_parameters(void) {
    switch (next_token.type) {
        case TYPE_IDENTIFIER:
            TERMINAL(TYPE_IDENTIFIER);
            TERMINAL(TYPE_COLON);
            NON_TERMINAL(type);
            NON_TERMINAL(comma);
            break;
        case TYPE_RPAREN:
            break;
        default:
            syntax_error("parameters");
    }
}

static void parse_comma(void) {
    switch (next_token.type) {
        case TYPE_SEPERATOR:
            TERMINAL(TYPE_SEPERATOR);
            NON_TERMINAL(parameters);
            break;

        case TYPE_RPAREN:
            break;
        default:
            syntax_error("comma");
    }
}
static void parse_for_rest(void) {
    switch (next_token.type) {
        case TYPE_LF: // NEW LINE AFTER KEYWORD FOR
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
            break;

        case TYPE_IDENTIFIER: // CONDITIONS IN SAME LINE AS FOR KEYWORD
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
            break;
        default:
            syntax_error("for_rest");
    }
}

static void parse_for_loop(void) {
    switch (next_token.type) {
        case KEYWORD_FOR:
            TERMINAL(KEYWORD_FOR);
            NON_TERMINAL(for_rest);
            break;
        default:
            syntax_error("for_loop");
    }
}

static void parse_return_statement(void) {
    TERMINAL(KEYWORD_RETURN);
    if (next_token.type != TYPE_LF && next_token.type != TYPE_SEMICOLON &&
        next_token.type != TYPE_DEDENT && next_token.type != TYPE_EOF) {
        NON_TERMINAL(ternary_or_expression);
    }
}

static bool ternary_end_on_indent = false;

static void parse_block(void) {
    switch (next_token.type) {
    case TYPE_IDENTIFIER:
        NON_TERMINAL(identifier_statement);
        NON_TERMINAL(block_tail);
        break;

    case KEYWORD_VAR:
        NON_TERMINAL(var_definition);
        NON_TERMINAL(block_tail);
        break;

    case KEYWORD_VAL:
        NON_TERMINAL(val_definition);
        if (ternary_end_on_indent) {
            NON_TERMINAL(block_cont);
        } else {
            NON_TERMINAL(block_tail);
        }
        break;

    case KEYWORD_FOR:
        NON_TERMINAL(for_loop);
        NON_TERMINAL(block_cont);
        break;

    case KEYWORD_IF:
        NON_TERMINAL(if_statement);
        NON_TERMINAL(block_cont);
        break;

    case KEYWORD_WHILE:
        NON_TERMINAL(while_loop);
        NON_TERMINAL(block_cont);
        break;

    case KEYWORD_RETURN:
        NON_TERMINAL(return_statement);
        NON_TERMINAL(block_tail);
        break;

    default: // anything else is up to expression.c
        NON_TERMINAL(expression);
        NON_TERMINAL(block_tail);
    }
}

static void parse_block_tail(void) {
    switch (next_token.type) {
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            NON_TERMINAL(block_cont);
            break;
        case TYPE_SEMICOLON:
            TERMINAL(TYPE_SEMICOLON);
            NON_TERMINAL(block);
            break;
        case TYPE_DEDENT:
            TERMINAL(TYPE_DEDENT);
            break;
        default:
            syntax_error("block_tail");
    }
}

static void parse_block_cont(void) {
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        NON_TERMINAL(block_cont);
    } else if (next_token.type == TYPE_DEDENT) {
        TERMINAL(TYPE_DEDENT);
    } else {
        NON_TERMINAL(block);
    }
}

static void parse_identifier_statement(void) {
    TERMINAL(TYPE_IDENTIFIER);
    NON_TERMINAL(identifier_statement_tail);
}

static void parse_identifier_statement_tail(void) {
    if (next_token.type == TYPE_ASSIGN) {
        TERMINAL(TYPE_ASSIGN);
        NON_TERMINAL(ternary_or_expression);
    } else {
        NON_TERMINAL(expression_after_id);
    }
}

static void parse_if_statement(void) {
    switch (next_token.type) {
        case KEYWORD_IF:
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
            break;
        default:
            syntax_error("if_statement");
    }
}

static void parse_if_body(void) {
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(block);
    } else {
        NON_TERMINAL(expression);
    }
}

static void parse_var_definition(void) {
    switch (next_token.type) {
        case KEYWORD_VAR:
            TERMINAL(KEYWORD_VAR);
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(var_val_ids);
            TERMINAL(TYPE_ASSIGN);
            NON_TERMINAL(ternary_or_expression);
            break;
        default:
            syntax_error("var_definition");
    }
}

static void parse_val_definition(void) {
    switch (next_token.type) {
        case KEYWORD_VAL:
            TERMINAL(KEYWORD_VAL);
            TERMINAL(TYPE_IDENTIFIER);
            NON_TERMINAL(var_val_ids);
            TERMINAL(TYPE_ASSIGN);
            NON_TERMINAL(ternary_or_expression);
            break;
        default:
            syntax_error("val_definition");
    }
}

static void parse_var_val_ids(void) {
    switch (next_token.type) {
        case TYPE_COLON:
            TERMINAL(TYPE_COLON);
            NON_TERMINAL(type);
            break;
        case TYPE_ASSIGN:
            break;
        default:
            syntax_error("var_val_ids");
    }
}

static void parse_while_loop(void) {
    switch (next_token.type) {
        case KEYWORD_WHILE:
            TERMINAL(KEYWORD_WHILE);
            NON_TERMINAL(expression);
            TERMINAL(KEYWORD_DO);
            TERMINAL(TYPE_LF);
            TERMINAL(TYPE_INDENT);
            NON_TERMINAL(block);
            break;
        default:
            syntax_error("while_loop");
    }
}

// CONTROL
static void parse_ternary_or_expression(void) {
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
}

static void parse_omit_lf_expression(void) {
    if (next_token.type == TYPE_LF) {
        TERMINAL(TYPE_LF);
        TERMINAL(TYPE_INDENT);
        NON_TERMINAL(expression);

        ternary_end_on_indent = true;
    } else {
        NON_TERMINAL(expression);

        ternary_end_on_indent = false;
    }
}

static void parse_omit_lf_else(void) {
    switch (next_token.type) {
        case KEYWORD_ELSE:
            TERMINAL(KEYWORD_ELSE);
            break;
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            TERMINAL(TYPE_DEDENT);
            TERMINAL(KEYWORD_ELSE);
            break;
        default:
            syntax_error("omit_lf_else");
    }
}

static void parse_end_on_indent(void) {
    if (ternary_end_on_indent) {
        switch (next_token.type) {
        case TYPE_EOF:
            TERMINAL(TYPE_EOF);
            break;

        case TYPE_LF:
            NON_TERMINAL(else_end_on_indent);
            break;

        default:
            syntax_error("end_on_indent");
        }
    } else {
        // continue
    }
}

static void parse_else_end_on_indent(void) {
    switch (next_token.type) {
        case TYPE_LF:
            TERMINAL(TYPE_LF);
            NON_TERMINAL(else_end_on_indent);
            break;
        case TYPE_DEDENT:
            TERMINAL(TYPE_DEDENT);
            break;
        default:
            syntax_error("else_end_on_indent");
    }
}

// todo: don't exit right away!
int parse() {
  int rc = get_next_token(&next_token);
  if (rc != EXIT_SUCCESS) {
    exit(rc);
  }

  parse_prolog();
  return EXIT_SUCCESS;
}

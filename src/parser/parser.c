// author: Marek Ivan

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include "parser.h"
#include "scanner.h"
#include "token_names.h"

// Current lookahead token
static Token current_token;

// Forward declarations
static void advance_token(void);
static void match(TokenType expected);
static void match_keyword(Keyword expected_kw);
static void parse_program_structure(void);
static void parse_statement_list(void);

static void parse_function_def(void);

// Entry point for syntactic analysis
int parse_program(void) {
    advance_token();
    parse_program_structure();
    return PARSER_OK;
}

// Fetches the next token from the lexer
static void advance_token(void) {
    // current_token = get_next_token();
}

// Matches a standard token, or exits with a syntax error
static void match(TokenType expected) {
    if (current_token.type == expected) {
        advance_token();
    } else {
        fprintf(stderr, "Syntax error: unexpected token encountered!\n");
        exit(ERR_SYNTAX);
    }
}

// Matches a keyword token, or exits with a syntax error
static void match_keyword(Keyword expected_kw) {
    if (current_token.type == TYPE_KEYWORD && current_token.keyword == expected_kw) {
        advance_token();
    } else {
        fprintf(stderr, "Syntax error: unexpected keyword encountered!\n");
        exit(ERR_SYNTAX);
    }
}

// Parses the mandatory prologue and top-level function definitions
static void parse_program_structure(void) {
    
    // Skip any leading empty lines before the prologue
    while (current_token.type == TOK_EOL) {
        advance_token();
    }    

    // Mandatory prologue: import ifj26.*
    match_keyword(KEYWORD_IMPORT);
    match(TOK_IDENTIFIER);
    match(TOK_DOT);
    match(TOK_STAR);
    match(TOK_EOL);

    // Main loop for top-level scope (functions only)
    while (current_token.type != TOK_EOF) {
        // Skip blank lines between functions
        if (current_token.type == TOK_EOL) {
            advance_token();
            continue;
        }

        // Standard function definition (def)
        if (match_keyword(KEYWORD_DEF)) {
            parse_function_def();
        }
        // Annotated function definition (e.g., @main def)
        else if (current_token.type == TOK_AT) {
            match(TOK_AT);
            match(TOK_IDENTIFIER);        
            match_keyword(KEYWORD_DEF);   
            parse_function_def();
        }
        else {
            fprintf(stderr, "Syntax error: expected function definition at top level!\n");
            exit(ERR_SYNTAX);
        }
    }
}

// Parses a function definition (header and body)
static void parse_function_def(void) {
    // TODO: Implement function signature and body parsing
}

// Parses a list of statements within a block/function body
static void parse_statement_list(void) {
    // TODO: Implement statement list parsing
}


// author: Marek Ivan

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "error.h"
#include "parser_t.h"
#include "scanner.h"
#include "allocator.h"
#include "htab.h"
#include "htab_p.h"


// Current lookahead token
static token_t current_token = {.type = TYPE_EOF};

static htab_t *symbol_table = NULL;

// Token handling
static void advance_token(void);
static void syntax_error(const char *msg);
static bool is_keyword(Keyword kw);
static void match(TokenType expected);
static void match_keyword(Keyword kw);
static void match_identifier_named(const char *name);
static void match_end_of_line(void);
static void match_statement_end(void);

// Grammar rules
static void parse_program_structure(void);
static void parse_function_def(void);
static void parse_type(void);
static void parse_param(void);

// Entry point for syntactic analysis
int parse_program(void) {
    // Initialize the hash table at the very beginning (e.g., size 101 buckets)
    symbol_table = htab_init(101);
    if (!symbol_table) {
        fprintf(stderr, "Internal error: Failed to initialize symbol table.\n");
        exit(99); // Internal compiler error code
    }

    advance_token();
    parse_program_structure();

    // Clean up symbol table at the end
    htab_destroy(symbol_table);
    return PARSER_OK;
}

// Fetches the next token from the lexer
static void advance_token(void) {
    
    int rc = get_next_token(&current_token);
    if (rc != EXIT_SUCCESS) {
        exit(rc);
    }
    if (current_token.type == TYPE_IDENTIFIER ||
        current_token.type == TYPE_STRING) {
        insert_alloc_list(current_token.att.string, alloc_list);
    }
}

static void syntax_error(const char *msg) {
  source_pos *pos = get_source_pos();
  fprintf(stderr, "Syntax error at %u:%u: %s\n", pos->row, pos->col, msg);
  exit(SYNTAX_ERR);
}

static bool is_keyword(Keyword kw) {
  return current_token.type == TYPE_KEYWORD && current_token.att.keyword == kw;
}



// Matches a standard token, or exits with a syntax error
static void match(TokenType expected) {
  if (current_token.type != expected) {
    syntax_error("unexpected token");
  }
  advance_token();
}

// Matches a keyword token, or exits with a syntax error
static void match_keyword(Keyword kw) {
  if (!is_keyword(kw)) {
    syntax_error("unexpected keyword");
  }
  advance_token();
}

static void match_identifier_named(const char *name) {
  if (current_token.type != TYPE_IDENTIFIER ||
      strcmp(current_token.att.string, name) != 0) {
    syntax_error("unexpected identifier");
  }
  advance_token();
}

static void match_end_of_line(void) {
  if (current_token.type == TYPE_LF) {
    advance_token();
  } else if (current_token.type != TYPE_EOF) {
    syntax_error("expected end of line");
  }
}

static symbol_type_t parse_type(void) {

    symbol_type_t type = VAL_TYPE_UNKNOWN;

    if (is_keyword(KEYWORD_INT)) {
        type = VAL_TYPE_INT;
        advance_token(); 
    } else if (is_keyword(KEYWORD_DOUBLE)) {
        type = VAL_TYPE_DOUBLE;
        advance_token();
    } else if (is_keyword(KEYWORD_STRING)) {
        type = VAL_TYPE_STRING;
        advance_token();
    } else if (is_keyword(KEYWORD_UNIT)) {
        type = VAL_TYPE_UNIT;
        advance_token();
    } else {
        syntax_error("expected type (Int, Double, String or Unit)");
    }
    return type;
}

static void parse_param(void) {

    if (current_token.type != TYPE_IDENTIFIER) {
        syntax_error("expected parameter name identifier");
    }

    char *param_name = current_token.att.string;

    if (htab_find(symbol_table, param_name) != NULL) {
        syntax_error("redefinition of parameter");
    }

    match(TYPE_IDENTIFIER);
    match(TYPE_COLON);

    symbol_type_t p_type = parse_type();
    var_metadata_t metadata = {
        .data_type = p_type
    };
    
    htab_pair_t pair = {
        .key = param_name,
        .value = &metadata
    };

    htab_insert(symbol_table, pair, sizeof(var_metadata_t));
}

// Parses the mandatory prologue and top-level function definitions
static void parse_program_structure(void) {
    
    // Skip any leading empty lines before the prologue
    while (current_token.type == TYPE_LF) {
        advance_token();
    }    
    // Mandatory prologue: import ifj26.*
    match_keyword(KEYWORD_IMPORT);
    match_identifier_named("ifj26");
    match(TYPE_DOT);
    match(TYPE_MUL);
    match_end_of_line();

    // Main loop for top-level scope (functions only)
    while (current_token.type != TYPE_EOF) {
        // Skip blank lines between functions
        if (current_token.type == TYPE_LF) {
            advance_token();
        } else if (is_keyword(KEYWORD_DEF)) {
            advance_token();
            parse_function_def();    
        } else if (current_token.type == TYPE_AT) {
            advance_token();
            match_identifier_named("main");

            if (current_token.type == TYPE_LF) {
                advance_token();
            }
            match_keyword(KEYWORD_DEF);
            parse_function_def();
        } else {
            syntax_error("expected function definition at top level");
        }
    }
}

// Parses a function definition (header and body)
static void parse_function_def(void) {
   
    if (current_token.type != TYPE_IDENTIFIER) {
        syntax_error("expected function name identifier");
    }

    char *func_name = current_token.att.string;

    if (htab_find(symbol_table, func_name) != NULL) {
        syntax_error("redefinition of function");
    }

    func_metadata_t func_meta = {
        .return_type = VAL_TYPE_UNIT, // Default if no return type is specified
        .param_count = 0
    };


    match(TYPE_IDENTIFIER);
    match(TYPE_LPAREN);

    if (current_token.type != TYPE_RPAREN){
        parse_param();
        func_meta.param_count++;
        
        while (current_token.type == TYPE_SEPERATOR) {

            unsigned comma_row = get_source_pos()->row;
            advance_token();

            if (current_token.type == TYPE_RPAREN) {

                if (get_source_pos()->row == comma_row) {

                    syntax_error("trailing comma must be followed by a line break");
                }
                break;
            }
            parse_param();
            func_meta.param_count++;
        }
    }

    match(TYPE_RPAREN);

    if (current_token.type == TYPE_COLON) {
        advance_token();
        func_meta.return_type = parse_type();
    }

    htab_pair_t pair = {
        .key = func_name,
        .value = &func_meta
    };

    htab_insert(symbol_table, pair, sizeof(func_metadata_t));

    match(TYPE_ASSIGN);
}

// Parses a list of statements within a block/function body
static void parse_statement_list(void) {
    // TODO: Implement statement list parsing
}


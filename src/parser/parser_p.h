#ifndef PARSER_P_H__
#define PARSER_P_H__

#include "../scanner.h"
#include "expression.h" // int parse_expression(void), defined in expression.c
#include "parser.h"

extern token_t next_token;

static void syntax_error(const char *msg);

static int match(TokenTypeKeyword token);

static void parse_prolog(void);
static void parse_lf_or_eof(void);

static void parse_def_or_main_or_extension(void);
static void parse_def_main(void);
static void parse_def_non_main(void);
static void parse_omit_return_type(void);

static void parse_lf_or_def(void);
static void parse_block_or_oneline(void);

static void parse_parentheses(void);
static void parse_parentheses_or_eps(void);
static void parse_parameters(void);
static void parse_type(void);
static void parse_comma(void);
static void parse_for_loop(void);
static void parse_block(void);
static void parse_var_definition(void);
static void parse_val_definition(void);
static void parse_if_statement(void);
static void parse_var_val_ids(void);
static void parse_while_loop(void);
static void parse_if_body(void);
static void parse_block_tail(void);
static void parse_identifier_statement(void);
static void parse_identifier_statement_tail(void);
static void parse_return_statement(void);
static void parse_block_cont(void);

// CONTROL
static void parse_ternary_or_expression(void);
static void parse_omit_lf_expression(void);
static void parse_end_on_indent(void);
static void parse_omit_lf_else(void);
static void parse_else_end_on_indent(void);

// EXTKW
static void parse_extension(void);
static void parse_methods(void);
static void parse_methods_tail(void);
static void parse_extension_def(void);
static void parse_omit_parentheses(void);
static void parse_extension_paren(void);

#endif
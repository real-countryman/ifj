#ifndef PARSER_P_H__
#define PARSER_P_H__

#include "../scanner.h"
#include "parser.h"

extern token_t next_token;

static void syntax_error(const char *msg);

static int match(TokenTypeKeyword token);

static void parse_prolog(void);
static void parse_lf_or_eof(void);

static void parse_def_or_main(void);
static void parse_def_main(void);
static void parse_def_non_main(void);
static void parse_omit_return_type(void);

static void parse_lf_or_def(void);
static void parse_block_or_oneline(void);

static void parse_function_call(void);
static void parse_argument_list(void);
static void parse_argument_tail(void);
static void parse_parentheses(void);
static void parse_parentheses_or_eps(void);
static void parse_parameters(void);
static void parse_type(void);
static void parse_comma(void);
static void parse_for_loop(void);
static void parse_block(void);
#include "expression.h" // int parse_expression(void), defined in expression.c
static void parse_expr_op(void);
static void parse_var_definition(void);
static void parse_val_definition(void);
static void parse_if_statement(void);
static void parse_var_val_ids(void);
static void parse_while_loop(void);
static void parse_if_body(void);
static void parse_block_tail(void);
static void parse_identifier_statement(void);
static void parse_identifier_tail(void);
static void parse_return_statement(void);
static void parse_call_args(void);
static void parse_block_cont(void);
#endif
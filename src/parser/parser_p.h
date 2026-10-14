#ifndef PARSER_P_H__
#define PARSER_P_H__

#include "../scanner.h"
#include "parser.h"

static void syntax_error(const char *msg);

static int match(TokenTypeKeyword token);

static void parse_import(void);
static void parse_def_or_main(void);
static void parse_def_function(void);
static void parse_function_call(void);
static void parse_argument_list(void);
static void parse_argument_tail(void);
static void parse_parentheses(void);
static void parse_parameters(void);
static void parse_type(void);
static void parse_comma(void);
static void parse_for_loop(void);
static void parse_subprogram(void);
static void parse_expression(void);
static void parse_expr_op(void);
static void parse_var_definition(void);
static void parse_val_definition(void);
static void parse_if_statement(void);
static void parse_var_val_ids(void);
static void parse_while_loop(void);
static void parse_case(void);
static void parse_if_body(void);

#endif
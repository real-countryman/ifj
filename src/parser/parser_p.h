#ifndef PARSER_P_H__
#define PARSER_P_H__

#include "../ast/ast.h"
#include "../scanner.h"
#include "expression.h" // int parse_expression(void), defined in expression.c
#include "parser.h"
#include "parser_expr_shared.h"

extern token_t next_token;

static void match(TokenTypeKeyword token, token_t *next_token);

static void parse_prolog(token_t *next_token);
static void parse_lf_or_eof(token_t *next_token);

static void parse_def_or_main_or_extension(token_t *next_token);
static void parse_def_main(token_t *next_token);
static void parse_def_non_main(token_t *next_token);
static void parse_omit_return_type(token_t *next_token);

static void parse_lf_or_def(token_t *next_token);
static ast_block_t *parse_block_or_oneline(token_t *next_token);

static void parse_parentheses(token_t *next_token);
static void parse_parentheses_or_eps(token_t *next_token);
static void parse_parameters(token_t *next_token);
static void parse_type(token_t *next_token);
static void parse_comma(token_t *next_token);
static void parse_for_loop(token_t *next_token);
static void parse_block(token_t *next_token);
static void parse_var_definition(token_t *next_token);
static void parse_val_definition(token_t *next_token);
static ast_expr_t *parse_if_statement(token_t *next_token);
static void parse_var_val_ids(token_t *next_token);
static void parse_while_loop(token_t *next_token);
static ast_block_t *parse_if_body(token_t *next_token);
static void parse_block_tail(token_t *next_token);
static void parse_identifier_statement(token_t *next_token);
static void parse_return_statement(token_t *next_token);
static void parse_block_cont(token_t *next_token);

// CONTROL
static ast_expr_t *parse_ternary_or_expression(token_t *next_token);
static ast_expr_t *parse_omit_lf_expression(token_t *next_token);
static void parse_end_on_indent(token_t *next_token);
static void parse_omit_lf_else(token_t *next_token);
static void parse_else_end_on_indent(token_t *next_token);

// EXTKW
static void parse_extension(token_t *next_token);
static void parse_methods(token_t *next_token);
static void parse_methods_tail(token_t *next_token);
static void parse_extension_def(token_t *next_token);
static void parse_function_def(token_t *next_token, bool is_main, bool is_ext);
static void parse_omit_parentheses(token_t *next_token);
static void parse_extension_paren(token_t *next_token);

#endif
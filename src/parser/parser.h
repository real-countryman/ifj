#ifndef PARSER_H__
#define PARSER_H__

struct ast_tree;

int parse();

// AST of the parsed program. Valid after parse() until ast_destroy()
struct ast_tree *parser_get_ast(void);

#endif
#include "./ast/ast.h"
#include "./codegen/codegen.h"
#include "./parser/parser.h"

#include <stdio.h>
#include <stdlib.h>

int main(void) {
  int rc = parse();
  if (rc != EXIT_SUCCESS) {
    fprintf(stderr, "Program failed with error code: %d\n", rc);
    ast_destroy(parser_get_ast());
    return rc;
  }

  ast_t *tree = parser_get_ast();
  rc = codegen_generate(tree, stdout);
  ast_destroy(tree);
  if (rc != EXIT_SUCCESS) {
    fprintf(stderr, "Program failed with error code: %d\n", rc);
    return rc;
  }

  return EXIT_SUCCESS;
}

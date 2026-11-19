/**
 * @file tests/integration/syntax_only_symtable.c
 * @brief Permissive stand-in for src/symtable/symtable.c.
 *
 * The integration tests check the *syntax* of whole programs (real scanner +
 * parser + expression parser). The real symtable makes expression.c exit with
 * SEM_ERR_UNDEF for every identifier that parser.c has not inserted (function
 * names, parameters, built-ins like print), so those tests would die with
 * exit code 3 before the syntax is judged.
 *
 * This stub accepts every name: find_global() always finds an Int variable,
 * find_local() never finds anything (no redefinition errors) and storing a
 * variable does nothing. Link the real symtable with `make test SYMTAB=real`.
 */
#include "symtable/symtable.h"
#include <stdlib.h>

symtable_t *symtable_init(void) { return calloc(1, sizeof(symtable_t)); }

symtable_t *enter_scope(symtable_t *symtab_ptr) { return symtab_ptr; }

symtable_t *leave_scope(symtable_t *symtab_ptr) { return symtab_ptr; }

void destroy_symtable(symtable_t *symtab_ptr) { free(symtab_ptr); }

symtable_t *insert_symbol(symtable_t *symtab_ptr, htab_key_t key,
                          const sym_data_t *sym_data_ptr) {
  (void)key;
  (void)sym_data_ptr;
  return symtab_ptr;
}

sym_data_t *find_local(symtable_t *symtab_ptr, htab_key_t key) {
  (void)symtab_ptr;
  (void)key;
  return NULL;
}

sym_data_t *find_global(symtable_t *symtab_ptr, htab_key_t key) {
  static sym_data_t any_var = {.kind = SYM_VAR,
                               .details.var = {.type = VAL_INT,
                                               .is_modifiable = true}};
  (void)symtab_ptr;
  (void)key;
  return &any_var;
}

void add_identifier_buffer(temp_varval_symbol_t *buff, const char *identifier) {
  buff->identifier = (char *)identifier;
}

val_type_t keyword_to_type(token_t *token) {
  switch (token->type) {
  case KEYWORD_INT:
    return VAL_INT;
  case KEYWORD_DOUBLE:
    return VAL_DOUBLE;
  case KEYWORD_STRING:
    return VAL_STRING;
  case KEYWORD_BOOLEAN:
    return VAL_BOOLEAN;
  case KEYWORD_UNIT:
    return VAL_UNIT;
  default:
    return UNKNOWN;
  }
}

void store_varval_buffer(symtable_t *symtable, temp_varval_symbol_t *varval_buffer,
                         val_type_t expr_type) {
  (void)symtable;
  (void)varval_buffer;
  (void)expr_type;
}

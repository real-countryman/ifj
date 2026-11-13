/**
 * @file tests/parser/expression/mock_symtable.c
 * @brief Scripted symtable used by the expression tests (see the header).
 */
#include "mock_symtable.h"

#include <check.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define MOCK_MAX_SYMS 64
#define MOCK_MAX_PARAMS 16

typedef struct {
  const char *name;
  bool local; /* visible to find_local */
  sym_data_t data;
  val_type_t params[MOCK_MAX_PARAMS];
} mock_sym_t;

static mock_sym_t syms[MOCK_MAX_SYMS];
static size_t sym_cnt;
static size_t lookups;

/* not NULL, so code that checks the pointer does not bail out */
static symtable_t dummy_symtable;
symtable_t *symtable = &dummy_symtable;

void mock_sym_reset(void) {
  memset(syms, 0, sizeof syms);
  sym_cnt = 0;
  lookups = 0;
}

static mock_sym_t *add(const char *name) {
  if (sym_cnt >= MOCK_MAX_SYMS) {
    abort(); /* bug in the test */
  }
  mock_sym_t *s = &syms[sym_cnt++];
  memset(s, 0, sizeof *s);
  s->name = name;
  return s;
}

static void add_var(const char *name, val_type_t type, bool local) {
  mock_sym_t *s = add(name);
  s->local = local;
  s->data.kind = SYM_VAR;
  s->data.details.var.type = type;
  s->data.details.var.is_modifiable = true;
}

void mock_sym_var(const char *name, val_type_t type) {
  add_var(name, type, true);
}

void mock_sym_var_outer(const char *name, val_type_t type) {
  add_var(name, type, false);
}

void mock_sym_func(const char *name, val_type_t ret, int argc, ...) {
  if (argc < 0 || argc > MOCK_MAX_PARAMS) {
    abort(); /* bug in the test */
  }
  mock_sym_t *s = add(name);
  s->local = false;
  s->data.kind = SYM_FUNC;
  s->data.details.func.ret_type = ret;
  s->data.details.func.param_count = argc;
  s->data.details.func.is_main = false;

  va_list ap;
  va_start(ap, argc);
  for (int i = 0; i < argc; i++) {
    s->params[i] = (val_type_t)va_arg(ap, int);
  }
  va_end(ap);
  s->data.details.func.param_types = s->params;
}

size_t mock_sym_lookups(void) { return lookups; }

/* the newest definition wins (shadowing) */
static sym_data_t *lookup(htab_key_t key, bool local_only) {
  lookups++;
  if (key == NULL) {
    return NULL;
  }
  for (size_t i = sym_cnt; i-- > 0;) {
    if ((!local_only || syms[i].local) && strcmp(syms[i].name, key) == 0) {
      return &syms[i].data;
    }
  }
  return NULL;
}

sym_data_t *find_local(symtable_t *symtab_ptr, htab_key_t key) {
  (void)symtab_ptr;
  return lookup(key, true);
}

sym_data_t *find_global(symtable_t *symtab_ptr, htab_key_t key) {
  (void)symtab_ptr;
  return lookup(key, false);
}

/* ---- writing is the parser's job, never expression.c's ---- */

symtable_t *insert_symbol(symtable_t *symtab_ptr, htab_key_t key,
                          const sym_data_t *sym_data_ptr) {
  (void)symtab_ptr;
  (void)sym_data_ptr;
  ck_abort_msg("expression.c called insert_symbol(\"%s\"); adding symbols "
               "is done outside of the expression parser",
               key ? key : "(null)");
  return NULL;
}

symtable_t *enter_scope(symtable_t *symtab_ptr) {
  (void)symtab_ptr;
  ck_abort_msg("expression.c called enter_scope()");
  return NULL;
}

symtable_t *leave_scope(symtable_t *symtab_ptr) {
  (void)symtab_ptr;
  ck_abort_msg("expression.c called leave_scope()");
  return NULL;
}

void store_varval_buffer(symtable_t *symtab, temp_varval_symbol_t *buf,
                         val_type_t expr_type) {
  (void)symtab;
  (void)buf;
  (void)expr_type;
  ck_abort_msg("expression.c called store_varval_buffer(); the caller does "
               "that with output->expr_type");
}

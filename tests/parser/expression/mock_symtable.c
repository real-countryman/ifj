/**
 * @file tests/parser/expression/mock_symtable.c
 * @brief Scripted symtable used by the expression tests (see the header).
 */
#include "mock_symtable.h"

#include <check.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#define MOCK_MAX_SYMS 64
#define MOCK_MAX_PARAMS 16
#define MOCK_KEY_LEN 64

typedef struct {
  char key[MOCK_KEY_LEN];
  bool local; /* visible to find_local */
  sym_data_t data;
  val_type_t params[MOCK_MAX_PARAMS];
  int list_sizes[MOCK_MAX_PARAMS];
} mock_sym_t;

static mock_sym_t syms[MOCK_MAX_SYMS];
static size_t sym_cnt;
static size_t lookups;

#define MOCK_MAX_LOOKUP_LOG 256
static char lookup_log[MOCK_MAX_LOOKUP_LOG][MOCK_KEY_LEN];
static size_t lookup_log_cnt;

/* not NULL, so code that checks the pointer does not bail out */
static symtable_t dummy_symtable;
symtable_t *symtable = &dummy_symtable;

void mock_sym_reset(void) {
  memset(syms, 0, sizeof syms);
  sym_cnt = 0;
  lookups = 0;
  lookup_log_cnt = 0;
}

static mock_sym_t *add(const char *key) {
  if (sym_cnt >= MOCK_MAX_SYMS || strlen(key) >= MOCK_KEY_LEN) {
    abort(); /* bug in the test */
  }
  mock_sym_t *s = &syms[sym_cnt++];
  memset(s, 0, sizeof *s);
  strcpy(s->key, key);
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

static mock_sym_t *add_func(const char *key, sym_kind_t kind, val_type_t ret) {
  mock_sym_t *s = add(key);
  s->local = false;
  s->data.kind = kind;
  s->data.details.func.ret_type = ret;
  s->data.details.func.param_types = s->params;
  return s;
}

static void read_params(mock_sym_t *s, int argc, va_list ap) {
  if (argc < 0 || argc > MOCK_MAX_PARAMS) {
    abort(); /* bug in the test */
  }
  s->data.details.func.param_count = argc;
  for (int i = 0; i < argc; i++) {
    s->params[i] = (val_type_t)va_arg(ap, int);
  }
}

/* nlists, then the list sizes, then all parameter types */
static void read_lists(mock_sym_t *s, int nlists, va_list ap) {
  if (nlists < 1 || nlists > MOCK_MAX_PARAMS) {
    abort(); /* bug in the test */
  }
  int total = 0;
  for (int i = 0; i < nlists; i++) {
    s->list_sizes[i] = va_arg(ap, int);
    total += s->list_sizes[i];
  }
  s->data.details.func.param_list_count = nlists;
  s->data.details.func.param_list_sizes = s->list_sizes;
  read_params(s, total, ap);
}

void mock_sym_func(const char *name, val_type_t ret, int argc, ...) {
  mock_sym_t *s = add_func(name, SYM_FUNC, ret);
  va_list ap;
  va_start(ap, argc);
  read_params(s, argc, ap);
  va_end(ap);
}

void mock_sym_func_noparens(const char *name, val_type_t ret) {
  mock_sym_t *s = add_func(name, SYM_FUNC, ret);
  s->data.details.func.parameterless = true;
}

void mock_sym_func_lists(const char *name, val_type_t ret, int nlists, ...) {
  mock_sym_t *s = add_func(name, SYM_FUNC, ret);
  va_list ap;
  va_start(ap, nlists);
  read_lists(s, nlists, ap);
  va_end(ap);
}

static mock_sym_t *add_ext(val_type_t receiver, const char *name,
                           val_type_t ret) {
  char key[MOCK_KEY_LEN];
  ext_method_key(key, sizeof key, receiver, name);
  mock_sym_t *s = add_func(key, SYM_EXT_METHOD, ret);
  s->data.details.func.receiver_type = receiver;
  return s;
}

void mock_sym_ext(val_type_t receiver, const char *name, val_type_t ret,
                  int argc, ...) {
  mock_sym_t *s = add_ext(receiver, name, ret);
  va_list ap;
  va_start(ap, argc);
  read_params(s, argc, ap);
  va_end(ap);
}

void mock_sym_ext_noparens(val_type_t receiver, const char *name,
                           val_type_t ret) {
  mock_sym_t *s = add_ext(receiver, name, ret);
  s->data.details.func.parameterless = true;
}

void mock_sym_ext_lists(val_type_t receiver, const char *name, val_type_t ret,
                        int nlists, ...) {
  mock_sym_t *s = add_ext(receiver, name, ret);
  va_list ap;
  va_start(ap, nlists);
  read_lists(s, nlists, ap);
  va_end(ap);
}

void mock_sym_builtins(void) {
  mock_sym_func("print", VAL_UNIT, 1, VAL_ANY);
  mock_sym_func("readLine", VAL_STRING, 0);
  mock_sym_func("readInt", VAL_INT, 0);
  mock_sym_func("readDouble", VAL_DOUBLE, 0);
  mock_sym_func("readBoolean", VAL_BOOLEAN, 0); /* BOOLTHEN */
  mock_sym_func("toStr", VAL_STRING, 1, VAL_ANY);
  mock_sym_func("toInt", VAL_INT, 1, VAL_DOUBLE);
  mock_sym_func("strLength", VAL_INT, 1, VAL_STRING);
  mock_sym_func("subStr", VAL_STRING, 3, VAL_STRING, VAL_INT, VAL_INT);
  mock_sym_func("ord", VAL_INT, 2, VAL_STRING, VAL_INT);
  mock_sym_func("chr", VAL_STRING, 1, VAL_INT);
}

size_t mock_sym_lookups(void) { return lookups; }

bool mock_sym_was_looked_up(const char *key) {
  for (size_t i = 0; i < lookup_log_cnt; i++) {
    if (strcmp(lookup_log[i], key) == 0) {
      return true;
    }
  }
  return false;
}

/* the newest definition wins (shadowing) */
static sym_data_t *lookup(htab_key_t key, bool local_only) {
  lookups++;
  if (key == NULL) {
    return NULL;
  }
  if (lookup_log_cnt < MOCK_MAX_LOOKUP_LOG) {
    snprintf(lookup_log[lookup_log_cnt++], MOCK_KEY_LEN, "%s", key);
  }
  for (size_t i = sym_cnt; i-- > 0;) {
    if ((!local_only || syms[i].local) && strcmp(syms[i].key, key) == 0) {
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

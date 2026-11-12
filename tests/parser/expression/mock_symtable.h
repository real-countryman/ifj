/**
 * @file tests/parser/expression/mock_symtable.h
 * @brief Scripted replacement for src/symtable (find_global, find_local, ...).
 *
 * The test decides which variables and functions exist and what types they
 * have; expression.c only reads them. Symbols are added by the parser, never
 * by expression.c, so every writing function (insert_symbol, enter_scope,
 * leave_scope, store_varval_buffer) fails the running test.
 *
 * The global `symtable_t *symtable` (defined in parser.c in the real program)
 * is defined here too, so expression.c can use either that global or a
 * parameter. The mock ignores the symtable pointer it is given.
 */
#ifndef MOCK_SYMTABLE_H
#define MOCK_SYMTABLE_H

#include "symtable/symtable.h"
#include <stddef.h>

extern symtable_t *symtable;

/** Forget all symbols and reset the lookup counter. */
void mock_sym_reset(void);

/** Variable in the current (innermost) scope: visible to find_local and
 *  find_global. */
void mock_sym_var(const char *name, val_type_t type);

/** Variable in an outer scope: visible only to find_global. */
void mock_sym_var_outer(const char *name, val_type_t type);

/** Function (global scope) with `argc` parameters of the given types,
 *  e.g. mock_sym_func("subStr", VAL_STRING, 3, VAL_STRING, VAL_INT, VAL_INT).
 *  Functions are visible only to find_global. */
void mock_sym_func(const char *name, val_type_t ret, int argc, ...);

/** Number of find_global + find_local calls so far. */
size_t mock_sym_lookups(void);

#endif

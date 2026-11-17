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
 *
 * Parameter types are passed as varargs of type val_type_t (promoted to int).
 */
#ifndef MOCK_SYMTABLE_H
#define MOCK_SYMTABLE_H

#include "symtable/symtable.h"
#include <stdbool.h>
#include <stddef.h>

extern symtable_t *symtable;

/** Forget all symbols and reset the lookup counter. */
void mock_sym_reset(void);

/** Variable in the current (innermost) scope: visible to find_local and
 *  find_global. */
void mock_sym_var(const char *name, val_type_t type);

/** Variable in an outer scope: visible only to find_global. */
void mock_sym_var_outer(const char *name, val_type_t type);

/** Function (global scope) with one parameter list of `argc` parameters,
 *  e.g. mock_sym_func("subStr", VAL_STRING, 3, VAL_STRING, VAL_INT, VAL_INT).
 *  Functions are visible only to find_global. */
void mock_sym_func(const char *name, val_type_t ret, int argc, ...);

/** PARAMLISTS: function declared without a parameter list
 *  (`def answer: Int`). */
void mock_sym_func_noparens(const char *name, val_type_t ret);

/** PARAMLISTS: function with `nlists` parameter lists. The varargs are first
 *  the size of every list, then all parameter types left to right, e.g.
 *  `def add(a: Int)(b: Int)(c: Double): Int`:
 *    mock_sym_func_lists("add", VAL_INT, 3, 1, 1, 1,
 *                        VAL_INT, VAL_INT, VAL_DOUBLE);
 *  `def offset()(value: Int): Int`:
 *    mock_sym_func_lists("offset", VAL_INT, 2, 0, 1, VAL_INT); */
void mock_sym_func_lists(const char *name, val_type_t ret, int nlists, ...);

/** EXTKW: extension method `extension (v: receiver) def name(...)` with one
 *  parameter list, stored under ext_method_key(receiver, name). */
void mock_sym_ext(val_type_t receiver, const char *name, val_type_t ret,
                  int argc, ...);

/** EXTKW: parameterless extension method (`def twice: Int`). */
void mock_sym_ext_noparens(val_type_t receiver, const char *name,
                           val_type_t ret);

/** EXTKW + PARAMLISTS: extension method with several parameter lists;
 *  varargs as in mock_sym_func_lists. */
void mock_sym_ext_lists(val_type_t receiver, const char *name, val_type_t ret,
                        int nlists, ...);

/** Register the built-in functions of the base language and BOOLTHEN
 *  (readBoolean) with their signatures from the specification. */
void mock_sym_builtins(void);

/** Number of find_global + find_local calls so far. */
size_t mock_sym_lookups(void);

/** true if find_global / find_local was called with this key. */
bool mock_sym_was_looked_up(const char *key);

#endif

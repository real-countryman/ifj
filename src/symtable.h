/**
 * @file symtable.h
 * @author Ha Pham
 * @brief Header file for symtable
 *
 */

#ifndef SYMTABLE_H
#define SYMTABLE_H

#include "error.h"
#include "hashtable_p.h"
#include "safe_alloc_utils.h"
#include "scanner.h"
#include "stack_p.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define INITIALCAPACITY 512

#define ENTERSCOPE()                                                           \
  do {                                                                         \
    if (enter_scope(symtable) == NULL) {                                       \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

#define LEAVESCOPE()                                                           \
  do {                                                                         \
    if (leave_scope(symtable) == NULL) {                                       \
      exit(INTERN_ERR);                                                        \
    }                                                                          \
  } while (0)

#define MAINCNTAFTERPARSE()                                                    \
  do {                                                                         \
    if (main_count == 0) {                                                     \
      exit(SEM_ERR_UNDEF);                                                     \
    }                                                                          \
  } while (0)

typedef enum {
  SYM_VAR,
  SYM_FUNC,
  SYM_EXT_METHOD, // EXTKW: extension method, stored under ext_method_key()
  SYM_EXTW = SYM_EXT_METHOD // alias
} sym_kind_t;

typedef enum {
  VAL_INT,
  VAL_DOUBLE,
  VAL_STRING,
  VAL_BOOLEAN,
  VAL_UNIT,
  VAL_UNKNOWN,          // type not known (yet)
  VAL_ANY,              // parameter type of the built-ins print and toStr only
  UNKNOWN = VAL_UNKNOWN // alias used by expression.c
} val_type_t;

typedef struct {
  val_type_t type;
  bool is_modifiable; // var = true, val and parameters = false
  bool is_param;      // function parameter
  int unique_id;      // unique number of the variable (for code generation)
} var_info_t;

typedef struct {
  char *identifier;
  val_type_t type;
} parameter_t;

/*
 * Function or extension method.
 *
 * Parameters (param_count of them, all parameter lists left to right) are
 * available in three views:
 *   parameters        name + type pairs (filled by the parser)
 *   param_types       types only (read by expression.c)
 *   param_names       names only
 * insert_function() and the built-ins fill all three; the symtable then owns
 * them and frees them in destroy_symtable(). Symbols inserted directly with
 * insert_symbol() are copied shallowly and stay owned by the caller.
 *
 * PARAMLISTS:
 *   parameterless     declared without any parameter list (`def answer: Int`),
 *                     called by its name only; param_count is 0
 *   param_list_count  number of parameter lists; 0 means one list with all
 *                     param_count parameters (an ordinary function), so code
 *                     that does not set these fields keeps working
 *   param_list_sizes  number of parameters in each list (param_list_count
 *                     items), e.g. {1, 1, 1} for `def add(a: Int)(b: Int)(c:
 * Int)`
 *
 * EXTKW (kind == SYM_EXT_METHOD):
 *   receiver_type     type of the receiver parameter `extension (value: T)`;
 *                     the receiver is NOT part of the parameters / param_count
 */
typedef struct {
  val_type_t ret_type;
  bool ret_valid;    // ret_type is valid (explicit or already inferred)
  bool explicit_ret; // return type was written in the function header

  int param_count;
  parameter_t *parameters;
  val_type_t *param_types;
  char **param_names;

  bool is_main;
  bool is_builtin;
  bool is_defined;

  bool parameterless;
  int param_list_count;
  int *param_list_sizes;
  val_type_t receiver_type;

  bool owns_params; // internal: parameter arrays are freed by the symtable
} func_info_t;

typedef union {
  var_info_t var;
  func_info_t func;
} sym_details_t;

typedef struct {
  sym_kind_t kind;
  sym_details_t details;
} sym_data_t;

typedef struct {
  stack_t *stack_ptr;
  htab_t *global_scope;
} symtable_t;

typedef struct {
  char *identifier;
  val_type_t type;
  bool is_modifiable;
  bool has_type;
} temp_varval_symbol_t;

typedef struct {
  char *identifier;
  val_type_t return_val;
  parameter_t *parameters;
  int param_count;
} temp_func_symbol_t;

/**
 * @brief Initializes a symtable structure
 * @note Note that symtable is initialized with one scope already (global)
 *       which already contains the built-in functions
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t *symtable_init(void);

/**
 * @brief Opens a new empty scope
 *
 * @param symtab_ptr Pointer to symtable structure
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t *enter_scope(symtable_t *symtab_ptr);

/**
 * @brief Closes the innermost scope
 * @note The global scope can not be closed (returns NULL)
 *
 * @param symtab_ptr Pointer to symtable structure
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t *leave_scope(symtable_t *symtab_ptr);

/**
 * @brief Frees resources used by symtable
 *
 * @param symtab_ptr Pointer to symtable structure
 */
void destroy_symtable(symtable_t *symtab_ptr);

/**
 * @brief Inserts a symbol named key to particular hash table (the one on top),
 * note that data at sym_data_ptr must be filled
 * @note The data is copied shallowly, the key is stored as a pointer
 *
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of symbol
 * @param sym_data_ptr Pointer to sym_data_t, where data is to be read
 * @return symtable_t* Pointer to symtable structure or NULL (also if the name
 * already exists)
 */
symtable_t *insert_symbol(symtable_t *symtab_ptr, htab_key_t key,
                          const sym_data_t *sym_data_ptr);

/**
 * @brief Inserts a function to the global scope (not to the one on top)
 * @note The key is stored as a pointer, function_name must stay allocated.
 *       If only parameters[] is filled, param_types[] and param_names[] are
 *       built from it. The symtable takes ownership of the parameter arrays
 *       (and of the parameter names) on success.
 *
 * @param symtab_ptr Pointer to symtable structure
 * @param function_name Name of the function
 * @param sym_data_ptr Pointer to sym_data_t, where data is to be read
 * @return symtable_t* Pointer to symtable structure or NULL (also if the name
 * already exists)
 */
symtable_t *insert_function(symtable_t *symtab_ptr, char *function_name,
                            sym_data_t *sym_data_ptr);

/**
 * @brief Finds if a symbol is in the current local scope
 *
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t *find_local(symtable_t *symtab_ptr, htab_key_t key);

/**
 * @brief Looks up for a symbol in all scopes (innermost first)
 * @note Same as find_symbol(), kept under this name for expression.c
 *
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t *find_global(symtable_t *symtab_ptr, htab_key_t key);

/**
 * @brief Looks up for a symbol in all scopes (innermost first)
 *
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t *find_symbol(symtable_t *symtab_ptr, htab_key_t key);

/**
 * @brief Stores a copy of the identifier to the buffer
 *
 * @param buff Pointer to the buffer
 * @param identifier Name of the symbol
 */
void add_identifier_buffer(temp_varval_symbol_t *buff, const char *identifier);

/**
 * @brief Converts a type keyword token to val_type_t
 * @note Exits with SYNTAX_ERR if the token is not a type keyword
 *
 * @param token Pointer to the token
 * @return val_type_t Type of the keyword
 */
val_type_t keyword_to_type(token_t *token);

/**
 * @brief Inserts the variable from the buffer to the current scope
 * @note Checks type compatibility (Int to Double is allowed) and redefinition
 *
 * @param symtable Pointer to symtable structure
 * @param varval_buffer Buffer with the variable data
 * @param expr_type Type of the initialization expression
 */
void store_varval_buffer(symtable_t *symtable,
                         temp_varval_symbol_t *varval_buffer,
                         val_type_t expr_type);

/**
 * @brief Gets the global scope
 *
 * @param symtab Pointer to symtable structure
 * @return htab_t* Pointer to the global scope or NULL
 */
htab_t *get_global_scope(symtable_t *symtab);

/**
 * @brief Finds a function in the global scope only
 *
 * @param symtab Pointer to symtable structure
 * @param function_name Name of the function
 * @return sym_data_t* Returns the data about the function or NULL
 */
sym_data_t *find_function(symtable_t *symtab, char *function_name);

/**
 * @brief Inserts all built-in functions to the global scope
 * @note Calling it again (symtable_init() already did) changes nothing
 *
 * @param symtable Pointer to symtable structure
 */
void insert_builtin_functions(symtable_t *symtable);

/**
 * @brief Returns a new unique id (0, 1, 2, ...)
 *
 * @return int Unique id
 */
int get_unique_id(void);

/**
 * @brief Name of a type as written in IFJ26 ("Int", "Double", ...)
 */
static inline const char *val_type_name(val_type_t type) {
  switch (type) {
  case VAL_INT:
    return "Int";
  case VAL_DOUBLE:
    return "Double";
  case VAL_STRING:
    return "String";
  case VAL_BOOLEAN:
    return "Boolean";
  case VAL_UNIT:
    return "Unit";
  case VAL_ANY:
    return "Any";
  default:
    return "?";
  }
}

/**
 * @brief Builds the symtable key of an extension method (EXTKW)
 *
 * Extension methods are stored in the global scope under "<Type>.<name>",
 * e.g. "Int.twice". The same method name may exist for different receiver
 * types, and the '.' keeps the key apart from ordinary functions.
 *
 * @param buf Output buffer
 * @param size Size of buf
 * @param receiver Type of the receiver
 * @param name Method name
 * @return char* buf
 */
static inline char *ext_method_key(char *buf, size_t size, val_type_t receiver,
                                   const char *name) {
  snprintf(buf, size, "%s.%s", val_type_name(receiver), name);
  return buf;
}
#endif
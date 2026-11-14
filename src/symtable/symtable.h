/**
 * @file symtable.h
 * @author Ha Pham
 * @brief Header file for symtable
 */

#ifndef _SYMTABLE_H_
#define _SYMTABLE_H_

#include <stdbool.h>
#include <stdio.h>
#include "../hashtable/include/htab_p.h"
#include "../stack/include/stack_p.h"
#include "../scanner.h"
#define INITIALCAPACITY 512

typedef enum
{
    SYM_VAR,
    SYM_FUNC,
    SYM_EXT_METHOD  // EXTKW: extension method, stored under ext_method_key()
} sym_kind_t;

typedef enum
{
    VAL_INT,
    VAL_DOUBLE,
    VAL_STRING,
    VAL_BOOLEAN,
    VAL_UNIT,
    UNKNOWN,
    VAL_ANY         // parameter type of the built-ins print and toStr only
} val_type_t;

typedef struct
{
    val_type_t type;
    bool is_modifiable;
} var_info_t;

/*
 * Function or extension method.
 *
 * param_types holds all parameters of all parameter lists, left to right
 * (param_count of them).
 *
 * PARAMLISTS:
 *   parameterless     declared without any parameter list (`def answer: Int`),
 *                     called by its name only; param_count is 0
 *   param_list_count  number of parameter lists; 0 means one list with all
 *                     param_count parameters (an ordinary function), so code
 *                     that does not set these fields keeps working
 *   param_list_sizes  number of parameters in each list (param_list_count
 *                     items), e.g. {1, 1, 1} for `def add(a: Int)(b: Int)(c: Int)`
 *
 * EXTKW (kind == SYM_EXT_METHOD):
 *   receiver_type     type of the receiver parameter `extension (value: T)`;
 *                     the receiver is NOT part of param_types / param_count
 */
typedef struct
{
    val_type_t ret_type;
    int param_count;
    val_type_t* param_types;
    bool is_main;
    bool parameterless;
    int param_list_count;
    int* param_list_sizes;
    val_type_t receiver_type;
} func_info_t;

typedef union
{
    var_info_t var;
    func_info_t func;
} sym_details_t;

typedef struct
{
    sym_kind_t kind;
    sym_details_t details;
} sym_data_t;

typedef struct
{
    stack_t* stack_ptr;
}symtable_t;

typedef struct
{
    char* identifier;
    val_type_t type;
    bool is_modifiable;
    bool has_type;
}temp_varval_symbol_t;

typedef struct
{
    char* identifier;
    val_type_t type;
}parameter_t;
typedef struct
{
    char* identifier;
    val_type_t return_val;
    parameter_t* parameters;
    int param_count;
}temp_func_symbol_t;
/**
 * @brief Initializes a symtable structure
 * @note Note that symtable is initialized with one scope already (global)
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t* symtable_init(void);

/**
 * @brief Opens a new empty scope
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t* enter_scope(symtable_t* symtab_ptr);

/**
 * @brief Closes the innermost scope
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t* leave_scope(symtable_t* symtab_ptr);

/**
 * @brief Frees resources used by symtable
 * 
 * @param symtab_ptr Pointer to symtable structure
 */
void destroy_symtable(symtable_t* symtab_ptr);

/**
 * @brief Inserts a symbol named key to particular hash table (the one on top), note that data at sym_data_ptr must be filled
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of symbol
 * @param sym_data_ptr Pointer to sym_data_t, where data is to be read
 * @return symtable_t* Pointer to symtable structure or NULL
 */
symtable_t* insert_symbol(symtable_t* symtab_ptr, htab_key_t key,const sym_data_t* sym_data_ptr);

/**
 * @brief Finds if a symbol is in the current local scope
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t* find_local(symtable_t* symtab_ptr, htab_key_t key);

/**
 * @brief Looks up for a symbol in all scopes
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t* find_global(symtable_t* symtab_ptr, htab_key_t key);

void add_identifier_buffer(temp_varval_symbol_t* buff, char* identifier);

val_type_t keyword_to_type(token_t* token);

void store_varval_buffer(symtable_t* symtable, temp_varval_symbol_t* varval_buffer, val_type_t expr_type);

/**
 * @brief Name of a type as written in IFJ26 ("Int", "Double", ...)
 */
static inline const char* val_type_name(val_type_t type)
{
    switch (type)
    {
    case VAL_INT: return "Int";
    case VAL_DOUBLE: return "Double";
    case VAL_STRING: return "String";
    case VAL_BOOLEAN: return "Boolean";
    case VAL_UNIT: return "Unit";
    case VAL_ANY: return "Any";
    default: return "?";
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
static inline char* ext_method_key(char* buf, size_t size, val_type_t receiver, const char* name)
{
    snprintf(buf, size, "%s.%s", val_type_name(receiver), name);
    return buf;
}
#endif
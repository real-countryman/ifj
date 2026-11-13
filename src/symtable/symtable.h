/**
 * @file symtable.h
 * @author Ha Pham
 * @brief Header file for symtable
 */

#ifndef _SYMTABLE_H_
#define _SYMTABLE_H_

#include <stdbool.h>
#include "../hashtable/include/htab_p.h"
#include "../stack/include/stack_p.h"
#include "../scanner.h"
#define INITIALCAPACITY 512

typedef enum
{
    SYM_VAR,
    SYM_FUNC,
    SYM_EXTW
} sym_kind_t;

typedef enum
{
    VAL_INT,
    VAL_DOUBLE,
    VAL_STRING,
    VAL_BOOLEAN,
    VAL_UNIT,
    VAL_UKNOWN,
    VAL_ANY
} val_type_t;

typedef struct
{
    val_type_t type;
    bool is_modifiable;
} var_info_t;

typedef struct
{
    val_type_t ret_type;
    int param_count;
    val_type_t* param_types;
    bool is_main;
    bool return_value_provided;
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
    stack_t *stack_ptr;
    htab_t *global_scope;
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
sym_data_t* find_symbol(symtable_t* symtab_ptr, htab_key_t key);

void add_identifier_buffer(temp_varval_symbol_t* buff, char* identifier);

val_type_t keyword_to_type(token_t* token);

void store_varval_buffer(symtable_t* symtable, temp_varval_symbol_t* varval_buffer, val_type_t expr_type);

htab_t* get_global_scope(symtable_t* symtab);

sym_data_t* find_function(symtable_t* symtab, char* function_name);
#endif
/**
 * @file symtable.h
 * @author Ha Pham
 * @brief Header file for symtable
 */

#ifndef SYMTABLE_H
#define SYMTABLE_H

#include <stdbool.h>
#include "../hashtable/include/htab_p.h"
#include "../stack/include/stack_p.h"
#include "../scanner.h"
#include "../error.h"
#define INITIALCAPACITY 512

#define ENTERSCOPE() \
    do { \
        if (enter_scope(symtable) == NULL) { \
            exit(INTERN_ERR); \
        } \
    } while (0)

#define LEAVESCOPE() \
    do { \
        if (leave_scope(symtable) == NULL) { \
            exit(INTERN_ERR); \
        } \
    } while (0)

#define MAINCNTAFTERPARSE() \
    do { \
        if(main_count == 0) {\
            exit(SEM_ERR_UNDEF); \
        } \
    } while (0)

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
    VAL_UNKNOWN,    // type not known (yet)
    VAL_ANY         // parameter type of the built-ins print and toStr only
} val_type_t;

typedef struct
{
    val_type_t type;
    bool is_modifiable;     // var = true, val and parameters = false
    bool is_param;          // function parameter
    int unique_id;          // unique number of the variable (for code generation)
} var_info_t;

typedef struct
{
    char* identifier;
    val_type_t type;
}parameter_t;

typedef struct
{
    val_type_t ret_type;
    bool ret_valid;         // ret_type is valid (explicit or already inferred)
    bool explicit_ret;      // return type was written in the function header
    
    int param_count;
    parameter_t* parameters;    // owned by the symtable after insert_function

    bool is_main;
    bool is_builtin;
    bool is_defined;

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
    htab_t* global_scope;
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
 * @brief Inserts a function to the global scope (not to the one on top)
 * @note The key is stored as a pointer, function_name must stay allocated
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param function_name Name of the function
 * @param sym_data_ptr Pointer to sym_data_t, where data is to be read
 * @return symtable_t* Pointer to symtable structure or NULL (also if the name already exists)
 */
symtable_t* insert_function(symtable_t* symtab_ptr, char* function_name, sym_data_t* sym_data_ptr);

/**
 * @brief Finds if a symbol is in the current local scope
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t* find_local(symtable_t* symtab_ptr, htab_key_t key);

/**
 * @brief Finds if a symbol is in the global scope
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t* find_global(symtable_t* symtab_ptr, htab_key_t key);

/**
 * @brief Looks up for a symbol in all scopes
 * 
 * @param symtab_ptr Pointer to symtable structure
 * @param key Name of the symbol
 * @return sym_data_t* Returns the data about the "key" symbol or NULL
 */
sym_data_t* find_symbol(symtable_t* symtab_ptr, htab_key_t key);

/**
 * @brief Stores a copy of the identifier to the buffer
 * 
 * @param buff Pointer to the buffer
 * @param identifier Name of the symbol
 */
void add_identifier_buffer(temp_varval_symbol_t* buff, const char* identifier);

/**
 * @brief Converts a type keyword token to val_type_t
 * @note Exits with SYNTAX_ERR if the token is not a type keyword
 * 
 * @param token Pointer to the token
 * @return val_type_t Type of the keyword
 */
val_type_t keyword_to_type(token_t* token);

/**
 * @brief Inserts the variable from the buffer to the current scope
 * @note Checks type compatibility (Int to Double is allowed) and redefinition
 * 
 * @param symtable Pointer to symtable structure
 * @param varval_buffer Buffer with the variable data
 * @param expr_type Type of the initialization expression
 */
void store_varval_buffer(symtable_t* symtable, temp_varval_symbol_t* varval_buffer, val_type_t expr_type);

/**
 * @brief Gets the global scope
 * 
 * @param symtab Pointer to symtable structure
 * @return htab_t* Pointer to the global scope or NULL
 */
htab_t* get_global_scope(symtable_t* symtab);

/**
 * @brief Finds a function in the global scope
 * 
 * @param symtab Pointer to symtable structure
 * @param function_name Name of the function
 * @return sym_data_t* Returns the data about the function or NULL
 */
sym_data_t* find_function(symtable_t* symtab, char* function_name);

/**
 * @brief Inserts all built-in functions to the global scope
 * 
 * @param symtable Pointer to symtable structure
 */
void insert_builtin_functions(symtable_t* symtable);

/**
 * @brief Returns a new unique id (0, 1, 2, ...)
 * 
 * @return int Unique id
 */
int get_unique_id();
#endif
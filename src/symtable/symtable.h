#ifndef _SYMTABLE_H_
#define _SYMTABLE_H_

#include <stdbool.h>
#include "../hashtable/include/htab_p.h"
#include "../stack/include/stack_p.h"

#define INITIALCAPACITY 512

typedef enum
{
    SYM_VAR,
    SYM_FUNC
} sym_kind_t;

typedef enum
{
    TYPE_INT,
    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_UNIT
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

symtable_t* symtable_init(size_t capacity);

symtable_t* enter_scope(symtable_t* symtab_ptr);

symtable_t* leave_scope(symtable_t* symtab_ptr);

void destroy_symtable(symtable_t* symtab_ptr);

symtable_t* insert_symbol(symtable_t* symtab_ptr, htab_key_t key,const sym_data_t* sym_data_ptr);

sym_data_t* find_local(symtable_t* symtab_ptr, htab_key_t key);

sym_data_t* find_global(symtable_t* symtab_ptr, htab_key_t key);
#endif
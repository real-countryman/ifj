/**
 * @file symtable.c
 * @author Ha Pham
 * @brief Implementation of symtable
 */

#include "symtable.h"


symtable_t* enter_scope(symtable_t* symtab_ptr)
{
    if(symtab_ptr == NULL)
    {
        return NULL;
    }

    htab_t* new_scope_ptr = htab_init(INITIALCAPACITY);
    if(new_scope_ptr == NULL)
    {
        return NULL;
    }

    stack_push(symtab_ptr->stack_ptr, new_scope_ptr);
    return symtab_ptr;
}

symtable_t* leave_scope(symtable_t* symtab_ptr)
{
    if(symtab_ptr == NULL)
    {
        return NULL;
    }

    if(stack_get_top(symtab_ptr->stack_ptr) == get_global_scope(symtab_ptr))
    {
        return NULL;
    }

    htab_destroy(stack_get_top(symtab_ptr->stack_ptr));
    stack_pop(symtab_ptr->stack_ptr);
    return symtab_ptr;
}

void destroy_symtable(symtable_t* symtab_ptr)
{
    if(symtab_ptr == NULL)
    {
        return;
    }
    while(stack_get_top(symtab_ptr->stack_ptr) != NULL)
    {
        htab_destroy(stack_get_top(symtab_ptr->stack_ptr));
        stack_pop(symtab_ptr->stack_ptr);
    }
    stack_destroy(symtab_ptr->stack_ptr);

    free(symtab_ptr);
}

symtable_t* insert_symbol(symtable_t* symtab_ptr, htab_key_t key,const sym_data_t* sym_data_ptr)
{
    if(symtab_ptr == NULL || sym_data_ptr == NULL || key == NULL)
    {
        return NULL;
    }

    if(htab_find(stack_get_top(symtab_ptr->stack_ptr), key) != NULL)
    {
        return NULL;
    }

    htab_pair_t inserted_pair = {.key = key, .value = (htab_value_ptr_t)sym_data_ptr};

    if(htab_insert(stack_get_top(symtab_ptr->stack_ptr),inserted_pair, sizeof(sym_data_t)) == false)
    {
        return NULL;
    }
    return symtab_ptr;
}

symtable_t* insert_function(symtable_t* symtab_ptr, char* function_name, sym_data_t* sym_data_ptr)
{
    if(!symtab_ptr || !function_name || !sym_data_ptr)
    {
        return NULL;
    }

    htab_t* global_scope = get_global_scope(symtab_ptr);

    htab_pair_t* found_pair = htab_find(global_scope, function_name);

    if(found_pair != NULL)
    {
        return NULL;
    }

    htab_pair_t insert_pair = {.key = function_name, .value = (htab_value_ptr_t)sym_data_ptr};

    if(htab_insert(global_scope, insert_pair, sizeof(sym_data_t)) == false)
    {
        return NULL;
    }
    return symtab_ptr;
}


sym_data_t* find_local(symtable_t* symtab_ptr, htab_key_t key)
{
    if(symtab_ptr == NULL || key == NULL)
    {
        return NULL;
    }

    htab_pair_t* find_pair = htab_find(stack_get_top(symtab_ptr->stack_ptr), key);

    if(find_pair == NULL)
    {
        return NULL;
    }

    return find_pair->value;
}

sym_data_t* find_global(symtable_t* symtab_ptr, htab_key_t key)
{
    if(symtab_ptr == NULL || key == NULL)
    {
        return NULL;
    }

    htab_pair_t* find_pair = htab_find(symtab_ptr->global_scope, key);
    if(find_pair == NULL)
    {
        return NULL;
    }

    return find_pair->value;
}


static void restore_stack(stack_t* tmp_stack, stack_t* to_restore)
{
    while(stack_get_top(tmp_stack) != NULL)
    {
        stack_push(to_restore, stack_get_top(tmp_stack));
        stack_pop(tmp_stack);
    }

    stack_destroy(tmp_stack);
}

sym_data_t* find_symbol(symtable_t* symtab_ptr, htab_key_t key)
{
    if(symtab_ptr == NULL || key == NULL)
    {
        return NULL;   
    }

    stack_t* temp_stack = stack_init(INITIALCAPACITY);

    if(temp_stack == NULL)
    {
        return NULL;
    }

    while(stack_get_top(symtab_ptr->stack_ptr) != NULL)
    {
        htab_pair_t* find_pair = htab_find(stack_get_top(symtab_ptr->stack_ptr),key);
        
        if(find_pair == NULL)
        {
            stack_push(temp_stack, stack_get_top(symtab_ptr->stack_ptr));
            stack_pop(symtab_ptr->stack_ptr);
        }
        else
        {
            restore_stack(temp_stack, symtab_ptr->stack_ptr);
            return find_pair->value;
        }
    }
    restore_stack(temp_stack, symtab_ptr->stack_ptr);
    return NULL;
}

void add_identifier_buffer(temp_varval_symbol_t* buff, const char* identifier)
{
    if(buff == NULL || identifier == NULL)
    {
        return;
    }

    if(buff->identifier != NULL)
    {
        free(buff->identifier);
    }

    buff->identifier = strdup(identifier);

    if(buff->identifier == NULL)
    {
        exit(INTERN_ERR);
    }
}

val_type_t keyword_to_type(token_t* token)
{
    switch(token->type)
    {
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
        exit(SYNTAX_ERR);
    }
}

void store_varval_buffer(symtable_t* symtable, temp_varval_symbol_t* varval_buffer, val_type_t expr_type)
{
    sym_data_t inserted_symbol = {.kind = SYM_VAR, .details.var.is_modifiable = varval_buffer->is_modifiable, .details.var.is_param = false, .details.var.unique_id = get_unique_id()};

    if(varval_buffer->has_type == false)
    {
        inserted_symbol.details.var.type = expr_type;
    }
    else
    {
        if((varval_buffer->type != expr_type) && !((varval_buffer->type == VAL_DOUBLE) && expr_type == VAL_INT))
        {
            exit(SEM_ERR_COMP);
        }
        inserted_symbol.details.var.type = varval_buffer->type;
    }
    if (varval_buffer->identifier != NULL && find_local(symtable, varval_buffer->identifier) != NULL)
        exit(SEM_ERR_REDEF);
    if(insert_symbol(symtable, varval_buffer->identifier, &inserted_symbol) == NULL)
    {
        exit(INTERN_ERR);
    }
    varval_buffer->has_type = false;
    varval_buffer->identifier = NULL;

}

htab_t* get_global_scope(symtable_t* symtab)
{
    if(symtab == NULL)
    {
        return NULL;
    }

    return symtab->global_scope;
}

sym_data_t* find_function(symtable_t* symtab, char* function_name)
{
    if(symtab == NULL || function_name == NULL)
    {
        return NULL;
    }

    htab_pair_t* found_pair = htab_find(get_global_scope(symtab), function_name);

    if(found_pair == NULL || (*(sym_data_t*)found_pair->value).kind != SYM_FUNC)
    {
        return NULL;
    }

    return found_pair->value;
}

static void insert_builtin_function(symtable_t* symtable, char* function_name, int param_count, char** param_names, val_type_t* param_types, val_type_t ret_type)
{
    sym_data_t symbol_data_buffer = {.kind = SYM_FUNC, .details.func.explicit_ret = true, .details.func.is_builtin = true, .details.func.is_defined = true, .details.func.is_main = false, .details.func.ret_valid = true};

    symbol_data_buffer.details.func.param_count = param_count;
    symbol_data_buffer.details.func.ret_type = ret_type;
    symbol_data_buffer.details.func.parameters = NULL;

    if(param_count > 0)
    {
        symbol_data_buffer.details.func.parameters = malloc(sizeof(parameter_t) * param_count);
        if(symbol_data_buffer.details.func.parameters == NULL)
        {
            exit(INTERN_ERR);
        }

        for(int i = 0; i < param_count; i++)
        {
            symbol_data_buffer.details.func.parameters[i].identifier = strdup(param_names[i]);
            if(symbol_data_buffer.details.func.parameters[i].identifier == NULL)
            {
                exit(INTERN_ERR);
            }
            symbol_data_buffer.details.func.parameters[i].type = param_types[i];
        }
    }

    if(insert_symbol(symtable, function_name, &symbol_data_buffer) == NULL)
    {
        for(int i = 0; i < param_count; i++)
        {
            free(symbol_data_buffer.details.func.parameters[i].identifier);
        }
        free(symbol_data_buffer.details.func.parameters);
    }
}

void insert_builtin_functions(symtable_t* symtable)
{

    insert_builtin_function(symtable, "readLine", 0, NULL, NULL, VAL_STRING);
    
    insert_builtin_function(symtable, "readInt", 0, NULL, NULL, VAL_INT);

    insert_builtin_function(symtable, "readDouble", 0, NULL, NULL, VAL_DOUBLE);

    char* print_names[] = {"value"};
    val_type_t print_types[] = {VAL_ANY};
    insert_builtin_function(symtable, "print", 1, print_names, print_types, VAL_UNIT);

    char* tostr_names[] = {"value"};
    val_type_t tostr_types[] = {VAL_ANY};
    insert_builtin_function(symtable, "toStr", 1, tostr_names, tostr_types, VAL_STRING);

    char* toint_names[] = {"value"};
    val_type_t toint_types[] = {VAL_DOUBLE};
    insert_builtin_function(symtable, "toInt", 1, toint_names, toint_types, VAL_INT);

    char* strlen_names[] = {"value"};
    val_type_t strlen_types[] = {VAL_STRING};
    insert_builtin_function(symtable, "strLength", 1, strlen_names, strlen_types, VAL_INT);

    char* substr_names[] = {"value", "start", "end"};
    val_type_t substr_types[] = {VAL_STRING, VAL_INT, VAL_INT};
    insert_builtin_function(symtable, "subStr", 3, substr_names, substr_types, VAL_STRING);

    char* ord_names[] = {"value", "index"};
    val_type_t ord_types[] = {VAL_STRING, VAL_INT};
    insert_builtin_function(symtable, "ord", 2, ord_names, ord_types, VAL_INT);

    char* chr_names[] = {"code"};
    val_type_t chr_types[] = {VAL_INT};
    insert_builtin_function(symtable, "chr", 1, chr_names, chr_types, VAL_STRING);
}

symtable_t* symtable_init(void)
{
    
    symtable_t* ret_ptr = (symtable_t*)malloc(sizeof(symtable_t));
    if(ret_ptr == NULL)
    {
        return NULL;
    }

    ret_ptr->stack_ptr = stack_init(INITIALCAPACITY);

    if(ret_ptr->stack_ptr == NULL)
    {
        free(ret_ptr);
        return NULL;
    }
    
    if(enter_scope(ret_ptr) == NULL)
    {
        stack_destroy(ret_ptr->stack_ptr);
        free(ret_ptr);
        return NULL;
    }
    ret_ptr->global_scope = stack_get_top(ret_ptr->stack_ptr);

    insert_builtin_functions(ret_ptr);
    return ret_ptr;
}

int get_unique_id()
{
    static int unique_id = 0;

    return unique_id++;
}
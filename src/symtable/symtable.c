/**
 * @file symtable.c
 * @author Ha Pham
 * @brief Implementation of symtable
 */

#include "symtable.h"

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
    return ret_ptr;
}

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

    htab_pair_t inserted_pair = {.key = key, .value = sym_data_ptr};

    if(htab_insert(stack_get_top(symtab_ptr->stack_ptr),inserted_pair, sizeof(sym_data_t)) == false)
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
    sym_data_t inserted_symbol = {.kind = SYM_VAR, .details.var.is_modifiable = varval_buffer->is_modifiable};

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
    if(insert_symbol(symtable, varval_buffer->identifier, &inserted_symbol) == NULL)
    {
        exit(INTERN_ERR);
    }
    varval_buffer->has_type = false;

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
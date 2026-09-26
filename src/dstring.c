#include "dstring.h"
#include <error.h>
#include <stdlib.h>
int init_dstring(dstring_t* dstr_ptr)
{
    if(dstr_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }
    
    dstr_ptr->string = (char*)malloc(sizeof(char) * DEFAULT_CAPACITY);
    if(dstr_ptr->string == NULL)
    {
        fprintf(stderr, "Failed allocation for dstr_ptr in %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }

    dstr_ptr->capacity = DEFAULT_CAPACITY;
    dstr_ptr->cur = 0;
    return EXIT_SUCCESS;
}

void free_dstring(dstring_t* dstr_ptr)
{
    if(dstr_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n",__FUNCTION__);
        exit(INTERN_ERR);
    }

    free(dstr_ptr->string);
    dstr_ptr->string = NULL;
    dstr_ptr->capacity = 0;
    dstr_ptr->cur = 0;
}

void clear_dstring(dstring_t* dstr_ptr)
{
    if(dstr_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }

    dstr_ptr->string[0] = '\0';
    dstr_ptr->cur = 0;
}

void append_char_dstring(dstring_t* dstr_ptr, char added_char)
{
    if(dstr_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }
    
    if((dstr_ptr->cur + 2) > dstr_ptr->capacity)
    {
        char* realloc_ptr = realloc((void*)dstr_ptr->string, dstr_ptr->capacity*2);
        if(realloc_ptr == NULL)
        {
            fprintf(stderr, "Failed reallocation in %s\n", __FUNCTION__);
            exit(INTERN_ERR);
        }
        dstr_ptr->capacity = dstr_ptr->capacity*2;
        dstr_ptr->string = realloc_ptr;
    }

    dstr_ptr->string[dstr_ptr->cur] = added_char;
    dstr_ptr->string[dstr_ptr->cur+1] = '\0';
    dstr_ptr->cur++;
}

int cmp_const_dstring(const dstring_t* dstr_ptr_1, const dstring_t* dstr_ptr_2)
{
    if(dstr_ptr_1 == NULL || dstr_ptr_2 == NULL || dstr_ptr_1->string == NULL || dstr_ptr_2->string == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }

    if(dstr_ptr_1->cur == dstr_ptr_2->cur)
    {
        int ret_val = strncmp(dstr_ptr_1->string, dstr_ptr_2->string, dstr_ptr_1->cur);
        if(ret_val == 0)
        {
            return 0;
        }
        else
        {
            return -1;
        }
    }
    
    return -1;

}
int cpy_const_dstring(const dstring_t* src_ptr, dstring_t* dest_ptr)
{
    if(src_ptr == NULL || dest_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    } 
    
    if(dest_ptr == src_ptr)
    {
        return 0;
    }

    const char* str1 = src_ptr->string;

    while(src_ptr->cur + 1 > dest_ptr->capacity)
    {
        char* realloc_ptr = realloc(dest_ptr->string, dest_ptr->capacity*2);
        if(realloc_ptr == NULL)
        {
            fprintf(stderr, "Reallocation failed at %s\n", __FUNCTION__);
            exit(INTERN_ERR);
        }
        dest_ptr->string = realloc_ptr;
        dest_ptr->capacity = dest_ptr->capacity*2;
    }
    
    strcpy(dest_ptr->string, str1);
    dest_ptr->cur = src_ptr->cur;
    return 0;
}

int cmp_dstring_str(const dstring_t* dstr_ptr, const char* str)
{
    if(dstr_ptr == NULL || dstr_ptr->string == NULL || str == NULL)
    {
        fprintf(stderr, "NULL passed int %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }

   return strcmp((const char*)dstr_ptr->string, str);
}

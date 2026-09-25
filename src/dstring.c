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
    if(dstr_ptr_1 == NULL || dstr_ptr_2 == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    }
    const char* dstr_const_ptr_1 = (const char*)dstr_ptr_1->string;
    const char* dstr_const_ptr_2 = (const char*)dstr_ptr_2->string;
    int matches = strcmp(dstr_const_ptr_1, dstr_const_ptr_2);
    if(matches == 0)
    {
        return 0;
    }
    else
    {
        return matches;
    }
}
int cpy_const_dstring(const dstring_t* src_ptr, dstring_t* dest_ptr)
{
    if(src_ptr == NULL || dest_ptr == NULL)
    {
        fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
        exit(INTERN_ERR);
    } 
    
    const char* str1 = src_ptr->string;

    if(src_ptr->cur > dest_ptr->capacity)
    {
        char* realloc_ptr = realloc(dest_ptr->string, dest_ptr->capacity*2);
        if(realloc_ptr == NULL)
        {
            fprintf(stderr, "Passed NULL into %s\n", __FUNCTION__);
            exit(INTERN_ERR);
        }
        dest_ptr->string = realloc_ptr;
        dest_ptr->capacity = dest_ptr->capacity*2;
    }
    
    char* val = strcpy(dest_ptr->string, str1);
    if(val != dest_ptr->string)
    {
        fprintf(stderr, "Failed string copy at %s\n", __FUNCTION__);
        return -1;
    }
    else
    {
        return 0;
    }
}

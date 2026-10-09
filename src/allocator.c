/**
 * @file allocator.c
 * @brief Implementation for memory management
 * @author Ha Pham xphamha00
 */

#include "allocator.h"
#include <stdlib.h>

alloc_list_t* init_alloc_list()
{
    alloc_list_t* ret_ptr = (alloc_list_t*)malloc(sizeof(alloc_list_t));
    if(ret_ptr == NULL)
    {
        fprintf(stderr, "Failed allocation at init_alloc_list()\n");
        return NULL;
    }

    ret_ptr->first = NULL;
    return ret_ptr;
}

node_t* insert_alloc_list(void* ptr_to_insert, alloc_list_t* list_ptr)
{
    if(list_ptr == NULL)
    {    
        fprintf(stderr, "list_ptr must not be NULL [insert_alloc_list()]\n");
        return NULL;
    }

    node_t* new_node_ptr = (node_t*)malloc(sizeof(node_t));
    if(new_node_ptr == NULL)
    {
        fprintf(stderr, "Failed allocation in insert_alloc_list()\n");
        return NULL;
    }

    new_node_ptr->ptr = ptr_to_insert;
    new_node_ptr->next_ptr = list_ptr->first;
    list_ptr->first = new_node_ptr;
    return new_node_ptr;
}

int free_all (alloc_list_t* list_ptr)
{
    if(list_ptr == NULL)
    {    
        fprintf(stderr, "list_ptr must not be NULL [free_all()]\n");
        return EXIT_FAILURE;
    }

    node_t* current_node = list_ptr->first;

    while(current_node != NULL)
    {
        node_t* next_node = current_node->next_ptr;
        free(current_node->ptr);
        free(current_node);
        current_node = next_node;
    }
    free(list_ptr);
    return EXIT_SUCCESS;
}

int update_alloc_ptr(alloc_list_t* list_ptr, void* old_ptr, void* new_ptr)
{
    if(list_ptr == NULL)
    {
        fprintf(stderr, "list_ptr must not be NULL [update_alloc_ptr()]\n");
        return EXIT_FAILURE;
    }

    node_t* current_node = list_ptr->first;

    while(current_node != NULL)
    {
        if(current_node->ptr == old_ptr)
        {
            current_node->ptr = new_ptr;
            return EXIT_SUCCESS;
        }
        current_node = current_node->next_ptr;
    }
    return EXIT_FAILURE;
}

int remove_ptr(alloc_list_t* list_ptr, void* ptr_to_remove)
{

    if(list_ptr == NULL)
    {
        fprintf(stderr, "list_ptr must not be NULL [update_alloc_ptr()]\n");
        return EXIT_FAILURE;
    }

    node_t* current_node = list_ptr->first;
    node_t* previous_node = NULL;
    while(current_node != NULL)
    {
        if(current_node->ptr == ptr_to_remove)
        {
            if(previous_node != NULL)
            {
                previous_node->next_ptr = current_node->next_ptr;
                free(current_node);
                return EXIT_SUCCESS;
            }
            else
            {
                list_ptr->first = current_node->next_ptr;
                free(current_node);
                return EXIT_SUCCESS;
            }
        }

        previous_node = current_node;
        current_node = current_node->next_ptr;
    }
    return EXIT_FAILURE;
}

//End allocator.c

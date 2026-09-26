/**
 * @file src/dstring.h
 * @brief Defines interface for dynamic string
 * @author Ha Pham
 */

#include <stdio.h>
#include <stdlib.h>
#include "error.h"
#include <string.h>
#ifndef _DSTRING_H
#define _DSTRING_H

#define DEFAULT_CAPACITY 1024

typedef struct
{
    char* string;       //Pointer to the first character of the string
    size_t capacity;    //Current capacity
    size_t cur;         //Current amount of characters
}dstring_t;

/**
 * @brief Initializes dynamic string structure
 * @param dstr_ptr Pointer to dynamic string structure
 * @return EXIT_SUCCES on success - INTERN_ERR on failure
 */
int init_dstring(dstring_t* dstr_ptr);

/**
 * @brief Deallocates dynamic string resources
 * @param dstr_ptr Pointer to dynamic string structure
 */
void free_dstring(dstring_t* dstr_ptr);

/**
 * @brief Clears dynamic string - does not reallocate to default size!
 * @param dstr_ptr Pointer to dynamic string structure
 */
void clear_dstring(dstring_t* dstr_ptr);

/**
 * @brief Append a character to a dynamic string
 * @param dstr_ptr Pointer to dynamic string structure
 * @param added_char Character to be added to dynamic string
 */
void append_char_dstring(dstring_t* dstr_ptr, char added_char);

/**
 * @brief Compares two constant dynamic strings
 * @param dstr_ptr_1 Const pointer to dynamic string structure to be compared with the other dynamic string
 * @param dstr_ptr_2 -||-
 * @return Integer less than, equal to, or greater than zero if the dynamic string1 is less than, matched, or greater than the compared string2
 */
int cmp_const_dstring(const dstring_t* dstr_ptr_1, const dstring_t* dstr_ptr_2);

/**
 * @brief Compares dstring with a string
 * @param dstr_ptr Pointer to dynamic string 
 * @param str String
 * @return int TODO
 */
int cmp_dstring_str(const dstring_t* dstr_ptr, const char* str);

/**
 * @brief Copies one dynamic string to other
 * @param src_ptr String to be copied
 * @param dest_ptr String to be copied to
 * @return 0 on success, INTERN_ERR on failure
 */
int cpy_const_dstring(const dstring_t* src_ptr, dstring_t* dest_ptr);

#endif

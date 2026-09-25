/**
 * @file src/scanner.h
 * @brief Header file for scanner, defines interface for lexical analysis
 * @author Ha Pham
 */

#ifndef _SCANNER_H
#define _SCANNER_H

typedef enum
{
    TYPE_IDENTIFIER,
    TYPE_KEYWORD,
    TYPE_INT,
    TYPE_DOUBLE,
    TYPE_STRING,
    TYPE_MULTILINE_STRING,
    TYPE_UNIT,
    TYPE_LINE_COMMENT,
    TYPE_BLOCK_COMMENT,

    //Operators
    TYPE_PLUS,
    TYPE_MINUS,
    TYPE_MUL,
    TYPE_DIV,
    TYPE_LT,
    TYPE_LEQ,
    TYPE_GT,
    TYPE_GEQ,
    TYPE_EQ,
    TYPE_NEQ,
    TYPE_ASSIGN,
    TYPE_LPAREN,
    TYPE_RPAREN

}TokenType;

typedef enum
{
    KEYWORD_DEF,
    KEYWORD_DO,
    KEYWORD_DOUBLE,
    KEYWORD_ELSE,
    KEYWORD_IF,
    KEYWORD_IMPORT,
    KEYWORD_INT,
    KEYWORD_RETURN,
    KEYWORD_STRING,
    KEYWORD_THEN,
    KEYWORD_UNIT,
    KEYWORD_VAL,
    KEYWORD_VAR,
    KEYWORD_WHILE,
    KEYWORD_BOOLEAN,
    KEYWORD_CASE,
    KEYWORD_CLASS,
    KEYWORD_EXTENSION,
    KEYWORD_FOR,
    KEYWORD_LIST,
    KEYWORD_MATCH,
    KEYWORD_TYPE
}Keyword;

//Only 1 attribute per token -> union type
typedef union
{
    char* string; //MAKE IT DYNAMIC IN THE FUTURE! (nafukovaci pole)
    int integer;
    double decimal;
    Keyword keyword;
}Attribute;


typedef struct
{
    TokenType type;
    Attribute* att;     //Possible multiple attributes -> pointer to attribute
}token_t;

/**
 * @brief Main scanning function
 * @param token_ptr Writes output to this adress
 * @return 0 on success, SCANNER_ERR on failure
 */
int get_next_token(token_t* token_ptr);

#endif

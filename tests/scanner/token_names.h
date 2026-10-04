/**
 * @file tests/unit/token_names.h
 * @brief Maps the token names used by scanner-todo-tests.c to the enumerators
 *        of scanner.h. Tokens that scanner.h does not define yet keep a
 *        sentinel value, so their tests compile and fail at runtime (RED).
 *        When you add such a token, replace its sentinel by the enumerator.
 *
 * AI-ASSISTED (Claude). Prompt: "Generate Makefile-integrated TDD unit tests
 * for the IFJ26 lexer and dynamic string module based on the attached spec."
 */
#ifndef TOKEN_NAMES_H
#define TOKEN_NAMES_H

/* Defined in scanner.h */
#define TOK_PLUS TYPE_PLUS
#define TOK_MINUS TYPE_MINUS
#define TOK_STAR TYPE_MUL
#define TOK_SLASH TYPE_DIV
#define TOK_LT TYPE_LT
#define TOK_LE TYPE_LEQ
#define TOK_GT TYPE_GT
#define TOK_GE TYPE_GEQ
#define TOK_EQ TYPE_EQ
#define TOK_NE TYPE_NEQ
#define TOK_ASSIGN TYPE_ASSIGN
#define TOK_LPAREN TYPE_LPAREN
#define TOK_RPAREN TYPE_RPAREN
#define TOK_EOL TYPE_LF         /* skipped by the test helpers */
#define TOK_INDENT TYPE_INDENT  /* skipped by the test helpers */

/* Punctuation: TYPE_SEPERATOR is the comma. */
#define TOK_COMMA TYPE_SEPERATOR
#define TOK_COLON TYPE_COLON
#define TOK_SEMI TYPE_SEMICOLON
#define TOK_AT TYPE_AT
#define TOK_DOT TYPE_DOT
#define TOK_DEDENT (-121)

/* Extensions BOOLTHEN / CONTROL: not in scanner.h yet -> sentinels (RED).
 * Replace by your enumerators once they exist. */
#define TOK_NOT (-122)   /* !  */
#define TOK_AND (-123)   /* && */
#define TOK_OR (-124)    /* || */
#define TOK_ARROW (-125) /* <- */

/* Keywords added by extensions (att.keyword values), sentinels until added
 * to the Keyword enum: Boolean (BOOLTHEN), for (CONTROL), extension (EXTKW). */
#define KW_BOOLEAN (-201)
#define KW_FOR (-202)
#define KW_EXTENSION (-203)

#endif

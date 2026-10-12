/**
 * @file tests/unit/scanner-todo-tests.c
 * @brief TDD "red" tests: lexer features required by the IFJ26 spec that the
 *        scanner does not implement yet (operators, punctuation, comments,
 *        tab indentation error, prolog, @main, indents/dedents).
 *
 * Token names come from token_names.h (see the comment there). The lexer may
 * or may not emit EOL/INDENT/DEDENT tokens; those are skipped by the helpers.
 * Run with `make test-todo`. Move a group into scanner-tests.c once green.
 *
 * AI-ASSISTED (Gemini; tests revised against the spec with Claude). Prompt: "Generate Makefile-integrated TDD unit tests
 * for the IFJ26 lexer and dynamic string module based on the attached spec."
 */
#include "lextest.h"
#include "token_names.h"

#define T(name) X_TOK(TOK_##name)

static void test_operators_single(void) {
  SEQ("+", T(PLUS), X_EOF);
  SEQ("-", T(MINUS), X_EOF);
  SEQ("*", T(STAR), X_EOF);
  SEQ("/", T(SLASH), X_EOF);
  SEQ("<", T(LT), X_EOF);
  SEQ("<=", T(LE), X_EOF);
  SEQ(">", T(GT), X_EOF);
  SEQ(">=", T(GE), X_EOF);
  SEQ("==", T(EQ), X_EOF);
  SEQ("!=", T(NE), X_EOF);
  SEQ("=", T(ASSIGN), X_EOF);
}

static void test_operators_longest_match(void) {
  SEQ("= =", T(ASSIGN), T(ASSIGN), X_EOF);
  SEQ("<==", T(LE), T(ASSIGN), X_EOF);
  SEQ("!==", T(NE), T(ASSIGN), X_EOF);
  SEQ("===", T(EQ), T(ASSIGN), X_EOF);
  SEQ("< =", T(LT), T(ASSIGN), X_EOF);
  SEQ(">==", T(GE), T(ASSIGN), X_EOF);
  SEQ("++", T(PLUS), T(PLUS), X_EOF); /* base spec only; LISTS makes '++' one token */
  SEQ("--", T(MINUS), T(MINUS), X_EOF);
}

static void test_operators_in_expressions(void) {
  SEQ("1+2", X_INT(1), T(PLUS), X_INT(2), X_EOF);
  SEQ("1-2", X_INT(1), T(MINUS), X_INT(2), X_EOF);
  SEQ("a*b", X_ID("a"), T(STAR), X_ID("b"), X_EOF);
  SEQ("a/b", X_ID("a"), T(SLASH), X_ID("b"), X_EOF);
  SEQ("a<b", X_ID("a"), T(LT), X_ID("b"), X_EOF);
  SEQ("a<=b", X_ID("a"), T(LE), X_ID("b"), X_EOF);
  SEQ("a>=b", X_ID("a"), T(GE), X_ID("b"), X_EOF);
  SEQ("a==b", X_ID("a"), T(EQ), X_ID("b"), X_EOF);
  SEQ("a!=b", X_ID("a"), T(NE), X_ID("b"), X_EOF);
  SEQ("a=b", X_ID("a"), T(ASSIGN), X_ID("b"), X_EOF);
  SEQ("x=-1", X_ID("x"), T(ASSIGN), T(MINUS), X_INT(1), X_EOF);
  SEQ("-5", T(MINUS), X_INT(5), X_EOF); /* negative literal = unary minus + literal */
  SEQ("- 5", T(MINUS), X_INT(5), X_EOF);
  SEQ("a+-b", X_ID("a"), T(PLUS), T(MINUS), X_ID("b"), X_EOF);
  SEQ("3.5-1.5", X_DBL(3.5), T(MINUS), X_DBL(1.5), X_EOF);
  SEQ("1e3-1", X_DBL(1000.0), T(MINUS), X_INT(1), X_EOF);
  SEQ("(1+2)*3", T(LPAREN), X_INT(1), T(PLUS), X_INT(2), T(RPAREN), T(STAR),
      X_INT(3), X_EOF);
}

static void test_punctuation(void) {
  SEQ("(", T(LPAREN), X_EOF);
  SEQ(")", T(RPAREN), X_EOF);
  SEQ(",", T(COMMA), X_EOF);
  SEQ(":", T(COLON), X_EOF);
  SEQ(";", T(SEMI), X_EOF);
  SEQ("()", T(LPAREN), T(RPAREN), X_EOF); /* Unit literal */
  SEQ("(a, b)", T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(RPAREN), X_EOF);
  SEQ("a;b", X_ID("a"), T(SEMI), X_ID("b"), X_EOF);
  SEQ("x:Int", X_ID("x"), T(COLON), X_KW(KEYWORD_INT), X_EOF);
  SEQ("f(\"s\")", X_ID("f"), T(LPAREN), X_STR("s"), T(RPAREN), X_EOF);
}

static void test_prolog_and_main(void) {
  SEQ("import ifj26.*", X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
      X_EOF);
  SEQ("import   ifj26 . *", X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT),
      T(STAR), X_EOF);
  /* suggested design: '@' token followed by the identifier `main` */
  SEQ("@main", T(AT), X_ID("main"), X_EOF);
  SEQ("@main def run(): Unit", T(AT), X_ID("main"), X_KW(KEYWORD_DEF),
      X_ID("run"), T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), X_EOF);
}

static void test_statement_streams(void) {
  SEQ("def factorial(n: Int): Int =", X_KW(KEYWORD_DEF), X_ID("factorial"),
      T(LPAREN), X_ID("n"), T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON),
      X_KW(KEYWORD_INT), T(ASSIGN), X_EOF);
  SEQ("val x: Int = 5", X_KW(KEYWORD_VAL), X_ID("x"), T(COLON),
      X_KW(KEYWORD_INT), T(ASSIGN), X_INT(5), X_EOF);
  SEQ("var s = \"a\" + \"b\"", X_KW(KEYWORD_VAR), X_ID("s"), T(ASSIGN),
      X_STR("a"), T(PLUS), X_STR("b"), X_EOF);
  SEQ("x = f(1, 2.5)", X_ID("x"), T(ASSIGN), X_ID("f"), T(LPAREN), X_INT(1),
      T(COMMA), X_DBL(2.5), T(RPAREN), X_EOF);
  SEQ("val u = ()", X_KW(KEYWORD_VAL), X_ID("u"), T(ASSIGN), T(LPAREN),
      T(RPAREN), X_EOF);
  SEQ("while i > 1 do", X_KW(KEYWORD_WHILE), X_ID("i"), T(GT), X_INT(1),
      X_KW(KEYWORD_DO), X_EOF);
  SEQ("if a < b then x else y", X_KW(KEYWORD_IF), X_ID("a"), T(LT),
      X_ID("b"), X_KW(KEYWORD_THEN), X_ID("x"), X_KW(KEYWORD_ELSE), X_ID("y"),
      X_EOF);
}

static void test_line_comments(void) {
  SEQ("foo // comment", X_ID("foo"), X_EOF);
  SEQ("// only a comment", X_EOF);
  SEQ("//", X_EOF);
  SEQ("a // b /* c", X_ID("a"), X_EOF); /* line comment hides block opener */
  SEQ("a //b\nc", X_ID("a"), X_ID("c"), X_EOF);
  SEQ("1 // x", X_INT(1), X_EOF);
  SEQ("\"a\" // x", X_STR("a"), X_EOF);
}

static void test_block_comments(void) {
  SEQ("foo /* c */ bar", X_ID("foo"), X_ID("bar"), X_EOF);
  SEQ("foo/* c */bar", X_ID("foo"), X_ID("bar"), X_EOF); /* acts as whitespace */
  SEQ("1 /* c */ 2", X_INT(1), X_INT(2), X_EOF);
  SEQ("/* c */", X_EOF);
  SEQ("/**/ x", X_ID("x"), X_EOF);
  SEQ("/* a /* b */ c */ x", X_ID("x"), X_EOF); /* nesting */
  SEQ("/* /* /* */ */ */ x", X_ID("x"), X_EOF);
  SEQ("a /* // */ b", X_ID("a"), X_ID("b"), X_EOF);
  SEQ("x /* a\nb */\ny", X_ID("x"), X_ID("y"), X_EOF);
}

static void test_block_comments_invalid(void) {
  SEQ("/* unterminated", X_ERR);
  SEQ("/*", X_ERR);
  SEQ("/* /* inner closed */", X_ERR); /* nested, outer not closed */
  SEQ("a /* x", X_ID("a"), X_ERR);
  SEQ("/* a\nb */ x", X_ERR); /* tokens after a multi-line comment on its last line */
}

static void test_comments_vs_division(void) {
  SEQ("a / b", X_ID("a"), T(SLASH), X_ID("b"), X_EOF);
  SEQ("a/b", X_ID("a"), T(SLASH), X_ID("b"), X_EOF);
  SEQ("a //b", X_ID("a"), X_EOF);
  SEQ("a / /* c */ b", X_ID("a"), T(SLASH), X_ID("b"), X_EOF);
  SEQ("a */ b", X_ID("a"), T(STAR), T(SLASH), X_ID("b"), X_EOF);
}

static void test_tabs_in_indentation(void) {
  SEQ("\tfoo", X_ERR); /* tab at the start of a non-empty line */
  SEQ("  \tfoo", X_ERR);
  SEQ("foo\n\tbar", X_ID("foo"), X_ERR);
  SEQ("foo\tbar", X_ID("foo"), X_ID("bar"), X_EOF); /* tab inside a line is fine */
  SEQ("\t\nfoo", X_ID("foo"), X_EOF);               /* tab-only line = blank */
}

/* ------------------------------------------------ indent / dedent tests --- */

static void test_indent_basic(void) {
  /* Simple single-level indented block */
  SEQ("a\n"
      "  b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* 4-space indentation */
  SEQ("a\n"
      "    b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* Multiple statements on the same indentation level */
  SEQ("a\n"
      "  b\n"
      "  c\n"
      "  d\n"
      "e",
      X_ID("a"), T(INDENT), X_ID("b"), X_ID("c"), X_ID("d"), T(DEDENT),
      X_ID("e"), X_EOF);

  /* Multiple statements on the same line separated by semicolon */
  SEQ("a\n"
      "  b; c\n"
      "d",
      X_ID("a"), T(INDENT), X_ID("b"), T(SEMI), X_ID("c"), T(DEDENT),
      X_ID("d"), X_EOF);
}

static void test_indent_nested(void) {
  /* Stepwise nesting: 0 -> 2 -> 4 -> 2 -> 0 */
  SEQ("a\n"
      "  b\n"
      "    c\n"
      "  d\n"
      "e",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(DEDENT),
      X_ID("d"), T(DEDENT), X_ID("e"), X_EOF);

  /* 3 levels of nesting: 0 -> 2 -> 4 -> 6 -> 4 -> 2 -> 0 */
  SEQ("a\n"
      "  b\n"
      "    c\n"
      "      d\n"
      "    e\n"
      "  f\n"
      "g",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(INDENT),
      X_ID("d"), T(DEDENT), X_ID("e"), T(DEDENT), X_ID("f"), T(DEDENT),
      X_ID("g"), X_EOF);
}

static void test_dedent_multi_level(void) {
  /* Jump from 2 levels deep directly back to 0: emits 2 DEDENTs */
  SEQ("a\n"
      "  b\n"
      "    c\n"
      "d",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(DEDENT),
      T(DEDENT), X_ID("d"), X_EOF);

  /* Jump from 3 levels deep back to level 1: emits 2 DEDENTs, then 1 DEDENT to 0 */
  SEQ("a\n"
      "  b\n"
      "    c\n"
      "      d\n"
      "  e\n"
      "f",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(INDENT),
      X_ID("d"), T(DEDENT), T(DEDENT), X_ID("e"), T(DEDENT), X_ID("f"), X_EOF);

  /* Jump from 3 levels deep directly back to 0: emits 3 consecutive DEDENTs */
  SEQ("a\n"
      "  b\n"
      "    c\n"
      "      d\n"
      "e",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(INDENT),
      X_ID("d"), T(DEDENT), T(DEDENT), T(DEDENT), X_ID("e"), X_EOF);
}

static void test_dedent_at_eof(void) {
  /* Indented block ending at EOF without trailing newline */
  SEQ("a\n"
      "  b",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_EOF);

  /* Indented block ending at EOF with trailing newline */
  SEQ("a\n"
      "  b\n",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_EOF);

  /* 2 open blocks closed at EOF */
  SEQ("a\n"
      "  b\n"
      "    c",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(DEDENT),
      T(DEDENT), X_EOF);

  SEQ("a\n"
      "  b\n"
      "    c\n",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(DEDENT),
      T(DEDENT), X_EOF);

  /* 3 open blocks closed at EOF */
  SEQ("a\n"
      "  b\n"
      "    c\n"
      "      d",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), T(INDENT),
      X_ID("d"), T(DEDENT), T(DEDENT), T(DEDENT), X_EOF);
}

static void test_indent_blank_lines(void) {
  /* Blank line inside indented block does not change indentation level */
  SEQ("a\n"
      "  b\n"
      "\n"
      "  c\n"
      "d",
      X_ID("a"), T(INDENT), X_ID("b"), X_ID("c"), T(DEDENT), X_ID("d"), X_EOF);

  /* Line with only spaces inside indented block */
  SEQ("a\n"
      "  b\n"
      "      \n"
      "  c\n"
      "d",
      X_ID("a"), T(INDENT), X_ID("b"), X_ID("c"), T(DEDENT), X_ID("d"), X_EOF);

  /* Multiple blank lines interspersed */
  SEQ("a\n"
      "\n"
      "\n"
      "  b\n"
      "\n"
      "  c\n"
      "\n"
      "d",
      X_ID("a"), T(INDENT), X_ID("b"), X_ID("c"), T(DEDENT), X_ID("d"), X_EOF);

  /* Blank lines before dedent */
  SEQ("a\n"
      "  b\n"
      "\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);
}

static void test_indent_with_comments(void) {
  /* Line comment inside an indented block */
  SEQ("a\n"
      "  // line comment\n"
      "  b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* Line comment with arbitrary spaces must not change indentation */
  SEQ("a\n"
      "        // deeply indented comment\n"
      "  b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* Comment on line before dedented code */
  SEQ("a\n"
      "  b\n"
      "  // trailing block comment\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* Block comment on its own line */
  SEQ("a\n"
      "  /* block comment */\n"
      "  b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* Multi-line block comment on its own line */
  SEQ("a\n"
      "  /* comment\n"
      "     spanning multiple\n"
      "     lines */\n"
      "  b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);
}

/* Spec 1.2: inside parentheses every following physical line must be indented
 * MORE than the start of the logical line, so even the closing ')' on its own
 * line has to be indented deeper than the line that opened the parenthesis. */
static void test_indent_in_parentheses(void) {
  /* Line break inside parentheses does not emit INDENT or DEDENT */
  SEQ("f(\n"
      "  a,\n"
      "  b\n"
      "  )",
      X_ID("f"), T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(RPAREN), X_EOF);

  /* Trailing comma before closing parenthesis on new line */
  SEQ("f(\n"
      "  a,\n"
      "  b,\n"
      "  )",
      X_ID("f"), T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(COMMA), T(RPAREN),
      X_EOF);

  /* Function call across lines inside an indented block */
  SEQ("a\n"
      "  f(\n"
      "    x,\n"
      "    y\n"
      "    )\n"
      "  b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("f"), T(LPAREN), X_ID("x"), T(COMMA),
      X_ID("y"), T(RPAREN), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);

  /* Comments and blank lines inside parentheses */
  SEQ("f(\n"
      "  a, // first\n"
      "\n"
      "  /* c */ b\n"
      "  )",
      X_ID("f"), T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(RPAREN), X_EOF);
}

/* A line break inside parentheses is whitespace: no EOL token may be emitted
 * there (the parser could not cope with EOL between arguments). */
static void test_no_eol_in_parentheses(void) {
  TokenType old_skip = t_skip[0];
  t_skip[0] = 0; /* do not skip TOK_EOL */

  SEQ("f(\n"
      "  a,\n"
      "  b\n"
      "  )",
      X_ID("f"), T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(RPAREN), X_EOF);

  SEQ("f(\n"
      "  a,\n"
      "  b,\n"
      "  )\n"
      "x",
      X_ID("f"), T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(COMMA),
      T(RPAREN), T(EOL), X_ID("x"), X_EOF);

  /* a line comment inside parentheses is also just whitespace */
  SEQ("f(a, // c\n"
      "  b)",
      X_ID("f"), T(LPAREN), X_ID("a"), T(COMMA), X_ID("b"), T(RPAREN), X_EOF);

  t_skip[0] = old_skip;
}

/* Exact EOL emission: a line comment and a multi-line block comment each act
 * as one end of line, a block comment without LF is plain whitespace and blank
 * lines produce no extra EOL. */
static void test_eol_counts(void) {
  TokenType old_skip = t_skip[0];
  t_skip[0] = 0; /* do not skip TOK_EOL */

  SEQ("a // c\nb", X_ID("a"), T(EOL), X_ID("b"), X_EOF);
  SEQ("a /* c */ b", X_ID("a"), X_ID("b"), X_EOF);
  SEQ("a /* x\ny */\nb", X_ID("a"), T(EOL), X_ID("b"), X_EOF);
  SEQ("a\n\n\nb", X_ID("a"), T(EOL), X_ID("b"), X_EOF);
  SEQ("a\n   \n// c\n/* d */\nb", X_ID("a"), T(EOL), X_ID("b"), X_EOF);

  t_skip[0] = old_skip;
}

/* Multi-line string literal: its content must not influence indentation. */
static void test_indent_multiline_string(void) {
  SEQ("a\n"
      "  \"\"\"x\n"
      " y\n"
      "\"\"\"\n"
      "b",
      X_ID("a"), T(INDENT), X_STR("x\n y\n"), T(DEDENT), X_ID("b"), X_EOF);
}

/* Block comment (without LF) after the leading spaces: indentation is still
 * measured by the spaces at the start of the physical line. */
static void test_indent_block_comment_inline(void) {
  SEQ("a\n"
      "  /* c */ b\n"
      "c",
      X_ID("a"), T(INDENT), X_ID("b"), T(DEDENT), X_ID("c"), X_EOF);
}

/* The prolog may be preceded only by whitespace and comments. */
static void test_prolog_after_comments(void) {
  SEQ("// x\n\n/* y */\nimport ifj26.*", X_KW(KEYWORD_IMPORT), X_ID("ifj26"),
      T(DOT), T(STAR), X_EOF);
}

/* Spec 2: no character is allowed between '@' and `main`. */
static void test_at_main_no_space(void) {
  SEQ("@ main", X_ERR);
}

static void test_indent_invalid(void) {
  /* Inconsistent dedent: 4 spaces -> 8 spaces -> 2 spaces (doesn't match 8, 4, 0) */
  SEQ("a\n"
      "    b\n"
      "        c\n"
      "  d",
      X_ID("a"), T(INDENT), X_ID("b"), T(INDENT), X_ID("c"), X_ERR);

  /* Inconsistent dedent: 4 spaces -> 2 spaces (doesn't match 4 or 0) */
  SEQ("a\n"
      "    b\n"
      "  c",
      X_ID("a"), T(INDENT), X_ID("b"), X_ERR);

  /* Tab after spaces at line start */
  SEQ("a\n"
      "  \tb",
      X_ID("a"), X_ERR);

  /* Parentheses continuation: line indented equally to or less than logical line */
  SEQ("f(\n"
      "a)",
      X_ID("f"), T(LPAREN), X_ERR);

  SEQ("  f(\n"
      "  a)",
      T(INDENT), X_ID("f"), T(LPAREN), X_ERR);

  SEQ("    f(\n"
      "  a)",
      T(INDENT), X_ID("f"), T(LPAREN), X_ERR);
}

static void test_indent_realistic_code(void) {
  /* if-then-else construct with indented blocks */
  SEQ("if x > 0 then\n"
      "  val y = 1\n"
      "else\n"
      "  val y = 2",
      X_KW(KEYWORD_IF), X_ID("x"), T(GT), X_INT(0), X_KW(KEYWORD_THEN),
      T(INDENT), X_KW(KEYWORD_VAL), X_ID("y"), T(ASSIGN), X_INT(1), T(DEDENT),
      X_KW(KEYWORD_ELSE),
      T(INDENT), X_KW(KEYWORD_VAL), X_ID("y"), T(ASSIGN), X_INT(2), T(DEDENT),
      X_EOF);

  /* Function definition with while loop */
  SEQ("def f(): Unit =\n"
      "  var i = 0\n"
      "  while i < 10 do\n"
      "    i = i + 1\n"
      "  return",
      X_KW(KEYWORD_DEF), X_ID("f"), T(LPAREN), T(RPAREN), T(COLON),
      X_KW(KEYWORD_UNIT), T(ASSIGN),
      T(INDENT), X_KW(KEYWORD_VAR), X_ID("i"), T(ASSIGN), X_INT(0),
      X_KW(KEYWORD_WHILE), X_ID("i"), T(LT), X_INT(10), X_KW(KEYWORD_DO),
      T(INDENT), X_ID("i"), T(ASSIGN), X_ID("i"), T(PLUS), X_INT(1),
      T(DEDENT), X_KW(KEYWORD_RETURN),
      T(DEDENT), X_EOF);
}

static void test_indent_with_explicit_eol(void) {
  TokenType old_skip = t_skip[0];
  t_skip[0] = 0; /* Temporarily do not skip TOK_EOL */

  SEQ("a\n"
      "  b\n"
      "c",
      X_ID("a"), T(EOL), T(INDENT), X_ID("b"), T(EOL), T(DEDENT),
      X_ID("c"), X_EOF);

  t_skip[0] = old_skip;
}

/* ------------------------------------------------ extensions (planned) --- */

/* BOOLTHEN, CONTROL, EXTKW add these keywords. `to`, `until`, `by` are NOT
 * keywords in the spec's list, so they stay identifiers. */
static void test_ext_keywords(void) {
  SEQ("Boolean", X_KW(KW_BOOLEAN), X_EOF);
  SEQ("for", X_KW(KW_FOR), X_EOF);
  SEQ("extension", X_KW(KW_EXTENSION), X_EOF);
  SEQ("for Boolean extension", X_KW(KW_FOR), X_KW(KW_BOOLEAN),
      X_KW(KW_EXTENSION), X_EOF);
}

static void test_ext_keywords_are_not_overmatched(void) {
  const char *ids[] = {"boolean", "BOOLEAN", "For",       "FOR",    "Extension",
                       "forEach", "Booleans", "extensions", "format", "fo",
                       "to",      "until",    "by",        "_for",   "for_"};
  for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++)
    SEQ(ids[i], X_ID(ids[i]), X_EOF);
}

/* BOOLTHEN: ! && || (and != must keep working) */
static void test_bool_operators(void) {
  SEQ("!", T(NOT), X_EOF);
  SEQ("&&", T(AND), X_EOF);
  SEQ("||", T(OR), X_EOF);
  SEQ("!x", T(NOT), X_ID("x"), X_EOF);
  SEQ("!!x", T(NOT), T(NOT), X_ID("x"), X_EOF);
  SEQ("a&&b", X_ID("a"), T(AND), X_ID("b"), X_EOF);
  SEQ("a||b", X_ID("a"), T(OR), X_ID("b"), X_EOF);
  SEQ("a && !b", X_ID("a"), T(AND), T(NOT), X_ID("b"), X_EOF);
  SEQ("a!=b", X_ID("a"), T(NE), X_ID("b"), X_EOF);
  SEQ("! =", T(NOT), T(ASSIGN), X_EOF);
  SEQ("x!=y&&z", X_ID("x"), T(NE), X_ID("y"), T(AND), X_ID("z"), X_EOF);
  SEQ("(a<b)||(c>d)", T(LPAREN), X_ID("a"), T(LT), X_ID("b"), T(RPAREN),
      T(OR), T(LPAREN), X_ID("c"), T(GT), X_ID("d"), T(RPAREN), X_EOF);
}

static void test_bool_operators_invalid(void) {
  SEQ("&", X_ERR);   /* bitwise operators are not part of IFJ26 */
  SEQ("|", X_ERR);
  SEQ("a & b", X_ID("a"), X_ERR);
  SEQ("&&&", T(AND), X_ERR);
  SEQ("|||", T(OR), X_ERR);
}

/* CONTROL: for-generator arrow `<-` */
static void test_for_arrow(void) {
  SEQ("<-", T(ARROW), X_EOF);
  SEQ("i <- 1", X_ID("i"), T(ARROW), X_INT(1), X_EOF);
  SEQ("i<-1", X_ID("i"), T(ARROW), X_INT(1), X_EOF); /* greedy, like Scala */
  SEQ("x < -1", X_ID("x"), T(LT), T(MINUS), X_INT(1), X_EOF);
  SEQ("x<=-1", X_ID("x"), T(LE), T(MINUS), X_INT(1), X_EOF);
  SEQ("for i <- 1 to 10 do", X_KW(KW_FOR), X_ID("i"), T(ARROW), X_INT(1),
      X_ID("to"), X_INT(10), X_KW(KEYWORD_DO), X_EOF);
  SEQ("for i <- 0 until n by 2 do", X_KW(KW_FOR), X_ID("i"), T(ARROW),
      X_INT(0), X_ID("until"), X_ID("n"), X_ID("by"), X_INT(2),
      X_KW(KEYWORD_DO), X_EOF);
  SEQ("if i != 3", X_KW(KEYWORD_IF), X_ID("i"), T(NE), X_INT(3), X_EOF);
}

/* VALMEM / EXTKW: dotted member access */
static void test_member_access(void) {
  SEQ("x.length", X_ID("x"), T(DOT), X_ID("length"), X_EOF);
  SEQ("x.toString", X_ID("x"), T(DOT), X_ID("toString"), X_EOF);
  SEQ("number.floor.toInt", X_ID("number"), T(DOT), X_ID("floor"), T(DOT),
      X_ID("toInt"), X_EOF);
  SEQ("\"abc\".length", X_STR("abc"), T(DOT), X_ID("length"), X_EOF);
  SEQ("(1.5).toInt", T(LPAREN), X_DBL(1.5), T(RPAREN), T(DOT), X_ID("toInt"),
      X_EOF);
  SEQ("x.plus(12)", X_ID("x"), T(DOT), X_ID("plus"), T(LPAREN), X_INT(12),
      T(RPAREN), X_EOF);
  SEQ("x.foo()", X_ID("x"), T(DOT), X_ID("foo"), T(LPAREN), T(RPAREN), X_EOF);
}

/* EXTKW: extension header */
static void test_extension_header(void) {
  SEQ("extension (value: Int)", X_KW(KW_EXTENSION), T(LPAREN), X_ID("value"),
      T(COLON), X_KW(KEYWORD_INT), T(RPAREN), X_EOF);
  SEQ("def twice: Int = value * 2", X_KW(KEYWORD_DEF), X_ID("twice"),
      T(COLON), X_KW(KEYWORD_INT), T(ASSIGN), X_ID("value"), T(STAR), X_INT(2),
      X_EOF);
}

/* ---------------------------------------- source position (row/col) tests ---
 *
 * Convention checked here (1-based row and column):
 *   After get_next_token() returns, get_source_pos() holds the row and column
 *   of the LAST CHARACTER CONSUMED by that token. A look-ahead character that
 *   was pushed back with ungetc() does not count.
 *     - identifier / number / string: column of its last character (for a
 *       string that is the closing quote)
 *     - LF token: (next row, 0), i.e. "before the first character" of the line
 *     - INDENT / DEDENT: col = number of leading spaces consumed
 *       (DEDENT to column 0 -> col 0); row = row of the new line
 *
 * The scanner keeps the position in a static variable that it never resets, so
 * every case resets it to (1, 0) itself. Cases that are not about the first
 * line start with a blank line ("\n"), so a defect in the first-line column does
 * not hide other defects (rows below are therefore shifted by one).
 */
typedef struct {
  int type;
  int row; /* NOPOS = do not check */
  int col;
} pos_exp_t;

#define NOPOS (-1)
#define P(type, row, col) {(int)(type), (row), (col)}

static void pos_seq_body(const char *src, const pos_exp_t *e, size_t n) {
  t_begin(src);
  lex_feed(src);
  source_pos *p = get_source_pos();
  p->row = 1;
  p->col = 0;
  for (size_t i = 0; i < n && !t_case_bad; i++) {
    token_t t;
    t_tok = (int)i;
    int rc = lex_next(&t);
    EXPECT_INT(rc, EXIT_SUCCESS);
    if (rc != EXIT_SUCCESS)
      return;
    EXPECT_INT(t.type, e[i].type);
    if (lex_owns_string(&t))
      free(t.att.string);
    if (e[i].row != NOPOS)
      EXPECT_INT(p->row, e[i].row);
    if (e[i].col != NOPOS)
      EXPECT_INT(p->col, e[i].col);
  }
}

static void pos_seq(const char *src, const pos_exp_t *e, size_t n) {
  pos_seq_body(src, e, n);
  lex_reset_scanner();
}

/* POS("source", P(token_type, row, col), ...)  -> one test case */
#define POS(src, ...)                                                          \
  do {                                                                         \
    const pos_exp_t pos_[] = {__VA_ARGS__};                                    \
    pos_seq((src), pos_, sizeof pos_ / sizeof pos_[0]);                        \
  } while (0)

/* The scanner increments col BEFORE it handles a character, so before the
 * first character is read the position must be (row 1, col 0). This group
 * must run before any other group (they overwrite the position), so it is the
 * first RUN in main(). */
static void test_pos_initial_value(void) {
  source_pos *p = get_source_pos();
  t_begin("initial position, before any character was read");
  EXPECT_INT(p->row, 1);
  EXPECT_INT(p->col, 0);
}

/* The very first line: the column counter must start "before" column 1. */
static void test_pos_first_line(void) {
  POS("ab cd\n", P(TYPE_IDENTIFIER, 1, 2), P(TYPE_IDENTIFIER, 1, 5),
      P(TOK_EOL, 2, 0));
  POS("+ -\n", P(TOK_PLUS, 1, 1), P(TOK_MINUS, 1, 3), P(TOK_EOL, 2, 0));
  POS("a<=b\n", P(TYPE_IDENTIFIER, 1, 1), P(TOK_LE, 1, 3),
      P(TYPE_IDENTIFIER, 1, 4), P(TOK_EOL, 2, 0));
}

static void test_pos_numbers(void) {
  POS("\n0 1\n", P(TYPE_INT, 2, 1), P(TYPE_INT, 2, 3), P(TOK_EOL, 3, 0));
  POS("\n0.5 0\n", P(TYPE_DOUBLE, 2, 3), P(TYPE_INT, 2, 5), P(TOK_EOL, 3, 0));
  POS("\n12 3.5 7e2\n", P(TYPE_INT, 2, 2), P(TYPE_DOUBLE, 2, 6),
      P(TYPE_DOUBLE, 2, 10), P(TOK_EOL, 3, 0));
  /* d/D suffix: the look-ahead character after the suffix is pushed back */
  POS("\n1.5d x\n", P(TYPE_DOUBLE, 2, 4), P(TYPE_IDENTIFIER, 2, 6),
      P(TOK_EOL, 3, 0));
  POS("\n1e3D\n", P(TYPE_DOUBLE, 2, 4), P(TOK_EOL, 3, 0));
}

static void test_pos_strings(void) {
  POS("\n\"\" x\n", P(TYPE_STRING, 2, 2), P(TYPE_IDENTIFIER, 2, 4),
      P(TOK_EOL, 3, 0));
  /* multi-line literals: row and column must follow the newlines inside */
  POS("\n\"ab\" \"\"\"c\nd\"\"\" z\n", P(TYPE_STRING, 2, 4),
      P(TYPE_STRING, 3, 4), P(TYPE_IDENTIFIER, 3, 6), P(TOK_EOL, 4, 0));
  /* newline right after a single '"' inside the literal */
  POS("\n\"\"\"a\"\nb\"\"\"\n", P(TYPE_STRING, 3, 4), P(TOK_EOL, 4, 0));
  /* empty lines inside the literal */
  POS("\n\"\"\"\n\n\"\"\" x\n", P(TYPE_STRING, 4, 3), P(TYPE_IDENTIFIER, 4, 5),
      P(TOK_EOL, 5, 0));
}

static void test_pos_indent_dedent(void) {
  POS("\na\n  b\nc\n", P(TYPE_IDENTIFIER, 2, 1), P(TOK_EOL, 3, 0),
      P(TOK_INDENT, 3, 2), P(TYPE_IDENTIFIER, 3, 3), P(TOK_EOL, 4, 0),
      P(TOK_DEDENT, 4, 0), P(TYPE_IDENTIFIER, 4, 1), P(TOK_EOL, 5, 0));
  /* two levels closed at once: two DEDENTs at the same position */
  POS("\na\n  b\n    c\nd\n", P(TYPE_IDENTIFIER, 2, 1), P(TOK_EOL, 3, 0),
      P(TOK_INDENT, 3, 2), P(TYPE_IDENTIFIER, 3, 3), P(TOK_EOL, 4, 0),
      P(TOK_INDENT, 4, 4), P(TYPE_IDENTIFIER, 4, 5), P(TOK_EOL, 5, 0),
      P(TOK_DEDENT, 5, 0), P(TOK_DEDENT, 5, 0), P(TYPE_IDENTIFIER, 5, 1),
      P(TOK_EOL, 6, 0));
}

/* A line break inside parentheses is not an EOL, but rows keep counting. */
static void test_pos_parentheses(void) {
  POS("\nf(\n  a,\n  b\n  )\nx\n", P(TYPE_IDENTIFIER, 2, 1),
      P(TOK_LPAREN, 2, 2), P(TYPE_IDENTIFIER, 3, 3), P(TOK_COMMA, 3, 4),
      P(TYPE_IDENTIFIER, 4, 3), P(TOK_RPAREN, 5, 3), P(TOK_EOL, 6, 0),
      P(TYPE_IDENTIFIER, 6, 1), P(TOK_EOL, 7, 0));
}

static void test_pos_comments(void) {
  POS("\na // c\nb /* d */ e\n/* x\ny */\nf\n", P(TYPE_IDENTIFIER, 2, 1),
      P(TOK_EOL, 3, 0), P(TYPE_IDENTIFIER, 3, 1), P(TYPE_IDENTIFIER, 3, 11),
      P(TOK_EOL, 4, 0), P(TYPE_IDENTIFIER, 6, 1), P(TOK_EOL, 7, 0));
}

/* ------------------------------------------------ non-position regressions */

/* '\r' of a CRLF line ending must not make an empty line look like a dedent. */
static void test_crlf_blank_line_inside_block(void) {
  SEQ("a\n  b\r\n\r\n  c\r\nd\r\n", X_ID("a"), T(INDENT), X_ID("b"), X_ID("c"),
      T(DEDENT), X_ID("d"), X_EOF);
  SEQ("a\r\n  b\r\n  \r\n  c\r\n", X_ID("a"), T(INDENT), X_ID("b"), X_ID("c"),
      T(DEDENT), X_EOF);
}

/* A double ending with d/D is complete; a digit right behind it is an error
 * (like a letter or '_'), not a second token. */
static void test_double_suffix_followed_by_digit(void) {
  SEQ("1.5d3", X_ERR);
  SEQ("1e2d9", X_ERR);
  SEQ(".5D7", X_ERR);
  SEQ("1.5d+2", X_DBL(1.5), T(PLUS), X_INT(2), X_EOF);
  SEQ("1.5d)", X_DBL(1.5), T(RPAREN), X_EOF);
}

int main(int argc, char **argv) {
  t_init(argc, argv);
  t_skip[0] = TOK_EOL;  
  RUN(test_pos_initial_value); /* must stay the first RUN */
  /* t_skip[1] = TOK_INDENT; and t_skip[2] = TOK_DEDENT; intentionally not skipped */
  RUN(test_operators_single);
  RUN(test_operators_longest_match);
  RUN(test_operators_in_expressions);
  RUN(test_punctuation);
  RUN(test_prolog_and_main);
  RUN(test_statement_streams);
  RUN(test_line_comments);
  RUN(test_block_comments);
  RUN(test_block_comments_invalid);
  RUN(test_comments_vs_division);
  RUN(test_tabs_in_indentation);
  RUN(test_indent_basic);
  RUN(test_indent_nested);
  RUN(test_dedent_multi_level);
  RUN(test_dedent_at_eof);
  RUN(test_indent_blank_lines);
  RUN(test_indent_with_comments);
  RUN(test_indent_in_parentheses);
  RUN(test_no_eol_in_parentheses);
  RUN(test_eol_counts);
  RUN(test_indent_multiline_string);
  RUN(test_indent_block_comment_inline);
  RUN(test_prolog_after_comments);
  RUN(test_at_main_no_space);
  RUN(test_indent_invalid);
  RUN(test_indent_realistic_code);
  RUN(test_indent_with_explicit_eol);
  RUN(test_pos_first_line);
  RUN(test_pos_numbers);
  RUN(test_pos_strings);
  RUN(test_pos_indent_dedent);
  RUN(test_pos_parentheses);
  RUN(test_pos_comments);
  RUN(test_crlf_blank_line_inside_block);
  RUN(test_double_suffix_followed_by_digit);
  RUN(test_ext_keywords);
  RUN(test_ext_keywords_are_not_overmatched);
  RUN(test_bool_operators);
  RUN(test_bool_operators_invalid);
  RUN(test_for_arrow);
  RUN(test_member_access);
  RUN(test_extension_header);
  return t_summary("scanner-todo");
}
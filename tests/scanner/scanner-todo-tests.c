/**
 * @file tests/unit/scanner-todo-tests.c
 * @brief TDD "red" tests: lexer features required by the IFJ26 spec that the
 *        scanner does not implement yet (operators, punctuation, comments,
 *        tab indentation error, prolog, @main).
 *
 * Token names come from token_names.h (see the comment there). The lexer may
 * or may not emit EOL/INDENT/DEDENT tokens; those are skipped by the helpers.
 * Run with `make test-todo`. Move a group into scanner-tests.c once green.
 *
 * AI-ASSISTED (Claude). Prompt: "Generate Makefile-integrated TDD unit tests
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
  SEQ("++", T(PLUS), T(PLUS), X_EOF);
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

int main(int argc, char **argv) {
  t_init(argc, argv);
  t_skip[0] = TOK_EOL;  
  //t_skip[1] = TOK_INDENT;
  t_skip[2] = TOK_DEDENT;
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
  RUN(test_ext_keywords);
  RUN(test_ext_keywords_are_not_overmatched);
  RUN(test_bool_operators);
  RUN(test_bool_operators_invalid);
  RUN(test_for_arrow);
  RUN(test_member_access);
  RUN(test_extension_header);
  return t_summary("scanner-todo");
}
/**
 * @file tests/unit/scanner-ifj26-examples.c
 * @brief Lexer tests built from the official IFJ26 example programs
 *        (IFJ26_examples.zip: basic/ and extensions/).
 *
 * Every example is tested twice inside its group:
 *   1. line by line (a multi-line string literal counts as one chunk), so a
 *      failure points at the offending line ("line N" comment + the case
 *      text printed by testlib), and
 *   2. as the complete program, which also checks that nothing is lost or
 *      invented between the lines (comments, blank lines, indentation).
 *
 * Expected streams follow the conventions of scanner-todo-tests.c:
 *   - LF / INDENT / DEDENT tokens are skipped by the helpers (t_skip),
 *   - "()" is LPAREN RPAREN, "@main" is AT + ID(main), "import ifj26.*" is
 *     KEYWORD_IMPORT ID DOT STAR,
 *   - "-5" is MINUS + INT, comments produce no tokens,
 *   - to / until / by / main / s are plain identifiers,
 *   - s"..." (INTERPOLATEDS) is ID(s) followed by an ordinary STRING token whose
 *     text is the raw body ($id, ${expr}, $$ stay untouched) - the parser/
 *     later phase expands the interpolation. Change the expectation here if
 *     you decide to lex interpolation differently.
 *
 * Scope (team decision): basic + FUNEXP, BOOLTHEN, CONTROL, VALMEM,
 * INTERPOLATEDS, EXTKW, PARAMLISTS. LISTS, LAMBDAS and ALGEBDT are skipped.
 * The basic/ groups only use features scanner.c already supports and should
 * pass now. BOOLTHEN, CONTROL and EXTKW are RED until the scanner emits
 * ! && || <- and the keywords Boolean, for, extension (sentinels in
 * token_names.h).
 *
 * Run: ./test_scanner_ifj26_examples [FILTER]   e.g. FILTER = ext_control
 *
 * AI-ASSISTED (Claude). Prompt: "Tu su priklady kodu IFJ26, zakomponuj ich do
 * testov do suboru scanner-ifj26-examples.c"
 */
#include "lextest.h"
#include "token_names.h"

#define T(name) X_TOK (TOK_##name)

/* Tokens / keywords introduced by the extensions that token_names.h does not
 * know yet. Sentinels keep the tests compiling; they fail at runtime (RED)
 * until the scanner emits them. Move them to token_names.h when you add them. */
/* Everything the implemented extensions need is already in token_names.h
 * (TOK_NOT/AND/OR/ARROW, KW_BOOLEAN/FOR/EXTENSION). LISTS, LAMBDAS and ALGEBDT
 * are agreed not to be implemented, so their examples are not tested. */

/* ================================================================ basic == */

/* basic/factorial.scala */
static void
test_example_basic_factorial (void)
{
  /* line 1 */
  SEQ ("// Zakladni zadani: vstup, val/var, podminky, cyklus, funkce, rekurze.",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("def factorialIterative(n: Int): Int =",
       X_KW(KEYWORD_DEF), X_ID("factorialIterative"), T(LPAREN), X_ID("n"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_EOF);
  /* line 5 */
  SEQ ("  var result = 1  // promenne",
       X_KW(KEYWORD_VAR), X_ID("result"), T(ASSIGN), X_INT(1), X_EOF);
  /* line 6 */
  SEQ ("  var i: Int = 2",
       X_KW(KEYWORD_VAR), X_ID("i"), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_INT(2), X_EOF);
  /* line 7 */
  SEQ ("  while i <= n do",
       X_KW(KEYWORD_WHILE), X_ID("i"), T(LE), X_ID("n"), X_KW(KEYWORD_DO),
       X_EOF);
  /* line 8 */
  SEQ ("    result = result * i",
       X_ID("result"), T(ASSIGN), X_ID("result"), T(STAR), X_ID("i"),
       X_EOF);
  /* line 9 */
  SEQ ("    i = i + 1",
       X_ID("i"), T(ASSIGN), X_ID("i"), T(PLUS), X_INT(1), X_EOF);
  /* line 10 */
  SEQ ("  result",
       X_ID("result"), X_EOF);
  /* line 12 */
  SEQ ("def factorialRecursive(n: Int): Int =",
       X_KW(KEYWORD_DEF), X_ID("factorialRecursive"), T(LPAREN), X_ID("n"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_EOF);
  /* line 13 */
  SEQ ("  if n <= 1 then",
       X_KW(KEYWORD_IF), X_ID("n"), T(LE), X_INT(1), X_KW(KEYWORD_THEN),
       X_EOF);
  /* line 14 */
  SEQ ("    return 1",
       X_KW(KEYWORD_RETURN), X_INT(1), X_EOF);
  /* line 15 */
  SEQ ("  else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 16 */
  SEQ ("    val previous = n - 1",
       X_KW(KEYWORD_VAL), X_ID("previous"), T(ASSIGN), X_ID("n"), T(MINUS),
       X_INT(1), X_EOF);
  /* line 17 */
  SEQ ("    val smaller = factorialRecursive(previous)  // v zakl. zadani nelze vyraz pouzit jako arg. funkce",
       X_KW(KEYWORD_VAL), X_ID("smaller"), T(ASSIGN),
       X_ID("factorialRecursive"), T(LPAREN), X_ID("previous"), T(RPAREN),
       X_EOF);
  /* line 18 */
  SEQ ("    return n * smaller",
       X_KW(KEYWORD_RETURN), X_ID("n"), T(STAR), X_ID("smaller"), X_EOF);
  /* line 20 */
  SEQ ("@main def factorialExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("factorialExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 21 */
  SEQ ("  val n = readInt()  // nemodifikovatelna promenna",
       X_KW(KEYWORD_VAL), X_ID("n"), T(ASSIGN), X_ID("readInt"), T(LPAREN),
       T(RPAREN), X_EOF);
  /* line 22 */
  SEQ ("  // Int je ve Scale 32b - vice nez 12! by preteklo.",
       X_EOF);
  /* line 23 */
  SEQ ("  // V IFJ chovani v krajnich situacich (pre-/podteceni) prilis netestujeme,",
       X_EOF);
  /* line 24 */
  SEQ ("  // ale je vhodne se k tomu nejak konkretne pri implementaci postavit.",
       X_EOF);
  /* line 25 */
  SEQ ("  if n < 0 then",
       X_KW(KEYWORD_IF), X_ID("n"), T(LT), X_INT(0), X_KW(KEYWORD_THEN),
       X_EOF);
  /* line 26 */
  SEQ ("    print(\"Use an integer from 0 to 12.\\n\")",
       X_ID("print"), T(LPAREN), X_STR("Use an integer from 0 to 12.\n"),
       T(RPAREN), X_EOF);
  /* line 27 */
  SEQ ("  else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 28 */
  SEQ ("    if n > 12 then",
       X_KW(KEYWORD_IF), X_ID("n"), T(GT), X_INT(12), X_KW(KEYWORD_THEN),
       X_EOF);
  /* line 29 */
  SEQ ("      print(\"Use an integer from 0 to 12.\\n\")",
       X_ID("print"), T(LPAREN), X_STR("Use an integer from 0 to 12.\n"),
       T(RPAREN), X_EOF);
  /* line 30 */
  SEQ ("    else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 31 */
  SEQ ("      val iterative = factorialIterative(n)",
       X_KW(KEYWORD_VAL), X_ID("iterative"), T(ASSIGN),
       X_ID("factorialIterative"), T(LPAREN), X_ID("n"), T(RPAREN), X_EOF);
  /* line 32 */
  SEQ ("      val recursive = factorialRecursive(n)",
       X_KW(KEYWORD_VAL), X_ID("recursive"), T(ASSIGN),
       X_ID("factorialRecursive"), T(LPAREN), X_ID("n"), T(RPAREN), X_EOF);
  /* line 33 */
  SEQ ("      print(\"iterative: \")",
       X_ID("print"), T(LPAREN), X_STR("iterative: "), T(RPAREN), X_EOF);
  /* line 34 */
  SEQ ("      print(iterative)",
       X_ID("print"), T(LPAREN), X_ID("iterative"), T(RPAREN), X_EOF);
  /* line 35 */
  SEQ ("      print(\"\\nrecursive: \")",
       X_ID("print"), T(LPAREN), X_STR("\nrecursive: "), T(RPAREN), X_EOF);
  /* line 36 */
  SEQ ("      print(recursive)",
       X_ID("print"), T(LPAREN), X_ID("recursive"), T(RPAREN), X_EOF);
  /* line 37 */
  SEQ ("      print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Zakladni zadani: vstup, val/var, podminky, cyklus, funkce, rekurze.\n"
         "import ifj26.*\n"
         "\n"
         "def factorialIterative(n: Int): Int =\n"
         "  var result = 1  // promenne\n"
         "  var i: Int = 2\n"
         "  while i <= n do\n"
         "    result = result * i\n"
         "    i = i + 1\n"
         "  result\n"
         "\n"
         "def factorialRecursive(n: Int): Int =\n"
         "  if n <= 1 then\n"
         "    return 1\n"
         "  else\n"
         "    val previous = n - 1\n"
         "    val smaller = factorialRecursive(previous)  // v zakl. zadani nelze vyraz pouzit jako arg. funkce\n"
         "    return n * smaller\n"
         "\n"
         "@main def factorialExample(): Unit =\n"
         "  val n = readInt()  // nemodifikovatelna promenna\n"
         "  // Int je ve Scale 32b - vice nez 12! by preteklo.\n"
         "  // V IFJ chovani v krajnich situacich (pre-/podteceni) prilis netestujeme,\n"
         "  // ale je vhodne se k tomu nejak konkretne pri implementaci postavit.\n"
         "  if n < 0 then\n"
         "    print(\"Use an integer from 0 to 12.\\n\")\n"
         "  else\n"
         "    if n > 12 then\n"
         "      print(\"Use an integer from 0 to 12.\\n\")\n"
         "    else\n"
         "      val iterative = factorialIterative(n)\n"
         "      val recursive = factorialRecursive(n)\n"
         "      print(\"iterative: \")\n"
         "      print(iterative)\n"
         "      print(\"\\nrecursive: \")\n"
         "      print(recursive)\n"
         "      print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
       X_KW(KEYWORD_DEF), X_ID("factorialIterative"), T(LPAREN), X_ID("n"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_KW(KEYWORD_VAR), X_ID("result"), T(ASSIGN), X_INT(1),
       X_KW(KEYWORD_VAR), X_ID("i"), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_INT(2), X_KW(KEYWORD_WHILE), X_ID("i"), T(LE),
       X_ID("n"), X_KW(KEYWORD_DO), X_ID("result"), T(ASSIGN),
       X_ID("result"), T(STAR), X_ID("i"), X_ID("i"), T(ASSIGN), X_ID("i"),
       T(PLUS), X_INT(1), X_ID("result"), X_KW(KEYWORD_DEF),
       X_ID("factorialRecursive"), T(LPAREN), X_ID("n"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_KW(KEYWORD_IF), X_ID("n"), T(LE), X_INT(1),
       X_KW(KEYWORD_THEN), X_KW(KEYWORD_RETURN), X_INT(1),
       X_KW(KEYWORD_ELSE), X_KW(KEYWORD_VAL), X_ID("previous"), T(ASSIGN),
       X_ID("n"), T(MINUS), X_INT(1), X_KW(KEYWORD_VAL), X_ID("smaller"),
       T(ASSIGN), X_ID("factorialRecursive"), T(LPAREN), X_ID("previous"),
       T(RPAREN), X_KW(KEYWORD_RETURN), X_ID("n"), T(STAR),
       X_ID("smaller"), T(AT), X_ID("main"), X_KW(KEYWORD_DEF),
       X_ID("factorialExample"), T(LPAREN), T(RPAREN), T(COLON),
       X_KW(KEYWORD_UNIT), T(ASSIGN), X_KW(KEYWORD_VAL), X_ID("n"),
       T(ASSIGN), X_ID("readInt"), T(LPAREN), T(RPAREN), X_KW(KEYWORD_IF),
       X_ID("n"), T(LT), X_INT(0), X_KW(KEYWORD_THEN), X_ID("print"),
       T(LPAREN), X_STR("Use an integer from 0 to 12.\n"), T(RPAREN),
       X_KW(KEYWORD_ELSE), X_KW(KEYWORD_IF), X_ID("n"), T(GT), X_INT(12),
       X_KW(KEYWORD_THEN), X_ID("print"), T(LPAREN),
       X_STR("Use an integer from 0 to 12.\n"), T(RPAREN),
       X_KW(KEYWORD_ELSE), X_KW(KEYWORD_VAL), X_ID("iterative"), T(ASSIGN),
       X_ID("factorialIterative"), T(LPAREN), X_ID("n"), T(RPAREN),
       X_KW(KEYWORD_VAL), X_ID("recursive"), T(ASSIGN),
       X_ID("factorialRecursive"), T(LPAREN), X_ID("n"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("iterative: "), T(RPAREN),
       X_ID("print"), T(LPAREN), X_ID("iterative"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("\nrecursive: "), T(RPAREN),
       X_ID("print"), T(LPAREN), X_ID("recursive"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
}

/* basic/strings.scala */
static void
test_example_basic_strings (void)
{
  /* line 1 */
  SEQ ("// Zakladni zadani: retezce, vestavene funkce, return, implicitni konverze Int->Double",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("def withoutLineFeed(text: String): String =",
       X_KW(KEYWORD_DEF), X_ID("withoutLineFeed"), T(LPAREN), X_ID("text"),
       T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_EOF);
  /* line 5 */
  SEQ ("  val length = strLength(text)",
       X_KW(KEYWORD_VAL), X_ID("length"), T(ASSIGN), X_ID("strLength"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 6 */
  SEQ ("  if length == 0 then",
       X_KW(KEYWORD_IF), X_ID("length"), T(EQ), X_INT(0),
       X_KW(KEYWORD_THEN), X_EOF);
  /* line 7 */
  SEQ ("    return text",
       X_KW(KEYWORD_RETURN), X_ID("text"), X_EOF);
  /* line 8 */
  SEQ ("  else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 9 */
  SEQ ("    val last = length - 1",
       X_KW(KEYWORD_VAL), X_ID("last"), T(ASSIGN), X_ID("length"),
       T(MINUS), X_INT(1), X_EOF);
  /* line 10 */
  SEQ ("    val code = ord(text, last)",
       X_KW(KEYWORD_VAL), X_ID("code"), T(ASSIGN), X_ID("ord"), T(LPAREN),
       X_ID("text"), T(COMMA), X_ID("last"), T(RPAREN), X_EOF);
  /* line 11 */
  SEQ ("    if code == 10 then",
       X_KW(KEYWORD_IF), X_ID("code"), T(EQ), X_INT(10),
       X_KW(KEYWORD_THEN), X_EOF);
  /* line 12 */
  SEQ ("      return subStr(text, 0, last)",
       X_KW(KEYWORD_RETURN), X_ID("subStr"), T(LPAREN), X_ID("text"),
       T(COMMA), X_INT(0), T(COMMA), X_ID("last"), T(RPAREN), X_EOF);
  /* line 13 */
  SEQ ("    else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 14 */
  SEQ ("      return text",
       X_KW(KEYWORD_RETURN), X_ID("text"), X_EOF);
  /* line 16 */
  SEQ ("def reverse(text: String): String =",
       X_KW(KEYWORD_DEF), X_ID("reverse"), T(LPAREN), X_ID("text"),
       T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_EOF);
  /* line 17 */
  SEQ ("  val length = strLength(text)",
       X_KW(KEYWORD_VAL), X_ID("length"), T(ASSIGN), X_ID("strLength"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 18 */
  SEQ ("  var index = length - 1",
       X_KW(KEYWORD_VAR), X_ID("index"), T(ASSIGN), X_ID("length"),
       T(MINUS), X_INT(1), X_EOF);
  /* line 19 */
  SEQ ("  var result = \"\"",
       X_KW(KEYWORD_VAR), X_ID("result"), T(ASSIGN), X_STR(""), X_EOF);
  /* line 20 */
  SEQ ("  while index >= 0 do",
       X_KW(KEYWORD_WHILE), X_ID("index"), T(GE), X_INT(0),
       X_KW(KEYWORD_DO), X_EOF);
  /* line 21 */
  SEQ ("    val code = ord(text, index)",
       X_KW(KEYWORD_VAL), X_ID("code"), T(ASSIGN), X_ID("ord"), T(LPAREN),
       X_ID("text"), T(COMMA), X_ID("index"), T(RPAREN), X_EOF);
  /* line 22 */
  SEQ ("    val character = chr(code)",
       X_KW(KEYWORD_VAL), X_ID("character"), T(ASSIGN), X_ID("chr"),
       T(LPAREN), X_ID("code"), T(RPAREN), X_EOF);
  /* line 23 */
  SEQ ("    result = result + character // konkatenace",
       X_ID("result"), T(ASSIGN), X_ID("result"), T(PLUS),
       X_ID("character"), X_EOF);
  /* line 24 */
  SEQ ("    index = index - 1",
       X_ID("index"), T(ASSIGN), X_ID("index"), T(MINUS), X_INT(1), X_EOF);
  /* line 25 */
  SEQ ("  result",
       X_ID("result"), X_EOF);
  /* line 27 */
  SEQ ("def prefix(text: String): String =",
       X_KW(KEYWORD_DEF), X_ID("prefix"), T(LPAREN), X_ID("text"),
       T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_EOF);
  /* line 28 */
  SEQ ("  val length = strLength(text)",
       X_KW(KEYWORD_VAL), X_ID("length"), T(ASSIGN), X_ID("strLength"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 29 */
  SEQ ("  var end = length",
       X_KW(KEYWORD_VAR), X_ID("end"), T(ASSIGN), X_ID("length"), X_EOF);
  /* line 30 */
  SEQ ("  if length > 3 then",
       X_KW(KEYWORD_IF), X_ID("length"), T(GT), X_INT(3),
       X_KW(KEYWORD_THEN), X_EOF);
  /* line 31 */
  SEQ ("    end = 3",
       X_ID("end"), T(ASSIGN), X_INT(3), X_EOF);
  /* line 32 */
  SEQ ("  else  // podminka ma v zakladnim zadani vzdy obe vetve",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 33 */
  SEQ ("    ()",
       T(LPAREN), T(RPAREN), X_EOF);
  /* line 34 */
  SEQ ("  if length == 0 then",
       X_KW(KEYWORD_IF), X_ID("length"), T(EQ), X_INT(0),
       X_KW(KEYWORD_THEN), X_EOF);
  /* line 35 */
  SEQ ("    return \"\"",
       X_KW(KEYWORD_RETURN), X_STR(""), X_EOF);
  /* line 36 */
  SEQ ("  else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 37 */
  SEQ ("    return subStr(text, 0, end)",
       X_KW(KEYWORD_RETURN), X_ID("subStr"), T(LPAREN), X_ID("text"),
       T(COMMA), X_INT(0), T(COMMA), X_ID("end"), T(RPAREN), X_EOF);
  /* line 39 */
  SEQ ("// length se implicitne prevede na Double, protoze prava strana deleni",
       X_EOF);
  /* line 40 */
  SEQ ("// obsahuje Double",
       X_EOF);
  /* line 41 */
  SEQ ("def halfLength(length: Int): Double = length / 2.0",
       X_KW(KEYWORD_DEF), X_ID("halfLength"), T(LPAREN), X_ID("length"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON),
       X_KW(KEYWORD_DOUBLE), T(ASSIGN), X_ID("length"), T(SLASH),
       X_DBL(2.0), X_EOF);
  /* line 43 */
  SEQ ("def showLine(text: String): Unit =",
       X_KW(KEYWORD_DEF), X_ID("showLine"), T(LPAREN), X_ID("text"),
       T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_UNIT), T(ASSIGN), X_EOF);
  /* line 44 */
  SEQ ("  print(text)",
       X_ID("print"), T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 45 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
  /* line 47 */
  SEQ ("@main def stringsExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("stringsExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 48 */
  SEQ ("  val raw = readLine()",
       X_KW(KEYWORD_VAL), X_ID("raw"), T(ASSIGN), X_ID("readLine"),
       T(LPAREN), T(RPAREN), X_EOF);
  /* line 49 */
  SEQ ("  val text = withoutLineFeed(raw)",
       X_KW(KEYWORD_VAL), X_ID("text"), T(ASSIGN), X_ID("withoutLineFeed"),
       T(LPAREN), X_ID("raw"), T(RPAREN), X_EOF);
  /* line 50 */
  SEQ ("  val backwards = reverse(text)",
       X_KW(KEYWORD_VAL), X_ID("backwards"), T(ASSIGN), X_ID("reverse"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 51 */
  SEQ ("  val first = prefix(text)",
       X_KW(KEYWORD_VAL), X_ID("first"), T(ASSIGN), X_ID("prefix"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 52 */
  SEQ ("  val length = strLength(text)",
       X_KW(KEYWORD_VAL), X_ID("length"), T(ASSIGN), X_ID("strLength"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 53 */
  SEQ ("  val half = halfLength(length)",
       X_KW(KEYWORD_VAL), X_ID("half"), T(ASSIGN), X_ID("halfLength"),
       T(LPAREN), X_ID("length"), T(RPAREN), X_EOF);
  /* line 54 */
  SEQ ("  val halfText = toStr(half)",
       X_KW(KEYWORD_VAL), X_ID("halfText"), T(ASSIGN), X_ID("toStr"),
       T(LPAREN), X_ID("half"), T(RPAREN), X_EOF);
  /* line 55 */
  SEQ ("  showLine(backwards)",
       X_ID("showLine"), T(LPAREN), X_ID("backwards"), T(RPAREN), X_EOF);
  /* line 56 */
  SEQ ("  showLine(first)",
       X_ID("showLine"), T(LPAREN), X_ID("first"), T(RPAREN), X_EOF);
  /* line 57 */
  SEQ ("  print(\"length: \")",
       X_ID("print"), T(LPAREN), X_STR("length: "), T(RPAREN), X_EOF);
  /* line 58 */
  SEQ ("  print(length)",
       X_ID("print"), T(LPAREN), X_ID("length"), T(RPAREN), X_EOF);
  /* line 59 */
  SEQ ("  print(\"\\nhalf: \")",
       X_ID("print"), T(LPAREN), X_STR("\nhalf: "), T(RPAREN), X_EOF);
  /* line 60 */
  SEQ ("  showLine(halfText)",
       X_ID("showLine"), T(LPAREN), X_ID("halfText"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Zakladni zadani: retezce, vestavene funkce, return, implicitni konverze Int->Double\n"
         "import ifj26.*\n"
         "\n"
         "def withoutLineFeed(text: String): String =\n"
         "  val length = strLength(text)\n"
         "  if length == 0 then\n"
         "    return text\n"
         "  else\n"
         "    val last = length - 1\n"
         "    val code = ord(text, last)\n"
         "    if code == 10 then\n"
         "      return subStr(text, 0, last)\n"
         "    else\n"
         "      return text\n"
         "\n"
         "def reverse(text: String): String =\n"
         "  val length = strLength(text)\n"
         "  var index = length - 1\n"
         "  var result = \"\"\n"
         "  while index >= 0 do\n"
         "    val code = ord(text, index)\n"
         "    val character = chr(code)\n"
         "    result = result + character // konkatenace\n"
         "    index = index - 1\n"
         "  result\n"
         "\n"
         "def prefix(text: String): String =\n"
         "  val length = strLength(text)\n"
         "  var end = length\n"
         "  if length > 3 then\n"
         "    end = 3\n"
         "  else  // podminka ma v zakladnim zadani vzdy obe vetve\n"
         "    ()\n"
         "  if length == 0 then\n"
         "    return \"\"\n"
         "  else\n"
         "    return subStr(text, 0, end)\n"
         "\n"
         "// length se implicitne prevede na Double, protoze prava strana deleni\n"
         "// obsahuje Double\n"
         "def halfLength(length: Int): Double = length / 2.0\n"
         "\n"
         "def showLine(text: String): Unit =\n"
         "  print(text)\n"
         "  print(\"\\n\")\n"
         "\n"
         "@main def stringsExample(): Unit =\n"
         "  val raw = readLine()\n"
         "  val text = withoutLineFeed(raw)\n"
         "  val backwards = reverse(text)\n"
         "  val first = prefix(text)\n"
         "  val length = strLength(text)\n"
         "  val half = halfLength(length)\n"
         "  val halfText = toStr(half)\n"
         "  showLine(backwards)\n"
         "  showLine(first)\n"
         "  print(\"length: \")\n"
         "  print(length)\n"
         "  print(\"\\nhalf: \")\n"
         "  showLine(halfText)\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
       X_KW(KEYWORD_DEF), X_ID("withoutLineFeed"), T(LPAREN), X_ID("text"),
       T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_KW(KEYWORD_VAL), X_ID("length"),
       T(ASSIGN), X_ID("strLength"), T(LPAREN), X_ID("text"), T(RPAREN),
       X_KW(KEYWORD_IF), X_ID("length"), T(EQ), X_INT(0),
       X_KW(KEYWORD_THEN), X_KW(KEYWORD_RETURN), X_ID("text"),
       X_KW(KEYWORD_ELSE), X_KW(KEYWORD_VAL), X_ID("last"), T(ASSIGN),
       X_ID("length"), T(MINUS), X_INT(1), X_KW(KEYWORD_VAL), X_ID("code"),
       T(ASSIGN), X_ID("ord"), T(LPAREN), X_ID("text"), T(COMMA),
       X_ID("last"), T(RPAREN), X_KW(KEYWORD_IF), X_ID("code"), T(EQ),
       X_INT(10), X_KW(KEYWORD_THEN), X_KW(KEYWORD_RETURN), X_ID("subStr"),
       T(LPAREN), X_ID("text"), T(COMMA), X_INT(0), T(COMMA), X_ID("last"),
       T(RPAREN), X_KW(KEYWORD_ELSE), X_KW(KEYWORD_RETURN), X_ID("text"),
       X_KW(KEYWORD_DEF), X_ID("reverse"), T(LPAREN), X_ID("text"),
       T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_KW(KEYWORD_VAL), X_ID("length"),
       T(ASSIGN), X_ID("strLength"), T(LPAREN), X_ID("text"), T(RPAREN),
       X_KW(KEYWORD_VAR), X_ID("index"), T(ASSIGN), X_ID("length"),
       T(MINUS), X_INT(1), X_KW(KEYWORD_VAR), X_ID("result"), T(ASSIGN),
       X_STR(""), X_KW(KEYWORD_WHILE), X_ID("index"), T(GE), X_INT(0),
       X_KW(KEYWORD_DO), X_KW(KEYWORD_VAL), X_ID("code"), T(ASSIGN),
       X_ID("ord"), T(LPAREN), X_ID("text"), T(COMMA), X_ID("index"),
       T(RPAREN), X_KW(KEYWORD_VAL), X_ID("character"), T(ASSIGN),
       X_ID("chr"), T(LPAREN), X_ID("code"), T(RPAREN), X_ID("result"),
       T(ASSIGN), X_ID("result"), T(PLUS), X_ID("character"),
       X_ID("index"), T(ASSIGN), X_ID("index"), T(MINUS), X_INT(1),
       X_ID("result"), X_KW(KEYWORD_DEF), X_ID("prefix"), T(LPAREN),
       X_ID("text"), T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_KW(KEYWORD_VAL), X_ID("length"),
       T(ASSIGN), X_ID("strLength"), T(LPAREN), X_ID("text"), T(RPAREN),
       X_KW(KEYWORD_VAR), X_ID("end"), T(ASSIGN), X_ID("length"),
       X_KW(KEYWORD_IF), X_ID("length"), T(GT), X_INT(3),
       X_KW(KEYWORD_THEN), X_ID("end"), T(ASSIGN), X_INT(3),
       X_KW(KEYWORD_ELSE), T(LPAREN), T(RPAREN), X_KW(KEYWORD_IF),
       X_ID("length"), T(EQ), X_INT(0), X_KW(KEYWORD_THEN),
       X_KW(KEYWORD_RETURN), X_STR(""), X_KW(KEYWORD_ELSE),
       X_KW(KEYWORD_RETURN), X_ID("subStr"), T(LPAREN), X_ID("text"),
       T(COMMA), X_INT(0), T(COMMA), X_ID("end"), T(RPAREN),
       X_KW(KEYWORD_DEF), X_ID("halfLength"), T(LPAREN), X_ID("length"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON),
       X_KW(KEYWORD_DOUBLE), T(ASSIGN), X_ID("length"), T(SLASH),
       X_DBL(2.0), X_KW(KEYWORD_DEF), X_ID("showLine"), T(LPAREN),
       X_ID("text"), T(COLON), X_KW(KEYWORD_STRING), T(RPAREN), T(COLON),
       X_KW(KEYWORD_UNIT), T(ASSIGN), X_ID("print"), T(LPAREN),
       X_ID("text"), T(RPAREN), X_ID("print"), T(LPAREN), X_STR("\n"),
       T(RPAREN), T(AT), X_ID("main"), X_KW(KEYWORD_DEF),
       X_ID("stringsExample"), T(LPAREN), T(RPAREN), T(COLON),
       X_KW(KEYWORD_UNIT), T(ASSIGN), X_KW(KEYWORD_VAL), X_ID("raw"),
       T(ASSIGN), X_ID("readLine"), T(LPAREN), T(RPAREN),
       X_KW(KEYWORD_VAL), X_ID("text"), T(ASSIGN), X_ID("withoutLineFeed"),
       T(LPAREN), X_ID("raw"), T(RPAREN), X_KW(KEYWORD_VAL),
       X_ID("backwards"), T(ASSIGN), X_ID("reverse"), T(LPAREN),
       X_ID("text"), T(RPAREN), X_KW(KEYWORD_VAL), X_ID("first"),
       T(ASSIGN), X_ID("prefix"), T(LPAREN), X_ID("text"), T(RPAREN),
       X_KW(KEYWORD_VAL), X_ID("length"), T(ASSIGN), X_ID("strLength"),
       T(LPAREN), X_ID("text"), T(RPAREN), X_KW(KEYWORD_VAL), X_ID("half"),
       T(ASSIGN), X_ID("halfLength"), T(LPAREN), X_ID("length"), T(RPAREN),
       X_KW(KEYWORD_VAL), X_ID("halfText"), T(ASSIGN), X_ID("toStr"),
       T(LPAREN), X_ID("half"), T(RPAREN), X_ID("showLine"), T(LPAREN),
       X_ID("backwards"), T(RPAREN), X_ID("showLine"), T(LPAREN),
       X_ID("first"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("length: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("length"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\nhalf: "), T(RPAREN), X_ID("showLine"), T(LPAREN),
       X_ID("halfText"), T(RPAREN), X_EOF);
}

/* ========================================================= extensions == */

/* extensions/funexp.scala - requires: FUNEXP */
static void
test_example_extensions_funexp (void)
{
  /* line 1 */
  SEQ ("// Rozsireni FUNEXP",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("def traced(value: Int): Int =",
       X_KW(KEYWORD_DEF), X_ID("traced"), T(LPAREN), X_ID("value"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_EOF);
  /* line 5 */
  SEQ ("  print(\"[\")",
       X_ID("print"), T(LPAREN), X_STR("["), T(RPAREN), X_EOF);
  /* line 6 */
  SEQ ("  print(value)",
       X_ID("print"), T(LPAREN), X_ID("value"), T(RPAREN), X_EOF);
  /* line 7 */
  SEQ ("  print(\"]\")",
       X_ID("print"), T(LPAREN), X_STR("]"), T(RPAREN), X_EOF);
  /* line 8 */
  SEQ ("  value",
       X_ID("value"), X_EOF);
  /* line 10 */
  SEQ ("@main def funexpExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("funexpExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 11 */
  SEQ ("  val result = traced(2) + 3 * traced(traced(4) + 1)  // vyrazy jako argumenty, volani uvnitr vyrazu",
       X_KW(KEYWORD_VAL), X_ID("result"), T(ASSIGN), X_ID("traced"),
       T(LPAREN), X_INT(2), T(RPAREN), T(PLUS), X_INT(3), T(STAR),
       X_ID("traced"), T(LPAREN), X_ID("traced"), T(LPAREN), X_INT(4),
       T(RPAREN), T(PLUS), X_INT(1), T(RPAREN), X_EOF);
  /* line 12 */
  SEQ ("  // na vystupu si povsimnete, v jakem poradi jsou funkce volany!",
       X_EOF);
  /* line 13 */
  SEQ ("  print(\"\\nresult: \")",
       X_ID("print"), T(LPAREN), X_STR("\nresult: "), T(RPAREN), X_EOF);
  /* line 14 */
  SEQ ("  print(toStr(result))",
       X_ID("print"), T(LPAREN), X_ID("toStr"), T(LPAREN), X_ID("result"),
       T(RPAREN), T(RPAREN), X_EOF);
  /* line 15 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni FUNEXP\n"
         "import ifj26.*\n"
         "\n"
         "def traced(value: Int): Int =\n"
         "  print(\"[\")\n"
         "  print(value)\n"
         "  print(\"]\")\n"
         "  value\n"
         "\n"
         "@main def funexpExample(): Unit =\n"
         "  val result = traced(2) + 3 * traced(traced(4) + 1)  // vyrazy jako argumenty, volani uvnitr vyrazu\n"
         "  // na vystupu si povsimnete, v jakem poradi jsou funkce volany!\n"
         "  print(\"\\nresult: \")\n"
         "  print(toStr(result))\n"
         "  print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
       X_KW(KEYWORD_DEF), X_ID("traced"), T(LPAREN), X_ID("value"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("print"), T(LPAREN), X_STR("["), T(RPAREN),
       X_ID("print"), T(LPAREN), X_ID("value"), T(RPAREN), X_ID("print"),
       T(LPAREN), X_STR("]"), T(RPAREN), X_ID("value"), T(AT),
       X_ID("main"), X_KW(KEYWORD_DEF), X_ID("funexpExample"), T(LPAREN),
       T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_KW(KEYWORD_VAL), X_ID("result"), T(ASSIGN), X_ID("traced"),
       T(LPAREN), X_INT(2), T(RPAREN), T(PLUS), X_INT(3), T(STAR),
       X_ID("traced"), T(LPAREN), X_ID("traced"), T(LPAREN), X_INT(4),
       T(RPAREN), T(PLUS), X_INT(1), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\nresult: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("toStr"), T(LPAREN), X_ID("result"), T(RPAREN), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
}

/* extensions/boolthen.scala - requires: BOOLTHEN: ! && || Boolean */
static void
test_example_extensions_boolthen (void)
{
  /* line 1 */
  SEQ ("// Rozsireni BOOLTHEN",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("def negate(value: Boolean): Boolean = !value",
       X_KW(KEYWORD_DEF), X_ID("negate"), T(LPAREN), X_ID("value"),
       T(COLON), X_KW(KW_BOOLEAN), T(RPAREN), T(COLON), X_KW(KW_BOOLEAN),
       T(ASSIGN), T(NOT), X_ID("value"), X_EOF);
  /* line 6 */
  SEQ ("@main def boolthenExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("boolthenExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 7 */
  SEQ ("  val enabled = readBoolean()",
       X_KW(KEYWORD_VAL), X_ID("enabled"), T(ASSIGN), X_ID("readBoolean"),
       T(LPAREN), T(RPAREN), X_EOF);
  /* line 8 */
  SEQ ("  var divisor = 0",
       X_KW(KEYWORD_VAR), X_ID("divisor"), T(ASSIGN), X_INT(0), X_EOF);
  /* line 9 */
  SEQ ("  if enabled then",
       X_KW(KEYWORD_IF), X_ID("enabled"), X_KW(KEYWORD_THEN), X_EOF);
  /* line 10 */
  SEQ ("    divisor = 2",
       X_ID("divisor"), T(ASSIGN), X_INT(2), X_EOF);
  /* line 11 */
  SEQ ("  else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 12 */
  SEQ ("    ()",
       T(LPAREN), T(RPAREN), X_EOF);
  /* line 13 */
  SEQ ("  val safe = divisor != 0 && (10 / divisor > 1)",
       X_KW(KEYWORD_VAL), X_ID("safe"), T(ASSIGN), X_ID("divisor"), T(NE),
       X_INT(0), T(AND), T(LPAREN), X_INT(10), T(SLASH), X_ID("divisor"),
       T(GT), X_INT(1), T(RPAREN), X_EOF);
  /* line 14 */
  SEQ ("  val inverted = negate(enabled)",
       X_KW(KEYWORD_VAL), X_ID("inverted"), T(ASSIGN), X_ID("negate"),
       T(LPAREN), X_ID("enabled"), T(RPAREN), X_EOF);
  /* line 15 */
  SEQ ("  val either = enabled || inverted",
       X_KW(KEYWORD_VAL), X_ID("either"), T(ASSIGN), X_ID("enabled"),
       T(OR), X_ID("inverted"), X_EOF);
  /* line 16 */
  SEQ ("  print(\"safe: \")",
       X_ID("print"), T(LPAREN), X_STR("safe: "), T(RPAREN), X_EOF);
  /* line 17 */
  SEQ ("  print(safe)",
       X_ID("print"), T(LPAREN), X_ID("safe"), T(RPAREN), X_EOF);
  /* line 18 */
  SEQ ("  print(\"\\neither: \")",
       X_ID("print"), T(LPAREN), X_STR("\neither: "), T(RPAREN), X_EOF);
  /* line 19 */
  SEQ ("  print(either)",
       X_ID("print"), T(LPAREN), X_ID("either"), T(RPAREN), X_EOF);
  /* line 20 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
  /* line 21 */
  SEQ ("  if safe then",
       X_KW(KEYWORD_IF), X_ID("safe"), X_KW(KEYWORD_THEN), X_EOF);
  /* line 22 */
  SEQ ("    print(\"ready\\n\")",
       X_ID("print"), T(LPAREN), X_STR("ready\n"), T(RPAREN), X_EOF);
  /* line 23 */
  SEQ ("  else if enabled then",
       X_KW(KEYWORD_ELSE), X_KW(KEYWORD_IF), X_ID("enabled"),
       X_KW(KEYWORD_THEN), X_EOF);
  /* line 24 */
  SEQ ("    print(\"blocked\\n\")",
       X_ID("print"), T(LPAREN), X_STR("blocked\n"), T(RPAREN), X_EOF);
  /* line 25 */
  SEQ ("  else",
       X_KW(KEYWORD_ELSE), X_EOF);
  /* line 26 */
  SEQ ("    print(\"disabled\\n\")",
       X_ID("print"), T(LPAREN), X_STR("disabled\n"), T(RPAREN), X_EOF);
  /* line 27 */
  SEQ ("  if !enabled then  // podpora podminek bez vetve else",
       X_KW(KEYWORD_IF), T(NOT), X_ID("enabled"), X_KW(KEYWORD_THEN),
       X_EOF);
  /* line 28 */
  SEQ ("    print(\"input was false\\n\")",
       X_ID("print"), T(LPAREN), X_STR("input was false\n"), T(RPAREN),
       X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni BOOLTHEN\n"
         "import ifj26.*\n"
         "\n"
         "def negate(value: Boolean): Boolean = !value\n"
         "\n"
         "@main def boolthenExample(): Unit =\n"
         "  val enabled = readBoolean()\n"
         "  var divisor = 0\n"
         "  if enabled then\n"
         "    divisor = 2\n"
         "  else\n"
         "    ()\n"
         "  val safe = divisor != 0 && (10 / divisor > 1)\n"
         "  val inverted = negate(enabled)\n"
         "  val either = enabled || inverted\n"
         "  print(\"safe: \")\n"
         "  print(safe)\n"
         "  print(\"\\neither: \")\n"
         "  print(either)\n"
         "  print(\"\\n\")\n"
         "  if safe then\n"
         "    print(\"ready\\n\")\n"
         "  else if enabled then\n"
         "    print(\"blocked\\n\")\n"
         "  else\n"
         "    print(\"disabled\\n\")\n"
         "  if !enabled then  // podpora podminek bez vetve else\n"
         "    print(\"input was false\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
       X_KW(KEYWORD_DEF), X_ID("negate"), T(LPAREN), X_ID("value"),
       T(COLON), X_KW(KW_BOOLEAN), T(RPAREN), T(COLON), X_KW(KW_BOOLEAN),
       T(ASSIGN), T(NOT), X_ID("value"), T(AT), X_ID("main"),
       X_KW(KEYWORD_DEF), X_ID("boolthenExample"), T(LPAREN), T(RPAREN),
       T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN), X_KW(KEYWORD_VAL),
       X_ID("enabled"), T(ASSIGN), X_ID("readBoolean"), T(LPAREN),
       T(RPAREN), X_KW(KEYWORD_VAR), X_ID("divisor"), T(ASSIGN), X_INT(0),
       X_KW(KEYWORD_IF), X_ID("enabled"), X_KW(KEYWORD_THEN),
       X_ID("divisor"), T(ASSIGN), X_INT(2), X_KW(KEYWORD_ELSE), T(LPAREN),
       T(RPAREN), X_KW(KEYWORD_VAL), X_ID("safe"), T(ASSIGN),
       X_ID("divisor"), T(NE), X_INT(0), T(AND), T(LPAREN), X_INT(10),
       T(SLASH), X_ID("divisor"), T(GT), X_INT(1), T(RPAREN),
       X_KW(KEYWORD_VAL), X_ID("inverted"), T(ASSIGN), X_ID("negate"),
       T(LPAREN), X_ID("enabled"), T(RPAREN), X_KW(KEYWORD_VAL),
       X_ID("either"), T(ASSIGN), X_ID("enabled"), T(OR), X_ID("inverted"),
       X_ID("print"), T(LPAREN), X_STR("safe: "), T(RPAREN), X_ID("print"),
       T(LPAREN), X_ID("safe"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\neither: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("either"), T(RPAREN), X_ID("print"), T(LPAREN), X_STR("\n"),
       T(RPAREN), X_KW(KEYWORD_IF), X_ID("safe"), X_KW(KEYWORD_THEN),
       X_ID("print"), T(LPAREN), X_STR("ready\n"), T(RPAREN),
       X_KW(KEYWORD_ELSE), X_KW(KEYWORD_IF), X_ID("enabled"),
       X_KW(KEYWORD_THEN), X_ID("print"), T(LPAREN), X_STR("blocked\n"),
       T(RPAREN), X_KW(KEYWORD_ELSE), X_ID("print"), T(LPAREN),
       X_STR("disabled\n"), T(RPAREN), X_KW(KEYWORD_IF), T(NOT),
       X_ID("enabled"), X_KW(KEYWORD_THEN), X_ID("print"), T(LPAREN),
       X_STR("input was false\n"), T(RPAREN), X_EOF);
}

/* extensions/control.scala - requires: CONTROL: for, <-, to/until/by as identifiers */
static void
test_example_extensions_control (void)
{
  /* line 1 */
  SEQ ("// Rozsireni CONTROL (+ vyzadovane BOOLTHEN).",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("@main def controlExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("controlExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 5 */
  SEQ ("  val limit = 9",
       X_KW(KEYWORD_VAL), X_ID("limit"), T(ASSIGN), X_INT(9), X_EOF);
  /* line 6 */
  SEQ ("  val step = 2",
       X_KW(KEYWORD_VAL), X_ID("step"), T(ASSIGN), X_INT(2), X_EOF);
  /* line 7 */
  SEQ ("  val sign = if limit < 0 then -1 else if limit == 0 then 0 else 1  // podminka jako vyraz",
       X_KW(KEYWORD_VAL), X_ID("sign"), T(ASSIGN), X_KW(KEYWORD_IF),
       X_ID("limit"), T(LT), X_INT(0), X_KW(KEYWORD_THEN), T(MINUS),
       X_INT(1), X_KW(KEYWORD_ELSE), X_KW(KEYWORD_IF), X_ID("limit"),
       T(EQ), X_INT(0), X_KW(KEYWORD_THEN), X_INT(0), X_KW(KEYWORD_ELSE),
       X_INT(1), X_EOF);
  /* line 8 */
  SEQ ("  var sum = 0",
       X_KW(KEYWORD_VAR), X_ID("sum"), T(ASSIGN), X_INT(0), X_EOF);
  /* line 9 */
  SEQ ("  for  // for cyklus se strazemi",
       X_KW(KW_FOR), X_EOF);
  /* line 10 */
  SEQ ("    i <- 1 to limit by step",
       X_ID("i"), T(ARROW), X_INT(1), X_ID("to"), X_ID("limit"),
       X_ID("by"), X_ID("step"), X_EOF);
  /* line 11 */
  SEQ ("    if i != 5",
       X_KW(KEYWORD_IF), X_ID("i"), T(NE), X_INT(5), X_EOF);
  /* line 12 */
  SEQ ("    if i < 9",
       X_KW(KEYWORD_IF), X_ID("i"), T(LT), X_INT(9), X_EOF);
  /* line 13 */
  SEQ ("  do",
       X_KW(KEYWORD_DO), X_EOF);
  /* line 14 */
  SEQ ("    sum = sum + i",
       X_ID("sum"), T(ASSIGN), X_ID("sum"), T(PLUS), X_ID("i"), X_EOF);
  /* line 15 */
  SEQ ("  print(\"sign: \")",
       X_ID("print"), T(LPAREN), X_STR("sign: "), T(RPAREN), X_EOF);
  /* line 16 */
  SEQ ("  print(sign)",
       X_ID("print"), T(LPAREN), X_ID("sign"), T(RPAREN), X_EOF);
  /* line 17 */
  SEQ ("  print(\"\\nsum: \")",
       X_ID("print"), T(LPAREN), X_STR("\nsum: "), T(RPAREN), X_EOF);
  /* line 18 */
  SEQ ("  print(sum)",
       X_ID("print"), T(LPAREN), X_ID("sum"), T(RPAREN), X_EOF);
  /* line 19 */
  SEQ ("  print(\"\\ndescending:\")",
       X_ID("print"), T(LPAREN), X_STR("\ndescending:"), T(RPAREN), X_EOF);
  /* line 20 */
  SEQ ("  for i <- 6 to 2 by -2 do",
       X_KW(KW_FOR), X_ID("i"), T(ARROW), X_INT(6), X_ID("to"), X_INT(2),
       X_ID("by"), T(MINUS), X_INT(2), X_KW(KEYWORD_DO), X_EOF);
  /* line 21 */
  SEQ ("    print(\" \")",
       X_ID("print"), T(LPAREN), X_STR(" "), T(RPAREN), X_EOF);
  /* line 22 */
  SEQ ("    print(i)",
       X_ID("print"), T(LPAREN), X_ID("i"), T(RPAREN), X_EOF);
  /* line 23 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
  /* line 24 */
  SEQ ("  print(\"exclusive:\")",
       X_ID("print"), T(LPAREN), X_STR("exclusive:"), T(RPAREN), X_EOF);
  /* line 25 */
  SEQ ("  for i <- 0 until 3 do // jednoduchy for cyklus",
       X_KW(KW_FOR), X_ID("i"), T(ARROW), X_INT(0), X_ID("until"),
       X_INT(3), X_KW(KEYWORD_DO), X_EOF);
  /* line 26 */
  SEQ ("    print(\" \")",
       X_ID("print"), T(LPAREN), X_STR(" "), T(RPAREN), X_EOF);
  /* line 27 */
  SEQ ("    print(i)",
       X_ID("print"), T(LPAREN), X_ID("i"), T(RPAREN), X_EOF);
  /* line 28 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni CONTROL (+ vyzadovane BOOLTHEN).\n"
         "import ifj26.*\n"
         "\n"
         "@main def controlExample(): Unit =\n"
         "  val limit = 9\n"
         "  val step = 2\n"
         "  val sign = if limit < 0 then -1 else if limit == 0 then 0 else 1  // podminka jako vyraz\n"
         "  var sum = 0\n"
         "  for  // for cyklus se strazemi\n"
         "    i <- 1 to limit by step\n"
         "    if i != 5\n"
         "    if i < 9\n"
         "  do\n"
         "    sum = sum + i\n"
         "  print(\"sign: \")\n"
         "  print(sign)\n"
         "  print(\"\\nsum: \")\n"
         "  print(sum)\n"
         "  print(\"\\ndescending:\")\n"
         "  for i <- 6 to 2 by -2 do\n"
         "    print(\" \")\n"
         "    print(i)\n"
         "  print(\"\\n\")\n"
         "  print(\"exclusive:\")\n"
         "  for i <- 0 until 3 do // jednoduchy for cyklus\n"
         "    print(\" \")\n"
         "    print(i)\n"
         "  print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), T(AT),
       X_ID("main"), X_KW(KEYWORD_DEF), X_ID("controlExample"), T(LPAREN),
       T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_KW(KEYWORD_VAL), X_ID("limit"), T(ASSIGN), X_INT(9),
       X_KW(KEYWORD_VAL), X_ID("step"), T(ASSIGN), X_INT(2),
       X_KW(KEYWORD_VAL), X_ID("sign"), T(ASSIGN), X_KW(KEYWORD_IF),
       X_ID("limit"), T(LT), X_INT(0), X_KW(KEYWORD_THEN), T(MINUS),
       X_INT(1), X_KW(KEYWORD_ELSE), X_KW(KEYWORD_IF), X_ID("limit"),
       T(EQ), X_INT(0), X_KW(KEYWORD_THEN), X_INT(0), X_KW(KEYWORD_ELSE),
       X_INT(1), X_KW(KEYWORD_VAR), X_ID("sum"), T(ASSIGN), X_INT(0),
       X_KW(KW_FOR), X_ID("i"), T(ARROW), X_INT(1), X_ID("to"),
       X_ID("limit"), X_ID("by"), X_ID("step"), X_KW(KEYWORD_IF),
       X_ID("i"), T(NE), X_INT(5), X_KW(KEYWORD_IF), X_ID("i"), T(LT),
       X_INT(9), X_KW(KEYWORD_DO), X_ID("sum"), T(ASSIGN), X_ID("sum"),
       T(PLUS), X_ID("i"), X_ID("print"), T(LPAREN), X_STR("sign: "),
       T(RPAREN), X_ID("print"), T(LPAREN), X_ID("sign"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("\nsum: "), T(RPAREN),
       X_ID("print"), T(LPAREN), X_ID("sum"), T(RPAREN), X_ID("print"),
       T(LPAREN), X_STR("\ndescending:"), T(RPAREN), X_KW(KW_FOR),
       X_ID("i"), T(ARROW), X_INT(6), X_ID("to"), X_INT(2), X_ID("by"),
       T(MINUS), X_INT(2), X_KW(KEYWORD_DO), X_ID("print"), T(LPAREN),
       X_STR(" "), T(RPAREN), X_ID("print"), T(LPAREN), X_ID("i"),
       T(RPAREN), X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("exclusive:"), T(RPAREN),
       X_KW(KW_FOR), X_ID("i"), T(ARROW), X_INT(0), X_ID("until"),
       X_INT(3), X_KW(KEYWORD_DO), X_ID("print"), T(LPAREN), X_STR(" "),
       T(RPAREN), X_ID("print"), T(LPAREN), X_ID("i"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
}

/* extensions/valmem.scala - requires: VALMEM: dotted members */
static void
test_example_extensions_valmem (void)
{
  /* line 1 */
  SEQ ("// Rozsireni VALMEM",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("@main def valmemExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("valmemExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 5 */
  SEQ ("  val number = -3.75",
       X_KW(KEYWORD_VAL), X_ID("number"), T(ASSIGN), T(MINUS), X_DBL(3.75),
       X_EOF);
  /* line 6 */
  SEQ ("  val truncated = number.toInt",
       X_KW(KEYWORD_VAL), X_ID("truncated"), T(ASSIGN), X_ID("number"),
       T(DOT), X_ID("toInt"), X_EOF);
  /* line 7 */
  SEQ ("  val floored = number.floor",
       X_KW(KEYWORD_VAL), X_ID("floored"), T(ASSIGN), X_ID("number"),
       T(DOT), X_ID("floor"), X_EOF);
  /* line 8 */
  SEQ ("  val floorInt = number.floor.toInt",
       X_KW(KEYWORD_VAL), X_ID("floorInt"), T(ASSIGN), X_ID("number"),
       T(DOT), X_ID("floor"), T(DOT), X_ID("toInt"), X_EOF);
  /* line 9 */
  SEQ ("  val digits = truncated.toString",
       X_KW(KEYWORD_VAL), X_ID("digits"), T(ASSIGN), X_ID("truncated"),
       T(DOT), X_ID("toString"), X_EOF);
  /* line 10 */
  SEQ ("  val length = \"IFJ26\".length",
       X_KW(KEYWORD_VAL), X_ID("length"), T(ASSIGN), X_STR("IFJ26"),
       T(DOT), X_ID("length"), X_EOF);
  /* line 11 */
  SEQ ("  val done: Unit = ()",
       X_KW(KEYWORD_VAL), X_ID("done"), T(COLON), X_KW(KEYWORD_UNIT),
       T(ASSIGN), T(LPAREN), T(RPAREN), X_EOF);
  /* line 12 */
  SEQ ("  val unitText = done.toString",
       X_KW(KEYWORD_VAL), X_ID("unitText"), T(ASSIGN), X_ID("done"),
       T(DOT), X_ID("toString"), X_EOF);
  /* line 13 */
  SEQ ("  print(\"truncated: \")",
       X_ID("print"), T(LPAREN), X_STR("truncated: "), T(RPAREN), X_EOF);
  /* line 14 */
  SEQ ("  print(digits)",
       X_ID("print"), T(LPAREN), X_ID("digits"), T(RPAREN), X_EOF);
  /* line 15 */
  SEQ ("  print(\"\\nfloor: \")",
       X_ID("print"), T(LPAREN), X_STR("\nfloor: "), T(RPAREN), X_EOF);
  /* line 16 */
  SEQ ("  print(floored)",
       X_ID("print"), T(LPAREN), X_ID("floored"), T(RPAREN), X_EOF);
  /* line 17 */
  SEQ ("  print(\"\\nfloor Int: \")",
       X_ID("print"), T(LPAREN), X_STR("\nfloor Int: "), T(RPAREN), X_EOF);
  /* line 18 */
  SEQ ("  print(floorInt)",
       X_ID("print"), T(LPAREN), X_ID("floorInt"), T(RPAREN), X_EOF);
  /* line 19 */
  SEQ ("  print(\"\\nlength: \")",
       X_ID("print"), T(LPAREN), X_STR("\nlength: "), T(RPAREN), X_EOF);
  /* line 20 */
  SEQ ("  print(length)",
       X_ID("print"), T(LPAREN), X_ID("length"), T(RPAREN), X_EOF);
  /* line 21 */
  SEQ ("  print(\"\\nUnit: \")",
       X_ID("print"), T(LPAREN), X_STR("\nUnit: "), T(RPAREN), X_EOF);
  /* line 22 */
  SEQ ("  print(unitText)",
       X_ID("print"), T(LPAREN), X_ID("unitText"), T(RPAREN), X_EOF);
  /* line 23 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni VALMEM\n"
         "import ifj26.*\n"
         "\n"
         "@main def valmemExample(): Unit =\n"
         "  val number = -3.75\n"
         "  val truncated = number.toInt\n"
         "  val floored = number.floor\n"
         "  val floorInt = number.floor.toInt\n"
         "  val digits = truncated.toString\n"
         "  val length = \"IFJ26\".length\n"
         "  val done: Unit = ()\n"
         "  val unitText = done.toString\n"
         "  print(\"truncated: \")\n"
         "  print(digits)\n"
         "  print(\"\\nfloor: \")\n"
         "  print(floored)\n"
         "  print(\"\\nfloor Int: \")\n"
         "  print(floorInt)\n"
         "  print(\"\\nlength: \")\n"
         "  print(length)\n"
         "  print(\"\\nUnit: \")\n"
         "  print(unitText)\n"
         "  print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), T(AT),
       X_ID("main"), X_KW(KEYWORD_DEF), X_ID("valmemExample"), T(LPAREN),
       T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_KW(KEYWORD_VAL), X_ID("number"), T(ASSIGN), T(MINUS), X_DBL(3.75),
       X_KW(KEYWORD_VAL), X_ID("truncated"), T(ASSIGN), X_ID("number"),
       T(DOT), X_ID("toInt"), X_KW(KEYWORD_VAL), X_ID("floored"),
       T(ASSIGN), X_ID("number"), T(DOT), X_ID("floor"), X_KW(KEYWORD_VAL),
       X_ID("floorInt"), T(ASSIGN), X_ID("number"), T(DOT), X_ID("floor"),
       T(DOT), X_ID("toInt"), X_KW(KEYWORD_VAL), X_ID("digits"), T(ASSIGN),
       X_ID("truncated"), T(DOT), X_ID("toString"), X_KW(KEYWORD_VAL),
       X_ID("length"), T(ASSIGN), X_STR("IFJ26"), T(DOT), X_ID("length"),
       X_KW(KEYWORD_VAL), X_ID("done"), T(COLON), X_KW(KEYWORD_UNIT),
       T(ASSIGN), T(LPAREN), T(RPAREN), X_KW(KEYWORD_VAL),
       X_ID("unitText"), T(ASSIGN), X_ID("done"), T(DOT), X_ID("toString"),
       X_ID("print"), T(LPAREN), X_STR("truncated: "), T(RPAREN),
       X_ID("print"), T(LPAREN), X_ID("digits"), T(RPAREN), X_ID("print"),
       T(LPAREN), X_STR("\nfloor: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("floored"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\nfloor Int: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("floorInt"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\nlength: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("length"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\nUnit: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("unitText"), T(RPAREN), X_ID("print"), T(LPAREN), X_STR("\n"),
       T(RPAREN), X_EOF);
}

/* extensions/interpolateds.scala - requires: INTERPOLATEDS: s"..." is ID(s) + plain STR */
static void
test_example_extensions_interpolateds (void)
{
  /* line 1 */
  SEQ ("// Rozsireni INTERPOLATEDS",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("@main def interpolatedsExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF),
       X_ID("interpolatedsExample"), T(LPAREN), T(RPAREN), T(COLON),
       X_KW(KEYWORD_UNIT), T(ASSIGN), X_EOF);
  /* line 5 */
  SEQ ("  val course = \"IFJ\"",
       X_KW(KEYWORD_VAL), X_ID("course"), T(ASSIGN), X_STR("IFJ"), X_EOF);
  /* line 6 */
  SEQ ("  val year = 26",
       X_KW(KEYWORD_VAL), X_ID("year"), T(ASSIGN), X_INT(26), X_EOF);
  /* line 7 */
  SEQ ("  val count = 2",
       X_KW(KEYWORD_VAL), X_ID("count"), T(ASSIGN), X_INT(2), X_EOF);
  /* line 8 */
  SEQ ("  val message = s\"$course$year: ${count + 1} examples cost $$0.\"",
       X_KW(KEYWORD_VAL), X_ID("message"), T(ASSIGN), X_ID("s"),
       X_STR("$course$year: ${count + 1} examples cost $$0."), X_EOF);
  /* line 9-10 */
  SEQ ("  val multiline = s\"\"\"He said \"hello\", $course.\nNext year: ${year + 1}.\"\"\"",
       X_KW(KEYWORD_VAL), X_ID("multiline"), T(ASSIGN), X_ID("s"),
       X_STR("He said \"hello\", $course.\nNext year: ${year + 1}."),
       X_EOF);
  /* line 11 */
  SEQ ("  print(message)",
       X_ID("print"), T(LPAREN), X_ID("message"), T(RPAREN), X_EOF);
  /* line 12 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
  /* line 13 */
  SEQ ("  print(multiline)",
       X_ID("print"), T(LPAREN), X_ID("multiline"), T(RPAREN), X_EOF);
  /* line 14 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni INTERPOLATEDS\n"
         "import ifj26.*\n"
         "\n"
         "@main def interpolatedsExample(): Unit =\n"
         "  val course = \"IFJ\"\n"
         "  val year = 26\n"
         "  val count = 2\n"
         "  val message = s\"$course$year: ${count + 1} examples cost $$0.\"\n"
         "  val multiline = s\"\"\"He said \"hello\", $course.\n"
         "Next year: ${year + 1}.\"\"\"\n"
         "  print(message)\n"
         "  print(\"\\n\")\n"
         "  print(multiline)\n"
         "  print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), T(AT),
       X_ID("main"), X_KW(KEYWORD_DEF), X_ID("interpolatedsExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_KW(KEYWORD_VAL), X_ID("course"), T(ASSIGN), X_STR("IFJ"),
       X_KW(KEYWORD_VAL), X_ID("year"), T(ASSIGN), X_INT(26),
       X_KW(KEYWORD_VAL), X_ID("count"), T(ASSIGN), X_INT(2),
       X_KW(KEYWORD_VAL), X_ID("message"), T(ASSIGN), X_ID("s"),
       X_STR("$course$year: ${count + 1} examples cost $$0."),
       X_KW(KEYWORD_VAL), X_ID("multiline"), T(ASSIGN), X_ID("s"),
       X_STR("He said \"hello\", $course.\nNext year: ${year + 1}."),
       X_ID("print"), T(LPAREN), X_ID("message"), T(RPAREN), X_ID("print"),
       T(LPAREN), X_STR("\n"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("multiline"), T(RPAREN), X_ID("print"), T(LPAREN), X_STR("\n"),
       T(RPAREN), X_EOF);
}

/* extensions/extkw.scala - requires: EXTKW: extension */
static void
test_example_extensions_extkw (void)
{
  /* line 1 */
  SEQ ("// Rozsireni EXTKW",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("extension (value: Int)  // klicove slovo extension definuje metody na typu Int",
       X_KW(KW_EXTENSION), T(LPAREN), X_ID("value"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), X_EOF);
  /* line 5 */
  SEQ ("  def twice: Int = value * 2  // bezparametricka metoda (volana bez ())",
       X_KW(KEYWORD_DEF), X_ID("twice"), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("value"), T(STAR), X_INT(2), X_EOF);
  /* line 6 */
  SEQ ("  def label(): String =  // metoda s prazdnym seznamem parametru (volana s ())",
       X_KW(KEYWORD_DEF), X_ID("label"), T(LPAREN), T(RPAREN), T(COLON),
       X_KW(KEYWORD_STRING), T(ASSIGN), X_EOF);
  /* line 7 */
  SEQ ("    val text = toStr(value)",
       X_KW(KEYWORD_VAL), X_ID("text"), T(ASSIGN), X_ID("toStr"),
       T(LPAREN), X_ID("value"), T(RPAREN), X_EOF);
  /* line 8 */
  SEQ ("    \"value=\" + text",
       X_STR("value="), T(PLUS), X_ID("text"), X_EOF);
  /* line 9 */
  SEQ ("  def plus(other: Int): Int = value + other",
       X_KW(KEYWORD_DEF), X_ID("plus"), T(LPAREN), X_ID("other"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("value"), T(PLUS), X_ID("other"), X_EOF);
  /* line 11 */
  SEQ ("@main def extkwExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("extkwExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 12 */
  SEQ ("  val n = 6",
       X_KW(KEYWORD_VAL), X_ID("n"), T(ASSIGN), X_INT(6), X_EOF);
  /* line 13 */
  SEQ ("  val doubled = n.twice",
       X_KW(KEYWORD_VAL), X_ID("doubled"), T(ASSIGN), X_ID("n"), T(DOT),
       X_ID("twice"), X_EOF);
  /* line 14 */
  SEQ ("  val increased = n.plus(3)",
       X_KW(KEYWORD_VAL), X_ID("increased"), T(ASSIGN), X_ID("n"), T(DOT),
       X_ID("plus"), T(LPAREN), X_INT(3), T(RPAREN), X_EOF);
  /* line 15 */
  SEQ ("  val text = n.label()",
       X_KW(KEYWORD_VAL), X_ID("text"), T(ASSIGN), X_ID("n"), T(DOT),
       X_ID("label"), T(LPAREN), T(RPAREN), X_EOF);
  /* line 16 */
  SEQ ("  print(text)",
       X_ID("print"), T(LPAREN), X_ID("text"), T(RPAREN), X_EOF);
  /* line 17 */
  SEQ ("  print(\"\\ntwice: \")",
       X_ID("print"), T(LPAREN), X_STR("\ntwice: "), T(RPAREN), X_EOF);
  /* line 18 */
  SEQ ("  print(doubled)",
       X_ID("print"), T(LPAREN), X_ID("doubled"), T(RPAREN), X_EOF);
  /* line 19 */
  SEQ ("  print(\"\\nplus: \")",
       X_ID("print"), T(LPAREN), X_STR("\nplus: "), T(RPAREN), X_EOF);
  /* line 20 */
  SEQ ("  print(increased)",
       X_ID("print"), T(LPAREN), X_ID("increased"), T(RPAREN), X_EOF);
  /* line 21 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni EXTKW\n"
         "import ifj26.*\n"
         "\n"
         "extension (value: Int)  // klicove slovo extension definuje metody na typu Int\n"
         "  def twice: Int = value * 2  // bezparametricka metoda (volana bez ())\n"
         "  def label(): String =  // metoda s prazdnym seznamem parametru (volana s ())\n"
         "    val text = toStr(value)\n"
         "    \"value=\" + text\n"
         "  def plus(other: Int): Int = value + other\n"
         "\n"
         "@main def extkwExample(): Unit =\n"
         "  val n = 6\n"
         "  val doubled = n.twice\n"
         "  val increased = n.plus(3)\n"
         "  val text = n.label()\n"
         "  print(text)\n"
         "  print(\"\\ntwice: \")\n"
         "  print(doubled)\n"
         "  print(\"\\nplus: \")\n"
         "  print(increased)\n"
         "  print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
       X_KW(KW_EXTENSION), T(LPAREN), X_ID("value"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), X_KW(KEYWORD_DEF), X_ID("twice"),
       T(COLON), X_KW(KEYWORD_INT), T(ASSIGN), X_ID("value"), T(STAR),
       X_INT(2), X_KW(KEYWORD_DEF), X_ID("label"), T(LPAREN), T(RPAREN),
       T(COLON), X_KW(KEYWORD_STRING), T(ASSIGN), X_KW(KEYWORD_VAL),
       X_ID("text"), T(ASSIGN), X_ID("toStr"), T(LPAREN), X_ID("value"),
       T(RPAREN), X_STR("value="), T(PLUS), X_ID("text"),
       X_KW(KEYWORD_DEF), X_ID("plus"), T(LPAREN), X_ID("other"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("value"), T(PLUS), X_ID("other"), T(AT),
       X_ID("main"), X_KW(KEYWORD_DEF), X_ID("extkwExample"), T(LPAREN),
       T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_KW(KEYWORD_VAL), X_ID("n"), T(ASSIGN), X_INT(6),
       X_KW(KEYWORD_VAL), X_ID("doubled"), T(ASSIGN), X_ID("n"), T(DOT),
       X_ID("twice"), X_KW(KEYWORD_VAL), X_ID("increased"), T(ASSIGN),
       X_ID("n"), T(DOT), X_ID("plus"), T(LPAREN), X_INT(3), T(RPAREN),
       X_KW(KEYWORD_VAL), X_ID("text"), T(ASSIGN), X_ID("n"), T(DOT),
       X_ID("label"), T(LPAREN), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("text"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\ntwice: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("doubled"), T(RPAREN), X_ID("print"), T(LPAREN),
       X_STR("\nplus: "), T(RPAREN), X_ID("print"), T(LPAREN),
       X_ID("increased"), T(RPAREN), X_ID("print"), T(LPAREN), X_STR("\n"),
       T(RPAREN), X_EOF);
}

/* extensions/paramlists.scala - requires: PARAMLISTS */
static void
test_example_extensions_paramlists (void)
{
  /* line 1 */
  SEQ ("// Rozsireni PARAMLISTS",
       X_EOF);
  /* line 2 */
  SEQ ("import ifj26.*",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR), X_EOF);
  /* line 4 */
  SEQ ("// funkce bez seznamu parametru",
       X_EOF);
  /* line 5 */
  SEQ ("def answer: Int =",
       X_KW(KEYWORD_DEF), X_ID("answer"), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_EOF);
  /* line 6 */
  SEQ ("  print(\"answer\\n\")",
       X_ID("print"), T(LPAREN), X_STR("answer\n"), T(RPAREN), X_EOF);
  /* line 7 */
  SEQ ("  40",
       X_INT(40), X_EOF);
  /* line 9 */
  SEQ ("// funkce se tremi seznamy parametru",
       X_EOF);
  /* line 10 */
  SEQ ("def add(left: Int)(middle: Int)(right: Int): Int = left + middle + right",
       X_KW(KEYWORD_DEF), X_ID("add"), T(LPAREN), X_ID("left"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), T(LPAREN), X_ID("middle"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), T(LPAREN), X_ID("right"), T(COLON),
       X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("left"), T(PLUS), X_ID("middle"), T(PLUS),
       X_ID("right"), X_EOF);
  /* line 12 */
  SEQ ("// funkce s jednim prazdnym seznamem parametru a druhym o jednom parametru",
       X_EOF);
  /* line 13 */
  SEQ ("def offset()(value: Int): Int = value + 1",
       X_KW(KEYWORD_DEF), X_ID("offset"), T(LPAREN), T(RPAREN), T(LPAREN),
       X_ID("value"), T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON),
       X_KW(KEYWORD_INT), T(ASSIGN), X_ID("value"), T(PLUS), X_INT(1),
       X_EOF);
  /* line 15 */
  SEQ ("@main def paramlistsExample(): Unit =",
       T(AT), X_ID("main"), X_KW(KEYWORD_DEF), X_ID("paramlistsExample"),
       T(LPAREN), T(RPAREN), T(COLON), X_KW(KEYWORD_UNIT), T(ASSIGN),
       X_EOF);
  /* line 16 */
  SEQ ("  // funkce 'answer' se vyhodnoti dvakrat!",
       X_EOF);
  /* line 17 */
  SEQ ("  val first = answer",
       X_KW(KEYWORD_VAL), X_ID("first"), T(ASSIGN), X_ID("answer"), X_EOF);
  /* line 18 */
  SEQ ("  val second = answer",
       X_KW(KEYWORD_VAL), X_ID("second"), T(ASSIGN), X_ID("answer"), X_EOF);
  /* line 19 */
  SEQ ("  val total = add(first)(second)(2)",
       X_KW(KEYWORD_VAL), X_ID("total"), T(ASSIGN), X_ID("add"), T(LPAREN),
       X_ID("first"), T(RPAREN), T(LPAREN), X_ID("second"), T(RPAREN),
       T(LPAREN), X_INT(2), T(RPAREN), X_EOF);
  /* line 20 */
  SEQ ("  val result = offset()(total)",
       X_KW(KEYWORD_VAL), X_ID("result"), T(ASSIGN), X_ID("offset"),
       T(LPAREN), T(RPAREN), T(LPAREN), X_ID("total"), T(RPAREN), X_EOF);
  /* line 21 */
  SEQ ("  print(result)",
       X_ID("print"), T(LPAREN), X_ID("result"), T(RPAREN), X_EOF);
  /* line 22 */
  SEQ ("  print(\"\\n\")",
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);

  /* the whole program at once */
  SEQ (
         "// Rozsireni PARAMLISTS\n"
         "import ifj26.*\n"
         "\n"
         "// funkce bez seznamu parametru\n"
         "def answer: Int =\n"
         "  print(\"answer\\n\")\n"
         "  40\n"
         "\n"
         "// funkce se tremi seznamy parametru\n"
         "def add(left: Int)(middle: Int)(right: Int): Int = left + middle + right\n"
         "\n"
         "// funkce s jednim prazdnym seznamem parametru a druhym o jednom parametru\n"
         "def offset()(value: Int): Int = value + 1\n"
         "\n"
         "@main def paramlistsExample(): Unit =\n"
         "  // funkce 'answer' se vyhodnoti dvakrat!\n"
         "  val first = answer\n"
         "  val second = answer\n"
         "  val total = add(first)(second)(2)\n"
         "  val result = offset()(total)\n"
         "  print(result)\n"
         "  print(\"\\n\")\n",
       X_KW(KEYWORD_IMPORT), X_ID("ifj26"), T(DOT), T(STAR),
       X_KW(KEYWORD_DEF), X_ID("answer"), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("print"), T(LPAREN), X_STR("answer\n"), T(RPAREN),
       X_INT(40), X_KW(KEYWORD_DEF), X_ID("add"), T(LPAREN), X_ID("left"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(LPAREN), X_ID("middle"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(LPAREN), X_ID("right"),
       T(COLON), X_KW(KEYWORD_INT), T(RPAREN), T(COLON), X_KW(KEYWORD_INT),
       T(ASSIGN), X_ID("left"), T(PLUS), X_ID("middle"), T(PLUS),
       X_ID("right"), X_KW(KEYWORD_DEF), X_ID("offset"), T(LPAREN),
       T(RPAREN), T(LPAREN), X_ID("value"), T(COLON), X_KW(KEYWORD_INT),
       T(RPAREN), T(COLON), X_KW(KEYWORD_INT), T(ASSIGN), X_ID("value"),
       T(PLUS), X_INT(1), T(AT), X_ID("main"), X_KW(KEYWORD_DEF),
       X_ID("paramlistsExample"), T(LPAREN), T(RPAREN), T(COLON),
       X_KW(KEYWORD_UNIT), T(ASSIGN), X_KW(KEYWORD_VAL), X_ID("first"),
       T(ASSIGN), X_ID("answer"), X_KW(KEYWORD_VAL), X_ID("second"),
       T(ASSIGN), X_ID("answer"), X_KW(KEYWORD_VAL), X_ID("total"),
       T(ASSIGN), X_ID("add"), T(LPAREN), X_ID("first"), T(RPAREN),
       T(LPAREN), X_ID("second"), T(RPAREN), T(LPAREN), X_INT(2),
       T(RPAREN), X_KW(KEYWORD_VAL), X_ID("result"), T(ASSIGN),
       X_ID("offset"), T(LPAREN), T(RPAREN), T(LPAREN), X_ID("total"),
       T(RPAREN), X_ID("print"), T(LPAREN), X_ID("result"), T(RPAREN),
       X_ID("print"), T(LPAREN), X_STR("\n"), T(RPAREN), X_EOF);
}


/* ---------------------------------------------------- INTERPOLATEDS --- */

/* The scanner does not expand interpolation: s"..." is ID(s) followed by an
 * ordinary STRING token. $id, ${expr} and $$ are expanded by the parser.
 * These cases pin down exactly what the parser receives. */
static void
test_interpolated_strings_are_raw (void)
{
  SEQ ("s\"$$\"", X_ID ("s"), X_STR ("$$"), X_EOF);
  SEQ ("s\"$name\"", X_ID ("s"), X_STR ("$name"), X_EOF);
  SEQ ("s\"${n + 1}\"", X_ID ("s"), X_STR ("${n + 1}"), X_EOF);
  SEQ ("s\"$a${b}$$c\"", X_ID ("s"), X_STR ("$a${b}$$c"), X_EOF);
  SEQ ("s\"\", s\"x\"", X_ID ("s"), X_STR (""), T (COMMA), X_ID ("s"),
       X_STR ("x"), X_EOF);
  SEQ ("print(s\"$x\")", X_ID ("print"), T (LPAREN), X_ID ("s"), X_STR ("$x"),
       T (RPAREN), X_EOF);
}

static void
test_interpolated_strings_escapes (void)
{
  /* single-line: escapes are already evaluated by the scanner */
  SEQ ("s\"\\\"q\\\"\"", X_ID ("s"), X_STR ("\"q\""), X_EOF);
  SEQ ("s\"a\\n$x\"", X_ID ("s"), X_STR ("a\n$x"), X_EOF);
  SEQ ("s\"\\\\$x\"", X_ID ("s"), X_STR ("\\$x"), X_EOF);
  /* multi-line: quotes are literal, escapes are NOT evaluated */
  SEQ ("s\"\"\"a \"b\" c\"\"\"", X_ID ("s"), X_STR ("a \"b\" c"), X_EOF);
  SEQ ("s\"\"\"a\\n$x\"\"\"", X_ID ("s"), X_STR ("a\\n$x"), X_EOF);
  SEQ ("s\"\"\"l1\n${x}\nl3\"\"\"", X_ID ("s"), X_STR ("l1\n${x}\nl3"),
       X_EOF);
}

static void
test_interpolated_strings_prefix_is_just_an_identifier (void)
{
  /* the parser must not rely on the scanner to tell s"x" from s "x" */
  SEQ ("s \"x\"", X_ID ("s"), X_STR ("x"), X_EOF);
  SEQ ("s\"x\"", X_ID ("s"), X_STR ("x"), X_EOF);
  SEQ ("sx\"y\"", X_ID ("sx"), X_STR ("y"), X_EOF);
}

static void
test_interpolated_strings_invalid (void)
{
  SEQ ("s\"$x", X_ID ("s"), X_ERR);   /* unterminated */
  SEQ ("s\"${x", X_ID ("s"), X_ERR);
  SEQ ("s\"\"\"$x", X_ID ("s"), X_ERR);
  SEQ ("s\"a\nb\"", X_ID ("s"), X_ERR); /* real line break in single-line */
}

int
main (int argc, char **argv)
{
  t_init (argc, argv);
  t_skip[0] = TOK_EOL;
  t_skip[1] = TOK_INDENT;
  t_skip[2] = TOK_DEDENT;
  RUN (test_example_basic_factorial);
  RUN (test_example_basic_strings);
  RUN (test_example_extensions_funexp);
  RUN (test_example_extensions_boolthen);
  RUN (test_example_extensions_control);
  RUN (test_example_extensions_valmem);
  RUN (test_example_extensions_interpolateds);
  RUN (test_example_extensions_extkw);
  RUN (test_example_extensions_paramlists);
  RUN (test_interpolated_strings_are_raw);
  RUN (test_interpolated_strings_escapes);
  RUN (test_interpolated_strings_prefix_is_just_an_identifier);
  RUN (test_interpolated_strings_invalid);
  return t_summary ("scanner-ifj26-examples");
}
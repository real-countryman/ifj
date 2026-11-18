/**
 * @file tests/symtable/mutation_check.c
 * @brief Mutation check for the symtable tests (run with: make mutate).
 *
 * Copies src/symtable/symtable.c, applies ONE deliberate bug at a time, rebuilds
 * test_symtable.c against the mutant and runs it. If any test fails the mutant
 * is "KILLED" (the tests noticed the bug); if everything still passes it
 * "SURVIVED", which means a gap in the tests. A pattern that no longer matches
 * the current source exactly once is reported as SKIP.
 *
 * Usage: mutation_check <repo-root>        (the Makefile passes ../..)
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const char *name, *from, *to;
} mutant_t;

static const mutant_t MUTANTS[] = {
    {"leave_scope: allows leaving global scope",
     "if(stack_get_top(symtab_ptr->stack_ptr) == get_global_scope(symtab_ptr))",
     "if(0)"},
    {"find_symbol: scopes not restored after a hit",
     "restore_stack(temp_stack, symtab_ptr->stack_ptr);\n            return find_pair->value;",
     "stack_destroy(temp_stack);\n            return find_pair->value;"},
    {"insert_symbol: duplicate check removed",
     "if(htab_find(stack_get_top(symtab_ptr->stack_ptr), key) != NULL)\n    {\n        return NULL;\n    }\n\n    htab_pair_t",
     "htab_pair_t"},
    {"find_local: searches global instead of top",
     "htab_pair_t* find_pair = htab_find(stack_get_top(symtab_ptr->stack_ptr), key);\n\n    if(find_pair == NULL)\n    {\n        return NULL;\n    }\n\n    return find_pair->value;",
     "htab_pair_t* find_pair = htab_find(get_global_scope(symtab_ptr), key);\n\n    if(find_pair == NULL)\n    {\n        return NULL;\n    }\n\n    return find_pair->value;"},
    {"store: Double->Int allowed instead of Int->Double",
     "!((varval_buffer->type == VAL_DOUBLE) && expr_type == VAL_INT)",
     "!((varval_buffer->type == VAL_INT) && expr_type == VAL_DOUBLE)"},
    {"keyword_to_type: Int/Double swapped",
     "case KEYWORD_INT:\n        return VAL_INT;",
     "case KEYWORD_INT:\n        return VAL_DOUBLE;"},
    {"builtin subStr: 2nd param String",
     "val_type_t substr_types[] = {VAL_STRING, VAL_INT, VAL_INT};",
     "val_type_t substr_types[] = {VAL_STRING, VAL_STRING, VAL_INT};"},
    {"find_function: kind check removed",
     "if(found_pair == NULL || (*(sym_data_t*)found_pair->value).kind != SYM_FUNC)",
     "if(found_pair == NULL)"},
    {"add_identifier_buffer: old identifier leaked",
     "if(buff->identifier != NULL)\n    {\n        free(buff->identifier);\n    }\n",
     ""},
    {"store: has_type not reset",
     "varval_buffer->has_type = false;\n",
     ""},
    {"destroy_symtable: scope stack not freed",
     "stack_destroy(symtab_ptr->stack_ptr);\n\n    free(symtab_ptr);",
     "free(symtab_ptr);"},
    {"get_unique_id: counter does not advance",
     "return unique_id++;",
     "return unique_id;"},
    {"builtin ord: returns String",
     "insert_builtin_function(symtable, \"ord\", 2, ord_names, ord_types, VAL_INT);",
     "insert_builtin_function(symtable, \"ord\", 2, ord_names, ord_types, VAL_STRING);"},
    {"enter_scope: scope not pushed",
     "stack_push(symtab_ptr->stack_ptr, new_scope_ptr);\n    return symtab_ptr;",
     "return symtab_ptr;"},
    {"insert_symbol: always into global scope",
     "htab_insert(stack_get_top(symtab_ptr->stack_ptr),inserted_pair",
     "htab_insert(get_global_scope(symtab_ptr),inserted_pair"},
    {"builtin print: param type String instead of Any",
     "val_type_t print_types[] = {VAL_ANY};",
     "val_type_t print_types[] = {VAL_STRING};"},
    {"store: inferred type taken from stale buffer type",
     "inserted_symbol.details.var.type = expr_type;\n    }\n    else",
     "inserted_symbol.details.var.type = varval_buffer->type;\n    }\n    else"},
    {"store: is_modifiable ignored (always false)",
     ".details.var.is_modifiable = varval_buffer->is_modifiable,",
     ".details.var.is_modifiable = false,"},
    {"leave_scope: scope table not destroyed",
     "htab_destroy(stack_get_top(symtab_ptr->stack_ptr));\n    stack_pop(symtab_ptr->stack_ptr);\n    return symtab_ptr;",
     "stack_pop(symtab_ptr->stack_ptr);\n    return symtab_ptr;"},
    {"keyword_to_type: unknown token -> no error",
     "default:\n        exit(SYNTAX_ERR);",
     "default:\n        return VAL_UNKNOWN;"},
    {"find_function: searches top scope not global",
     "htab_find(get_global_scope(symtab), function_name)",
     "htab_find(stack_get_top(symtab->stack_ptr), function_name)"},
    {"store: unique_id constant",
     ".details.var.unique_id = get_unique_id()}",
     ".details.var.unique_id = 0}"},
    {"builtin: is_builtin false",
     ".details.func.is_builtin = true",
     ".details.func.is_builtin = false"},
    {"find_symbol: innermost scope skipped",
     "while(stack_get_top(symtab_ptr->stack_ptr) != NULL)\n    {\n        htab_pair_t* find_pair",
     "stack_push(temp_stack, stack_get_top(symtab_ptr->stack_ptr)); stack_pop(symtab_ptr->stack_ptr);\n    while(stack_get_top(symtab_ptr->stack_ptr) != NULL)\n    {\n        htab_pair_t* find_pair"},
    {"add_identifier_buffer: stores caller's pointer (no copy)",
     "buff->identifier = safe_strdup(identifier);",
     "buff->identifier = (char*)identifier;"},
    {"builtin toInt: param Int instead of Double",
     "val_type_t toint_types[] = {VAL_DOUBLE};",
     "val_type_t toint_types[] = {VAL_INT};"},
    {"insert_symbol: returns NULL on success",
     "        return NULL;\n    }\n    return symtab_ptr;\n}\n\nsym_data_t* find_local",
     "        return NULL;\n    }\n    return NULL;\n}\n\nsym_data_t* find_local"},
};

static char *read_file(const char *path, size_t *len) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    perror(path);
    exit(2);
  }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *buf = malloc((size_t)n + 1);
  if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
    perror("read");
    exit(2);
  }
  buf[n] = 0;
  fclose(f);
  if (len)
    *len = (size_t)n;
  return buf;
}

static int count_occurrences(const char *hay, const char *needle) {
  int n = 0;
  size_t l = strlen(needle);
  for (const char *p = hay; (p = strstr(p, needle)); p += l)
    n++;
  return n;
}

/* Returns a malloc'ed copy of src with the single occurrence of from -> to. */
static char *apply(const char *src, const char *from, const char *to) {
  const char *at = strstr(src, from);
  size_t pre = (size_t)(at - src), lf = strlen(from), lt = strlen(to);
  char *out = malloc(strlen(src) - lf + lt + 1);
  memcpy(out, src, pre);
  memcpy(out + pre, to, lt);
  strcpy(out + pre + lt, at + lf);
  return out;
}

static void write_file(const char *path, const char *data) {
  FILE *f = fopen(path, "wb");
  if (!f) {
    perror(path);
    exit(2);
  }
  fputs(data, f);
  fclose(f);
}

int main(int argc, char **argv) {
  const char *root = argc > 1 ? argv[1] : "../..";
  char tmpl[] = "/tmp/symmut.XXXXXX";
  char *dir = mkdtemp(tmpl);
  if (!dir) {
    perror("mkdtemp");
    return 2;
  }

  char path[512];
  snprintf(path, sizeof path, "%s/src/symtable/symtable.c", root);
  char *orig = read_file(path, NULL);

  char mut_c[600], bin[600], cmd[4096], line[512];
  snprintf(mut_c, sizeof mut_c, "%s/mut.c", dir);
  snprintf(bin, sizeof bin, "%s/t", dir);

  int total = (int)(sizeof MUTANTS / sizeof *MUTANTS), killed = 0, skipped = 0;
  for (int i = 0; i < total; i++) {
    const mutant_t *m = &MUTANTS[i];
    int occ = count_occurrences(orig, m->from);
    if (occ != 1) {
      printf("%2d. SKIP (pattern found %d times): %s\n", i + 1, occ, m->name);
      skipped++;
      continue;
    }
    char *mutated = apply(orig, m->from, m->to);
    write_file(mut_c, mutated);
    free(mutated);

    snprintf(cmd, sizeof cmd,
             "gcc -std=gnu11 -g -O0 -w -I%s/tests/symtable -I%s/src "
             "-I%s/src/hashtable/include -I%s/src/symtable "
             "%s/tests/symtable/test_symtable.c %s "
             "%s/src/hashtable/src/htab.c %s/src/hashtable/src/htab_utils.c "
             "%s/src/stack/src/stack.c "
             "%s/src/global_utils/allocator/allocator.c -o %s "
             "-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,"
             "--wrap=strdup 2>&1",
             root, root, root, root, root, mut_c, root, root, root, root, bin);
    FILE *p = popen(cmd, "r");
    char errbuf[301] = "";
    size_t got = p ? fread(errbuf, 1, 300, p) : 0;
    errbuf[got] = 0;
    int cc = p ? pclose(p) : -1;
    if (cc != 0) {
      printf("%2d. COMPILE-ERR: %s\n%s\n", i + 1, m->name, errbuf);
      skipped++;
      continue;
    }

    snprintf(cmd, sizeof cmd, "timeout 300 %s 2>&1", bin);
    p = popen(cmd, "r");
    int failed = -1, passed = 0;
    while (p && fgets(line, sizeof line, p)) {
      int a, b;
      char *s = strstr(line, " passed, ");
      if (s && strncmp(line, "== ", 3) == 0) {
        /* "... : 231 passed, 0 failed; findings: ..." */
        char *q = s;
        while (q > line && q[-1] != ' ')
          q--;
        if (sscanf(q, "%d passed, %d failed", &a, &b) == 2) {
          passed = a;
          failed = b;
        }
      }
    }
    if (p)
      pclose(p);
    (void)passed;
    /* no summary line (timeout / crash of the runner) also counts as detected */
    int detected = failed != 0;
    if (detected)
      killed++;
    printf("%2d. %s (%3d failing) %s\n", i + 1, detected ? "KILLED  " : "SURVIVED",
           failed < 0 ? -1 : failed, m->name);
    fflush(stdout);
  }
  printf("\nmutation score: %d/%d%s\n", killed, total - skipped,
         skipped ? "  (some mutants skipped, see above)" : "");
  free(orig);
  return (killed == total - skipped) ? 0 : 1;
}

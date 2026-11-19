/**
 * @file tests/codegen/ic26_vm.c
 * @brief Small IFJcode26 interpreter, the test oracle for the codegen tests.
 *
 * Follows section 7 of Specifikace_IFJ26_a_IFJcode26.pdf:
 *  - header line .IFJcode26, one instruction per line, '#' comments,
 *    opcodes case-insensitive, operands case-sensitive
 *  - frames GF / LF / TF, data stack, call stack
 *  - constants int@ bool@ float@ (%a or decimal) string@ (\ddd escapes) nil@nil
 *  - return codes: 51 parse, 52 labels / redefinition, 53 operand types,
 *    54 missing variable, 55 missing frame, 56 missing value,
 *    57 bad operand value, 58 string / array index
 *  - WRITE: int %lld, float %a, bool true/false, nil "nil"
 *  - FLOAT2STR %.2f, INT2STR %lld
 *  - READ reads one line, int / float must fill the whole line,
 *    string keeps the '\n', nil on bad input or EOF
 *
 * Arrays are supported but never freed before the end of the run.
 */

#define _POSIX_C_SOURCE 200809L

#include "ic26_vm.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------------ */
/* values                                                              */
/* ------------------------------------------------------------------ */

typedef enum { T_UNDEF, T_NIL, T_INT, T_BOOL, T_FLOAT, T_STRING, T_ARRAY } vtype_t;

typedef struct array array_t;

typedef struct {
  vtype_t t;
  long long i;
  double f;
  bool b;
  char *s;    // T_STRING, '\0' terminated, may contain '\0' (see len)
  size_t len; // T_STRING
  array_t *a; // T_ARRAY, reference
} value_t;

struct array {
  size_t n;
  value_t *items;
  array_t *next_alloc; // list of all arrays, freed at the end
};

static const char *type_name(vtype_t t) {
  switch (t) {
  case T_NIL: return "nil";
  case T_INT: return "int";
  case T_BOOL: return "bool";
  case T_FLOAT: return "float";
  case T_STRING: return "string";
  case T_ARRAY: return "array";
  default: return "";
  }
}

static void *xmalloc(size_t n) {
  void *p = malloc(n ? n : 1);
  if (p == NULL) {
    fprintf(stderr, "ic26_vm: out of memory\n");
    abort();
  }
  return p;
}

static value_t v_string(const char *s, size_t len) {
  value_t v = {.t = T_STRING};
  v.s = xmalloc(len + 1);
  memcpy(v.s, s, len);
  v.s[len] = '\0';
  v.len = len;
  return v;
}

static value_t v_int(long long i) { return (value_t){.t = T_INT, .i = i}; }
static value_t v_float(double f) { return (value_t){.t = T_FLOAT, .f = f}; }
static value_t v_bool(bool b) { return (value_t){.t = T_BOOL, .b = b}; }

static value_t v_copy(const value_t *v) {
  if (v->t == T_STRING) {
    return v_string(v->s, v->len);
  }
  return *v;
}

static void v_free(value_t *v) {
  if (v->t == T_STRING) {
    free(v->s);
  }
  *v = (value_t){.t = T_UNDEF};
}

/* ------------------------------------------------------------------ */
/* instructions                                                        */
/* ------------------------------------------------------------------ */

// Same order as OPS[]
typedef enum {
  I_MOVE, I_CREATEFRAME, I_PUSHFRAME, I_POPFRAME, I_DEFVAR, I_CALL, I_RETURN,
  I_PUSHS, I_POPS, I_CLEARS,
  I_ADD, I_SUB, I_MUL, I_DIV, I_IDIV,
  I_ADDS, I_SUBS, I_MULS, I_DIVS, I_IDIVS,
  I_LT, I_GT, I_EQ, I_LTS, I_GTS, I_EQS,
  I_AND, I_OR, I_NOT, I_ANDS, I_ORS, I_NOTS,
  I_INT2FLOAT, I_FLOAT2INT, I_INT2CHAR, I_STRI2INT, I_FLOAT2STR, I_INT2STR,
  I_INT2FLOATS, I_FLOAT2INTS, I_INT2CHARS, I_STRI2INTS, I_FLOAT2STRS, I_INT2STRS,
  I_READ, I_WRITE,
  I_CONCAT, I_STRLEN, I_GETCHAR, I_SETCHAR,
  I_NEWARRAY, I_ARRAYGET, I_ARRAYSET,
  I_TYPE, I_ISINT, I_TYPES, I_ISINTS,
  I_LABEL, I_JUMP, I_JUMPIFEQ, I_JUMPIFNEQ, I_JUMPIFEQS, I_JUMPIFNEQS,
  I_EXIT, I_BREAK, I_DPRINT,
  I_COUNT
} opcode_t;

// Operand kinds: v = variable, s = symbol, l = label, t = type
static const struct {
  const char *name;
  const char *sig;
} OPS[I_COUNT] = {
    {"MOVE", "vs"},       {"CREATEFRAME", ""},  {"PUSHFRAME", ""},
    {"POPFRAME", ""},     {"DEFVAR", "v"},      {"CALL", "l"},
    {"RETURN", ""},       {"PUSHS", "s"},       {"POPS", "v"},
    {"CLEARS", ""},       {"ADD", "vss"},       {"SUB", "vss"},
    {"MUL", "vss"},       {"DIV", "vss"},       {"IDIV", "vss"},
    {"ADDS", ""},         {"SUBS", ""},         {"MULS", ""},
    {"DIVS", ""},         {"IDIVS", ""},        {"LT", "vss"},
    {"GT", "vss"},        {"EQ", "vss"},        {"LTS", ""},
    {"GTS", ""},          {"EQS", ""},          {"AND", "vss"},
    {"OR", "vss"},        {"NOT", "vs"},        {"ANDS", ""},
    {"ORS", ""},          {"NOTS", ""},         {"INT2FLOAT", "vs"},
    {"FLOAT2INT", "vs"},  {"INT2CHAR", "vs"},   {"STRI2INT", "vss"},
    {"FLOAT2STR", "vs"},  {"INT2STR", "vs"},    {"INT2FLOATS", ""},
    {"FLOAT2INTS", ""},   {"INT2CHARS", ""},    {"STRI2INTS", ""},
    {"FLOAT2STRS", ""},   {"INT2STRS", ""},     {"READ", "vt"},
    {"WRITE", "s"},       {"CONCAT", "vss"},    {"STRLEN", "vs"},
    {"GETCHAR", "vss"},   {"SETCHAR", "vss"},   {"NEWARRAY", "vs"},
    {"ARRAYGET", "vvs"},  {"ARRAYSET", "vss"},  {"TYPE", "vs"},
    {"ISINT", "vs"},      {"TYPES", ""},        {"ISINTS", ""},
    {"LABEL", "l"},       {"JUMP", "l"},        {"JUMPIFEQ", "lss"},
    {"JUMPIFNEQ", "lss"}, {"JUMPIFEQS", "l"},   {"JUMPIFNEQS", "l"},
    {"EXIT", "s"},        {"BREAK", ""},        {"DPRINT", "s"},
};

typedef enum { A_VAR, A_CONST, A_LABEL, A_TYPE } akind_t;

typedef struct {
  akind_t k;
  char frame;    // A_VAR: 'G', 'L', 'T'
  char *name;    // A_VAR, A_LABEL
  value_t c;     // A_CONST
  vtype_t type;  // A_TYPE
  long target;   // A_LABEL: index of the LABEL instruction, -1 = unknown
} arg_t;

typedef struct {
  opcode_t op;
  int line;
  char *text; // the source line, for error messages
  int n;
  arg_t a[3];
} instr_t;

/* ------------------------------------------------------------------ */
/* machine                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
  char *name;
  value_t v;
} slot_t;

typedef struct {
  slot_t *s;
  size_t n, cap;
} frame_t;

typedef struct {
  char *name;
  size_t pc;
} label_t;

typedef struct {
  instr_t *code;
  size_t ncode, capcode;
  label_t *labels;
  size_t nlabels, caplabels;

  frame_t gf;
  frame_t *tf; // NULL = undefined
  frame_t **lf;
  size_t nlf, caplf;

  value_t *stack;
  size_t nstack, capstack;
  size_t *calls;
  size_t ncalls, capcalls;

  const char *in;
  size_t in_pos, in_len;
  char *out;
  size_t out_len, out_cap;

  array_t *arrays;

  int err;
  char msg[400];
} vm_t;

#define GROW(ptr, n, cap)                                                      \
  do {                                                                         \
    if ((n) >= (cap)) {                                                        \
      (cap) = (cap) ? 2 * (cap) : 16;                                          \
      void *grown_ = realloc((ptr), (cap) * sizeof(*(ptr)));                   \
      if (grown_ == NULL) {                                                    \
        fprintf(stderr, "ic26_vm: out of memory\n");                           \
        abort();                                                               \
      }                                                                        \
      (ptr) = grown_;                                                          \
    }                                                                          \
  } while (0)

// Records the first error, returns its code
static int fail(vm_t *vm, int code, const char *fmt, ...) {
  if (vm->err == 0) {
    vm->err = code;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(vm->msg, sizeof(vm->msg), fmt, ap);
    va_end(ap);
  }
  return code;
}

static void out_put(vm_t *vm, const char *s, size_t len) {
  while (vm->out_len + len + 1 > vm->out_cap) {
    vm->out_cap = vm->out_cap ? 2 * vm->out_cap : 256;
    char *grown = realloc(vm->out, vm->out_cap);
    if (grown == NULL) {
      abort();
    }
    vm->out = grown;
  }
  memcpy(vm->out + vm->out_len, s, len);
  vm->out_len += len;
  vm->out[vm->out_len] = '\0';
}

static void frame_free(frame_t *f) {
  for (size_t i = 0; i < f->n; i++) {
    free(f->s[i].name);
    v_free(&f->s[i].v);
  }
  free(f->s);
  f->s = NULL;
  f->n = f->cap = 0;
}

/* ------------------------------------------------------------------ */
/* loading                                                             */
/* ------------------------------------------------------------------ */

static bool is_special(char c) { return c != '\0' && strchr("_-$&%*!?", c) != NULL; }

static bool valid_name(const char *s) {
  if (*s == '\0' || !(isalpha((unsigned char)*s) || is_special(*s))) {
    return false;
  }
  for (s++; *s != '\0'; s++) {
    if (!(isalnum((unsigned char)*s) || is_special(*s))) {
      return false;
    }
  }
  return true;
}

static bool is_var_token(const char *tok) {
  return strlen(tok) >= 3 && tok[2] == '@' &&
         (strncmp(tok, "GF", 2) == 0 || strncmp(tok, "LF", 2) == 0 ||
          strncmp(tok, "TF", 2) == 0);
}

static bool parse_var(const char *tok, arg_t *a) {
  if (!is_var_token(tok) || !valid_name(tok + 3)) {
    return false;
  }
  a->k = A_VAR;
  a->frame = tok[0];
  a->name = strdup(tok + 3);
  return true;
}

static bool decode_string(const char *p, value_t *v) {
  size_t n = strlen(p);
  char *buf = xmalloc(n + 1);
  size_t k = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c == '\\') {
      if (!isdigit((unsigned char)p[i + 1]) || !isdigit((unsigned char)p[i + 2]) ||
          !isdigit((unsigned char)p[i + 3])) {
        free(buf);
        return false;
      }
      int code = (p[i + 1] - '0') * 100 + (p[i + 2] - '0') * 10 + (p[i + 3] - '0');
      if (code > 255) {
        free(buf);
        return false;
      }
      buf[k++] = (char)code;
      i += 3;
    } else if (c <= 32 || c == '#') {
      free(buf);
      return false;
    } else {
      buf[k++] = (char)c;
    }
  }
  *v = v_string(buf, k);
  free(buf);
  return true;
}

static bool parse_const(const char *tok, arg_t *a) {
  const char *at = strchr(tok, '@');
  if (at == NULL) {
    return false;
  }
  size_t tlen = (size_t)(at - tok);
  const char *val = at + 1;
  a->k = A_CONST;
  if (tlen == 3 && strncmp(tok, "int", 3) == 0) {
    if (*val == '\0') {
      return false;
    }
    char *end;
    errno = 0;
    long long i = strtoll(val, &end, 10);
    if (*end != '\0' || errno == ERANGE) {
      return false;
    }
    a->c = v_int(i);
    return true;
  }
  if (tlen == 5 && strncmp(tok, "float", 5) == 0) {
    if (*val == '\0') {
      return false;
    }
    char *end;
    double f = strtod(val, &end);
    if (*end != '\0') {
      return false;
    }
    a->c = v_float(f);
    return true;
  }
  if (tlen == 4 && strncmp(tok, "bool", 4) == 0) {
    if (strcmp(val, "true") == 0 || strcmp(val, "false") == 0) {
      a->c = v_bool(val[0] == 't');
      return true;
    }
    return false;
  }
  if (tlen == 3 && strncmp(tok, "nil", 3) == 0) {
    a->c = (value_t){.t = T_NIL};
    return strcmp(val, "nil") == 0;
  }
  if (tlen == 6 && strncmp(tok, "string", 6) == 0) {
    return decode_string(val, &a->c);
  }
  return false;
}

static bool parse_symb(const char *tok, arg_t *a) {
  return is_var_token(tok) ? parse_var(tok, a) : parse_const(tok, a);
}

// label literal, or (jumps only) a string constant / variable
static bool parse_label(const char *tok, arg_t *a, bool literal_only) {
  if (valid_name(tok) && strchr(tok, '@') == NULL) {
    a->k = A_LABEL;
    a->name = strdup(tok);
    a->target = -1;
    return true;
  }
  return !literal_only && parse_symb(tok, a);
}

static bool parse_type(const char *tok, arg_t *a) {
  a->k = A_TYPE;
  if (strcmp(tok, "int") == 0) {
    a->type = T_INT;
  } else if (strcmp(tok, "float") == 0) {
    a->type = T_FLOAT;
  } else if (strcmp(tok, "string") == 0) {
    a->type = T_STRING;
  } else if (strcmp(tok, "bool") == 0) {
    a->type = T_BOOL;
  } else {
    return false;
  }
  return true;
}

static long find_label(vm_t *vm, const char *name) {
  for (size_t i = 0; i < vm->nlabels; i++) {
    if (strcmp(vm->labels[i].name, name) == 0) {
      return (long)vm->labels[i].pc;
    }
  }
  return -1;
}

static int load(vm_t *vm, const char *code, int *err_line) {
  bool header = false;
  int lineno = 0;
  const char *p = code;
  while (*p != '\0') {
    const char *nl = strchr(p, '\n');
    size_t len = nl ? (size_t)(nl - p) : strlen(p);
    char *line = strndup(p, len);
    char *text = strndup(p, len);
    p = nl ? nl + 1 : p + len;
    lineno++;

    char *hash = strchr(line, '#');
    if (hash != NULL) {
      *hash = '\0';
    }
    char *toks[8];
    int nt = 0;
    char *save = NULL;
    for (char *t = strtok_r(line, " \t\r\v\f", &save); t != NULL;
         t = strtok_r(NULL, " \t\r\v\f", &save)) {
      if (nt < 8) {
        toks[nt] = t;
      }
      nt++;
    }
    if (nt == 0) {
      free(line);
      free(text);
      continue;
    }
    if (!header) {
      if (nt == 1 && strcasecmp(toks[0], ".IFJcode26") == 0) {
        header = true;
        free(line);
        free(text);
        continue;
      }
      *err_line = lineno;
      free(line);
      free(text);
      return fail(vm, 51, "missing header .IFJcode26 before the first instruction");
    }

    int op = -1;
    for (int i = 0; i < I_COUNT; i++) {
      if (strcasecmp(toks[0], OPS[i].name) == 0) {
        op = i;
        break;
      }
    }
    if (op < 0) {
      *err_line = lineno;
      fail(vm, 51, "unknown instruction '%s'", toks[0]);
      free(line);
      free(text);
      return vm->err;
    }
    const char *sig = OPS[op].sig;
    if (nt - 1 != (int)strlen(sig)) {
      *err_line = lineno;
      fail(vm, 51, "%s expects %zu operand(s), got %d", OPS[op].name, strlen(sig), nt - 1);
      free(line);
      free(text);
      return vm->err;
    }

    instr_t in = {.op = (opcode_t)op, .line = lineno, .text = text, .n = nt - 1};
    for (int i = 0; i < in.n; i++) {
      bool ok = false;
      switch (sig[i]) {
      case 'v': ok = parse_var(toks[i + 1], &in.a[i]); break;
      case 's': ok = parse_symb(toks[i + 1], &in.a[i]); break;
      case 'l': ok = parse_label(toks[i + 1], &in.a[i], op == I_LABEL || op == I_CALL); break;
      case 't': ok = parse_type(toks[i + 1], &in.a[i]); break;
      }
      if (!ok) {
        *err_line = lineno;
        fail(vm, 51, "bad operand %d '%s' of %s", i + 1, toks[i + 1], OPS[op].name);
        GROW(vm->code, vm->ncode, vm->capcode);
        vm->code[vm->ncode++] = in; // freed with the rest
        free(line);
        return vm->err;
      }
    }

    if (op == I_LABEL) {
      if (find_label(vm, in.a[0].name) >= 0) {
        *err_line = lineno;
        fail(vm, 52, "label '%s' is defined more than once", in.a[0].name);
      }
      GROW(vm->labels, vm->nlabels, vm->caplabels);
      vm->labels[vm->nlabels++] = (label_t){.name = in.a[0].name, .pc = vm->ncode};
    }
    GROW(vm->code, vm->ncode, vm->capcode);
    vm->code[vm->ncode++] = in;
    free(line);
    if (vm->err) {
      return vm->err;
    }
  }
  if (!header) {
    return fail(vm, 51, "missing header .IFJcode26 (empty program)");
  }
  // literal jump targets; unknown ones fail when executed
  for (size_t i = 0; i < vm->ncode; i++) {
    for (int j = 0; j < vm->code[i].n; j++) {
      arg_t *a = &vm->code[i].a[j];
      if (a->k == A_LABEL) {
        a->target = find_label(vm, a->name);
      }
    }
  }
  return 0;
}

/* ------------------------------------------------------------------ */
/* operands                                                            */
/* ------------------------------------------------------------------ */

static frame_t *frame_of(vm_t *vm, char f) {
  if (f == 'G') {
    return &vm->gf;
  }
  if (f == 'L') {
    return vm->nlf ? vm->lf[vm->nlf - 1] : NULL;
  }
  return vm->tf;
}

static int lookup(vm_t *vm, const arg_t *a, value_t **out) {
  frame_t *fr = frame_of(vm, a->frame);
  if (fr == NULL) {
    return fail(vm, 55, "frame %cF does not exist (accessing %cF@%s)", a->frame,
                a->frame, a->name);
  }
  for (size_t i = 0; i < fr->n; i++) {
    if (strcmp(fr->s[i].name, a->name) == 0) {
      *out = &fr->s[i].v;
      return 0;
    }
  }
  return fail(vm, 54, "variable %cF@%s does not exist (missing DEFVAR?)", a->frame, a->name);
}

static int read_symb(vm_t *vm, const arg_t *a, const value_t **out) {
  if (a->k == A_CONST) {
    *out = &a->c;
    return 0;
  }
  value_t *v;
  int rc = lookup(vm, a, &v);
  if (rc) {
    return rc;
  }
  if (v->t == T_UNDEF) {
    return fail(vm, 56, "variable %cF@%s is read before a value was assigned",
                a->frame, a->name);
  }
  *out = v;
  return 0;
}

// takes ownership of val
static int write_var(vm_t *vm, const arg_t *a, value_t val) {
  value_t *v;
  int rc = lookup(vm, a, &v);
  if (rc) {
    v_free(&val);
    return rc;
  }
  v_free(v);
  *v = val;
  return 0;
}

static void push(vm_t *vm, value_t v) {
  GROW(vm->stack, vm->nstack, vm->capstack);
  vm->stack[vm->nstack++] = v;
}

static int pop(vm_t *vm, value_t *out) {
  if (vm->nstack == 0) {
    return fail(vm, 56, "pop from an empty data stack");
  }
  *out = vm->stack[--vm->nstack];
  return 0;
}

/* ------------------------------------------------------------------ */
/* operations                                                          */
/* ------------------------------------------------------------------ */

static int type_err(vm_t *vm, const char *op, const value_t *a, const value_t *b) {
  if (b != NULL) {
    return fail(vm, 53, "%s: wrong operand types %s, %s", op, type_name(a->t), type_name(b->t));
  }
  return fail(vm, 53, "%s: wrong operand type %s", op, type_name(a->t));
}

static int str_cmp(const value_t *a, const value_t *b) {
  size_t n = a->len < b->len ? a->len : b->len;
  int c = memcmp(a->s, b->s, n);
  if (c != 0) {
    return c;
  }
  return (a->len > b->len) - (a->len < b->len);
}

static bool values_equal(const value_t *a, const value_t *b) {
  if (a->t != b->t) {
    return false; // nil vs. other
  }
  switch (a->t) {
  case T_NIL: return true;
  case T_INT: return a->i == b->i;
  case T_BOOL: return a->b == b->b;
  case T_FLOAT: return a->f == b->f;
  case T_STRING: return a->len == b->len && memcmp(a->s, b->s, a->len) == 0;
  case T_ARRAY: return a->a == b->a;
  default: return false;
  }
}

static bool eq_comparable(const value_t *a, const value_t *b) {
  return a->t == b->t || a->t == T_NIL || b->t == T_NIL;
}

/**
 * Base operation of a three-address instruction or of its stack version.
 * b is NULL for one-operand operations. The result is stored to *res.
 */
static int compute(vm_t *vm, opcode_t op, const value_t *a, const value_t *b, value_t *res) {
  const char *name = OPS[op].name;
  switch (op) {
  case I_ADD:
  case I_SUB:
  case I_MUL:
    if (a->t == T_INT && b->t == T_INT) {
      unsigned long long x = (unsigned long long)a->i, y = (unsigned long long)b->i;
      unsigned long long r = op == I_ADD ? x + y : op == I_SUB ? x - y : x * y;
      *res = v_int((long long)r);
      return 0;
    }
    if (a->t == T_FLOAT && b->t == T_FLOAT) {
      *res = v_float(op == I_ADD ? a->f + b->f : op == I_SUB ? a->f - b->f : a->f * b->f);
      return 0;
    }
    return type_err(vm, name, a, b);
  case I_DIV:
    if (a->t != T_FLOAT || b->t != T_FLOAT) {
      return type_err(vm, name, a, b);
    }
    if (b->f == 0.0) {
      return fail(vm, 57, "DIV: division by zero");
    }
    *res = v_float(a->f / b->f);
    return 0;
  case I_IDIV:
    if (a->t != T_INT || b->t != T_INT) {
      return type_err(vm, name, a, b);
    }
    if (b->i == 0) {
      return fail(vm, 57, "IDIV: division by zero");
    }
    *res = v_int(a->i / b->i); // C truncates toward zero, like IDIV
    return 0;
  case I_LT:
  case I_GT: {
    if (a->t != b->t || a->t == T_NIL || a->t == T_ARRAY) {
      return type_err(vm, name, a, b);
    }
    int c;
    switch (a->t) {
    case T_INT: c = (a->i > b->i) - (a->i < b->i); break;
    case T_FLOAT: c = (a->f > b->f) - (a->f < b->f); break;
    case T_BOOL: c = (int)a->b - (int)b->b; break;
    default: c = str_cmp(a, b); break;
    }
    *res = v_bool(op == I_LT ? c < 0 : c > 0);
    return 0;
  }
  case I_EQ:
    if (!eq_comparable(a, b)) {
      return type_err(vm, name, a, b);
    }
    *res = v_bool(values_equal(a, b));
    return 0;
  case I_AND:
  case I_OR:
    if (a->t != T_BOOL || b->t != T_BOOL) {
      return type_err(vm, name, a, b);
    }
    *res = v_bool(op == I_AND ? (a->b && b->b) : (a->b || b->b));
    return 0;
  case I_NOT:
    if (a->t != T_BOOL) {
      return type_err(vm, name, a, NULL);
    }
    *res = v_bool(!a->b);
    return 0;
  case I_INT2FLOAT:
    if (a->t != T_INT) {
      return type_err(vm, name, a, NULL);
    }
    *res = v_float((double)a->i);
    return 0;
  case I_FLOAT2INT:
    if (a->t != T_FLOAT) {
      return type_err(vm, name, a, NULL);
    }
    *res = v_int((long long)a->f);
    return 0;
  case I_INT2CHAR: {
    if (a->t != T_INT) {
      return type_err(vm, name, a, NULL);
    }
    if (a->i < 0 || a->i > 127) {
      return fail(vm, 58, "INT2CHAR: %lld is not in <0, 127>", a->i);
    }
    char c = (char)a->i;
    *res = v_string(&c, 1);
    return 0;
  }
  case I_STRI2INT:
  case I_GETCHAR:
    if (a->t != T_STRING || b->t != T_INT) {
      return type_err(vm, name, a, b);
    }
    if (b->i < 0 || (size_t)b->i >= a->len) {
      return fail(vm, 58, "%s: index %lld outside of a string of length %zu", name, b->i, a->len);
    }
    if (op == I_STRI2INT) {
      *res = v_int((unsigned char)a->s[b->i]);
    } else {
      *res = v_string(a->s + b->i, 1);
    }
    return 0;
  case I_FLOAT2STR: {
    if (a->t != T_FLOAT) {
      return type_err(vm, name, a, NULL);
    }
    char buf[512];
    int n = snprintf(buf, sizeof(buf), "%.2f", a->f);
    *res = v_string(buf, (size_t)n < sizeof(buf) ? (size_t)n : sizeof(buf) - 1);
    return 0;
  }
  case I_INT2STR: {
    if (a->t != T_INT) {
      return type_err(vm, name, a, NULL);
    }
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%lld", a->i);
    *res = v_string(buf, (size_t)n);
    return 0;
  }
  case I_CONCAT:
    if (a->t != T_STRING || b->t != T_STRING) {
      return type_err(vm, name, a, b);
    }
    *res = (value_t){.t = T_STRING, .len = a->len + b->len};
    res->s = xmalloc(res->len + 1);
    memcpy(res->s, a->s, a->len);
    memcpy(res->s + a->len, b->s, b->len);
    res->s[res->len] = '\0';
    return 0;
  case I_STRLEN:
    if (a->t != T_STRING) {
      return type_err(vm, name, a, NULL);
    }
    *res = v_int((long long)a->len);
    return 0;
  case I_TYPE: {
    const char *t = type_name(a->t); // "" for an uninitialised variable
    *res = v_string(t, strlen(t));
    return 0;
  }
  case I_ISINT:
    if (a->t == T_INT) {
      *res = v_bool(true);
    } else if (a->t == T_FLOAT) {
      *res = v_bool(isfinite(a->f) && floor(a->f) == a->f);
    } else {
      return type_err(vm, name, a, NULL);
    }
    return 0;
  default:
    return fail(vm, 60, "internal: compute(%s)", name);
  }
}

// Stack instruction -> base operation and number of operands
static bool stack_variant(opcode_t op, opcode_t *base, int *arity) {
  static const struct {
    opcode_t s, b;
    int n;
  } map[] = {
      {I_ADDS, I_ADD, 2},          {I_SUBS, I_SUB, 2},           {I_MULS, I_MUL, 2},
      {I_DIVS, I_DIV, 2},          {I_IDIVS, I_IDIV, 2},         {I_LTS, I_LT, 2},
      {I_GTS, I_GT, 2},            {I_EQS, I_EQ, 2},             {I_ANDS, I_AND, 2},
      {I_ORS, I_OR, 2},            {I_NOTS, I_NOT, 1},           {I_INT2FLOATS, I_INT2FLOAT, 1},
      {I_FLOAT2INTS, I_FLOAT2INT, 1}, {I_INT2CHARS, I_INT2CHAR, 1}, {I_STRI2INTS, I_STRI2INT, 2},
      {I_FLOAT2STRS, I_FLOAT2STR, 1}, {I_INT2STRS, I_INT2STR, 1}, {I_TYPES, I_TYPE, 1},
      {I_ISINTS, I_ISINT, 1},
  };
  for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
    if (map[i].s == op) {
      *base = map[i].b;
      *arity = map[i].n;
      return true;
    }
  }
  return false;
}

static bool is_three_address(opcode_t op) {
  switch (op) {
  case I_ADD: case I_SUB: case I_MUL: case I_DIV: case I_IDIV:
  case I_LT: case I_GT: case I_EQ: case I_AND: case I_OR: case I_NOT:
  case I_INT2FLOAT: case I_FLOAT2INT: case I_INT2CHAR: case I_STRI2INT:
  case I_FLOAT2STR: case I_INT2STR: case I_CONCAT: case I_STRLEN:
  case I_GETCHAR: case I_ISINT:
    return true;
  default:
    return false;
  }
}

static int jump_target(vm_t *vm, const arg_t *a, size_t *pc) {
  long t;
  const char *name;
  if (a->k == A_LABEL) {
    t = a->target;
    name = a->name;
  } else {
    const value_t *v;
    int rc = read_symb(vm, a, &v);
    if (rc) {
      return rc;
    }
    if (v->t != T_STRING) {
      return fail(vm, 53, "jump target must be a string, got %s", type_name(v->t));
    }
    t = find_label(vm, v->s);
    name = v->s;
  }
  if (t < 0) {
    return fail(vm, 52, "jump to undefined label '%s'", name);
  }
  *pc = (size_t)t;
  return 0;
}

// One line of input without the final '\n' check; false on EOF
static bool next_line(vm_t *vm, const char **line, size_t *len) {
  if (vm->in_pos >= vm->in_len) {
    return false;
  }
  const char *start = vm->in + vm->in_pos;
  const char *nl = memchr(start, '\n', vm->in_len - vm->in_pos);
  size_t n = nl ? (size_t)(nl - start) + 1 : vm->in_len - vm->in_pos;
  vm->in_pos += n;
  *line = start;
  *len = n;
  return true;
}

// READ float accepts what strtod accepts, except nan and inf
static bool mentions_nan_inf(const char *s) {
  for (; *s != '\0'; s++) {
    if (strncasecmp(s, "nan", 3) == 0 || strncasecmp(s, "inf", 3) == 0) {
      return true;
    }
  }
  return false;
}

static value_t do_read(vm_t *vm, vtype_t type) {
  const char *line;
  size_t len;
  if (!next_line(vm, &line, &len)) {
    return (value_t){.t = T_NIL};
  }
  if (type == T_STRING) {
    return v_string(line, len); // keeps the '\n'
  }
  if (len > 0 && line[len - 1] == '\n') {
    len--;
  }
  char *s = strndup(line, len);
  value_t res = {.t = T_NIL};
  if (type == T_INT) {
    const char *d = s + (*s == '+' || *s == '-');
    bool digits = *d != '\0';
    for (const char *c = d; *c != '\0'; c++) {
      digits = digits && isdigit((unsigned char)*c);
    }
    if (digits) {
      errno = 0;
      long long v = strtoll(s, NULL, 10);
      if (errno != ERANGE) {
        res = v_int(v);
      }
    }
  } else if (type == T_FLOAT) {
    bool bad = len == 0 || isspace((unsigned char)s[0]) || mentions_nan_inf(s);
    if (!bad) {
      char *end;
      double v = strtod(s, &end);
      if (*end == '\0') {
        res = v_float(v);
      }
    }
  } else if (type == T_BOOL) {
    if (strcmp(s, "true") == 0) {
      res = v_bool(true);
    } else if (strcmp(s, "false") == 0) {
      res = v_bool(false);
    }
  }
  free(s);
  return res;
}

static void do_write(vm_t *vm, const value_t *v) {
  char buf[64];
  int n = 0;
  switch (v->t) {
  case T_INT: n = snprintf(buf, sizeof(buf), "%lld", v->i); break;
  case T_FLOAT: n = snprintf(buf, sizeof(buf), "%a", v->f); break;
  case T_BOOL: n = snprintf(buf, sizeof(buf), "%s", v->b ? "true" : "false"); break;
  case T_NIL: n = snprintf(buf, sizeof(buf), "nil"); break;
  case T_STRING: out_put(vm, v->s, v->len); return;
  default: return;
  }
  out_put(vm, buf, (size_t)n);
}

static array_t *new_array(vm_t *vm, size_t n) {
  array_t *arr = xmalloc(sizeof(*arr));
  arr->n = n;
  arr->items = calloc(n, sizeof(value_t)); // T_UNDEF == 0
  if (arr->items == NULL) {
    abort();
  }
  arr->next_alloc = vm->arrays;
  vm->arrays = arr;
  return arr;
}

static int array_index(vm_t *vm, const char *op, const value_t *arr, const value_t *idx,
                       value_t **slot) {
  if (arr->t != T_ARRAY || idx->t != T_INT) {
    return type_err(vm, op, arr, idx);
  }
  if (idx->i < 0 || (size_t)idx->i >= arr->a->n) {
    return fail(vm, 58, "%s: index %lld outside of an array of size %zu", op, idx->i, arr->a->n);
  }
  *slot = &arr->a->items[idx->i];
  return 0;
}

/* ------------------------------------------------------------------ */
/* execution                                                           */
/* ------------------------------------------------------------------ */

// Executes code[*pc]; *pc is the next instruction afterwards.
// Returns an error code, sets *exited for EXIT.
static int step(vm_t *vm, size_t *pc, bool *exited, int *exit_code) {
  instr_t *in = &vm->code[*pc];
  arg_t *a = in->a;
  size_t next = *pc + 1;
  const value_t *x, *y;
  value_t r, p, q;
  int rc = 0;
  opcode_t base;
  int arity;

  if (is_three_address(in->op)) {
    const value_t *second = NULL;
    if ((rc = read_symb(vm, &a[1], &x))) {
      return rc;
    }
    if (strlen(OPS[in->op].sig) == 3 && (rc = read_symb(vm, &a[2], &second))) {
      return rc;
    }
    if ((rc = compute(vm, in->op, x, second, &r))) {
      return rc;
    }
    *pc = next;
    return write_var(vm, &a[0], r);
  }
  if (stack_variant(in->op, &base, &arity)) {
    if (arity == 2) {
      if ((rc = pop(vm, &q)) || (rc = pop(vm, &p))) {
        return rc;
      }
    } else if ((rc = pop(vm, &p))) {
      return rc;
    }
    rc = compute(vm, base, &p, arity == 2 ? &q : NULL, &r);
    v_free(&p);
    if (arity == 2) {
      v_free(&q);
    }
    if (rc) {
      return rc;
    }
    push(vm, r);
    *pc = next;
    return 0;
  }

  switch (in->op) {
  case I_MOVE:
    if ((rc = read_symb(vm, &a[1], &x))) {
      return rc;
    }
    rc = write_var(vm, &a[0], v_copy(x));
    break;
  case I_CREATEFRAME:
    if (vm->tf != NULL) {
      frame_free(vm->tf);
      free(vm->tf);
    }
    vm->tf = calloc(1, sizeof(frame_t));
    break;
  case I_PUSHFRAME:
    if (vm->tf == NULL) {
      return fail(vm, 55, "PUSHFRAME: TF is not defined (missing CREATEFRAME?)");
    }
    GROW(vm->lf, vm->nlf, vm->caplf);
    vm->lf[vm->nlf++] = vm->tf;
    vm->tf = NULL;
    break;
  case I_POPFRAME:
    if (vm->nlf == 0) {
      return fail(vm, 55, "POPFRAME: frame stack is empty");
    }
    if (vm->tf != NULL) {
      frame_free(vm->tf);
      free(vm->tf);
    }
    vm->tf = vm->lf[--vm->nlf];
    break;
  case I_DEFVAR: {
    frame_t *fr = frame_of(vm, a[0].frame);
    if (fr == NULL) {
      return fail(vm, 55, "DEFVAR: frame %cF does not exist", a[0].frame);
    }
    for (size_t i = 0; i < fr->n; i++) {
      if (strcmp(fr->s[i].name, a[0].name) == 0) {
        return fail(vm, 52, "DEFVAR: %cF@%s is already defined in this frame "
                            "(DEFVAR executed twice, e.g. inside a loop?)",
                    a[0].frame, a[0].name);
      }
    }
    GROW(fr->s, fr->n, fr->cap);
    fr->s[fr->n++] = (slot_t){.name = strdup(a[0].name), .v = {.t = T_UNDEF}};
    break;
  }
  case I_CALL:
    if ((rc = jump_target(vm, &a[0], &next))) {
      return rc;
    }
    GROW(vm->calls, vm->ncalls, vm->capcalls);
    vm->calls[vm->ncalls++] = *pc + 1;
    break;
  case I_RETURN:
    if (vm->ncalls == 0) {
      return fail(vm, 56, "RETURN: call stack is empty");
    }
    next = vm->calls[--vm->ncalls];
    break;
  case I_PUSHS:
    if ((rc = read_symb(vm, &a[0], &x))) {
      return rc;
    }
    push(vm, v_copy(x));
    break;
  case I_POPS:
    if ((rc = pop(vm, &r))) {
      return rc;
    }
    rc = write_var(vm, &a[0], r);
    break;
  case I_CLEARS:
    while (vm->nstack > 0) {
      v_free(&vm->stack[--vm->nstack]);
    }
    break;
  case I_READ:
    rc = write_var(vm, &a[0], do_read(vm, a[1].type));
    break;
  case I_WRITE:
    if ((rc = read_symb(vm, &a[0], &x))) {
      return rc;
    }
    if (x->t == T_ARRAY) {
      return fail(vm, 53, "WRITE: operand is an array");
    }
    do_write(vm, x);
    break;
  case I_SETCHAR: {
    value_t *target;
    if ((rc = lookup(vm, &a[0], &target))) {
      return rc;
    }
    if (target->t == T_UNDEF) {
      return fail(vm, 56, "SETCHAR: %cF@%s has no value", a[0].frame, a[0].name);
    }
    if ((rc = read_symb(vm, &a[1], &x)) || (rc = read_symb(vm, &a[2], &y))) {
      return rc;
    }
    if (target->t != T_STRING || x->t != T_INT || y->t != T_STRING) {
      return fail(vm, 53, "SETCHAR: wrong operand types");
    }
    if (x->i < 0 || (size_t)x->i >= target->len || y->len == 0) {
      return fail(vm, 58, "SETCHAR: bad index %lld or empty replacement", x->i);
    }
    target->s[x->i] = y->s[0];
    break;
  }
  case I_TYPE: {
    value_t undef = {.t = T_UNDEF};
    const value_t *v = &undef;
    if (a[1].k == A_VAR) {
      value_t *var;
      if ((rc = lookup(vm, &a[1], &var))) {
        return rc;
      }
      v = var;
    } else {
      v = &a[1].c;
    }
    compute(vm, I_TYPE, v, NULL, &r);
    rc = write_var(vm, &a[0], r);
    break;
  }
  case I_NEWARRAY:
    if ((rc = read_symb(vm, &a[1], &x))) {
      return rc;
    }
    if (x->t != T_INT) {
      return type_err(vm, "NEWARRAY", x, NULL);
    }
    if (x->i <= 0) {
      return fail(vm, 57, "NEWARRAY: size %lld is not positive", x->i);
    }
    r = (value_t){.t = T_ARRAY, .a = new_array(vm, (size_t)x->i)};
    rc = write_var(vm, &a[0], r);
    break;
  case I_ARRAYGET: {
    value_t *slot;
    if ((rc = read_symb(vm, &a[1], &x)) || (rc = read_symb(vm, &a[2], &y)) ||
        (rc = array_index(vm, "ARRAYGET", x, y, &slot))) {
      return rc;
    }
    if (slot->t == T_UNDEF) {
      return fail(vm, 56, "ARRAYGET: element %lld has no value", y->i);
    }
    rc = write_var(vm, &a[0], v_copy(slot));
    break;
  }
  case I_ARRAYSET: {
    value_t *arr, *slot;
    if ((rc = lookup(vm, &a[0], &arr))) {
      return rc;
    }
    if (arr->t == T_UNDEF) {
      return fail(vm, 56, "ARRAYSET: %cF@%s has no value", a[0].frame, a[0].name);
    }
    if ((rc = read_symb(vm, &a[1], &x)) || (rc = read_symb(vm, &a[2], &y)) ||
        (rc = array_index(vm, "ARRAYSET", arr, x, &slot))) {
      return rc;
    }
    value_t copy = v_copy(y);
    v_free(slot);
    *slot = copy;
    break;
  }
  case I_LABEL:
  case I_BREAK:
  case I_DPRINT:
    break;
  case I_JUMP:
    rc = jump_target(vm, &a[0], &next);
    break;
  case I_JUMPIFEQ:
  case I_JUMPIFNEQ: {
    size_t target;
    // the target is checked before the condition
    if ((rc = jump_target(vm, &a[0], &target)) || (rc = read_symb(vm, &a[1], &x)) ||
        (rc = read_symb(vm, &a[2], &y))) {
      return rc;
    }
    if (!eq_comparable(x, y)) {
      return type_err(vm, OPS[in->op].name, x, y);
    }
    if (values_equal(x, y) == (in->op == I_JUMPIFEQ)) {
      next = target;
    }
    break;
  }
  case I_JUMPIFEQS:
  case I_JUMPIFNEQS: {
    size_t target;
    if ((rc = jump_target(vm, &a[0], &target)) || (rc = pop(vm, &q)) || (rc = pop(vm, &p))) {
      return rc;
    }
    if (!eq_comparable(&p, &q)) {
      rc = type_err(vm, OPS[in->op].name, &p, &q);
    } else if (values_equal(&p, &q) == (in->op == I_JUMPIFEQS)) {
      next = target;
    }
    v_free(&p);
    v_free(&q);
    break;
  }
  case I_EXIT:
    if ((rc = read_symb(vm, &a[0], &x))) {
      return rc;
    }
    if (x->t != T_INT) {
      return type_err(vm, "EXIT", x, NULL);
    }
    if (x->i < 0 || x->i > 49) {
      return fail(vm, 57, "EXIT: %lld is not in <0, 49>", x->i);
    }
    *exited = true;
    *exit_code = (int)x->i;
    break;
  default:
    return fail(vm, 60, "internal: unhandled %s", OPS[in->op].name);
  }
  if (rc == 0) {
    *pc = next;
  }
  return rc;
}

static void vm_free(vm_t *vm) {
  for (size_t i = 0; i < vm->ncode; i++) {
    instr_t *in = &vm->code[i];
    free(in->text);
    for (int j = 0; j < 3; j++) {
      if (in->a[j].k == A_CONST) {
        v_free(&in->a[j].c);
      } else if (in->op != I_LABEL || j != 0) {
        free(in->a[j].name); // LABEL names are owned by vm->labels
      }
    }
  }
  free(vm->code);
  for (size_t i = 0; i < vm->nlabels; i++) {
    free(vm->labels[i].name);
  }
  free(vm->labels);
  frame_free(&vm->gf);
  if (vm->tf != NULL) {
    frame_free(vm->tf);
    free(vm->tf);
  }
  for (size_t i = 0; i < vm->nlf; i++) {
    frame_free(vm->lf[i]);
    free(vm->lf[i]);
  }
  free(vm->lf);
  for (size_t i = 0; i < vm->nstack; i++) {
    v_free(&vm->stack[i]);
  }
  free(vm->stack);
  free(vm->calls);
  while (vm->arrays != NULL) {
    array_t *next = vm->arrays->next_alloc;
    for (size_t i = 0; i < vm->arrays->n; i++) {
      v_free(&vm->arrays->items[i]);
    }
    free(vm->arrays->items);
    free(vm->arrays);
    vm->arrays = next;
  }
}

int ic26_run(const char *code, const char *input, long long max_steps, ic26_result_t *res) {
  memset(res, 0, sizeof(*res));
  vm_t vm = {0};
  vm.in = input ? input : "";
  vm.in_len = strlen(vm.in);
  if (max_steps <= 0) {
    max_steps = 20000000;
  }

  int err_line = 0;
  int exit_code = 0;
  if (load(&vm, code ? code : "", &err_line) == 0) {
    size_t pc = 0;
    bool exited = false;
    while (pc < vm.ncode && !exited) {
      if (++res->steps > max_steps) {
        exit_code = IC26_STEP_LIMIT;
        snprintf(vm.msg, sizeof(vm.msg),
                 "instruction limit %lld reached - endless loop?", max_steps);
        err_line = vm.code[pc].line;
        break;
      }
      int line = vm.code[pc].line;
      int rc = step(&vm, &pc, &exited, &exit_code);
      if (rc != 0) {
        exit_code = rc;
        err_line = line;
        break;
      }
    }
  } else {
    exit_code = vm.err;
  }

  res->exit_code = exit_code;
  res->error_line = (vm.err || exit_code == IC26_STEP_LIMIT) ? err_line : 0;
  snprintf(res->error, sizeof(res->error), "%s", vm.msg);
  res->data_stack_left = vm.nstack;
  res->frames_left = vm.nlf;
  res->out = vm.out ? vm.out : calloc(1, 1);
  res->out_len = vm.out_len;
  vm.out = NULL;
  vm_free(&vm);
  return exit_code;
}

void ic26_result_free(ic26_result_t *res) {
  free(res->out);
  res->out = NULL;
}

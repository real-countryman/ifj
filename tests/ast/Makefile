# Unit tests of src/ast/ast_postfix.c (postfix -> AST), Check framework.
#
#   make            build + run              (= make test)
#   make test SAN=1 with AddressSanitizer + UBSan (make clean first)
#   make memcheck   valgrind, no fork
#   make clean
#
# Uses the real symtable; symtable.c needs gnu11 (see tests/symtable).

.RECIPEPREFIX := >

CC    ?= gcc
SRC   := ../../src
BUILD := build
BIN   := $(BUILD)/test_ast_postfix

CFLAGS  := -std=gnu11 -Wall -Wextra -g -O0 -I$(SRC) -I$(SRC)/hashtable/include
LDFLAGS :=

ifdef SAN
CFLAGS  += -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS += -fsanitize=address,undefined
endif

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

UUT := $(SRC)/ast/ast_postfix.c $(SRC)/ast/ast.c \
       $(SRC)/global_utils/allocator/allocator.c \
       $(SRC)/symtable/symtable.c $(SRC)/hashtable/src/htab.c \
       $(SRC)/hashtable/src/htab_utils.c $(SRC)/stack/src/stack.c
HDRS := $(wildcard $(SRC)/ast/*.h $(SRC)/symtable/*.h $(SRC)/parser/expression.h)

.PHONY: all test memcheck clean
all: test

$(BIN): test_ast_postfix.c $(UUT) $(HDRS)
>@mkdir -p $(BUILD)
>$(CC) $(CFLAGS) $(CHECK_CFLAGS) -o $@ test_ast_postfix.c $(UUT) $(LDFLAGS) $(CHECK_LIBS)

test: $(BIN)
>./$(BIN)

memcheck: $(BIN)
>CK_FORK=no valgrind --leak-check=full --error-exitcode=1 ./$(BIN)

clean:
>rm -rf $(BUILD)

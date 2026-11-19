# TDD tests of the code generator: real scanner + parser + expression parser
# + symtable + ast_resolve + codegen, nothing mocked (Check, gcc, C11, Linux/WSL).
# Each test compiles one IFJ26 program and runs the generated IFJcode26 in the
# interpreter ic26_vm.c (or the official one: IC26INT=/path/to/ic26int).
#
#   make                       build build/test_codegen
#   make tdd                   one line per stage: GREEN / RED, what is next
#   make test                  run all tests
#   make test T=s4_            all tests of stage 4 (name prefix)
#   make test T=s4_int_div     one test (exact name)
#   make test STAGE=6          stages 1..6 only
#   make test EXCLUDE="EXTKW PARAMLISTS"   skip extensions (tags)
#   make test INCLUDE="base FUNEXP"        only these tags
#   make list                  all test names with stage and tag
#   make show T=s4_int_div     run one test and print the generated code
#   make gdb T=s4_int_div      debug one test in gdb (no fork)
#   make valgrind T=s4_int_div one test under valgrind
#   make asan                  everything with AddressSanitizer + UBSan
#   make selftest              tests of the interpreter ic26_vm.c itself
#   make clean
#
# Stages: 1 skeleton  2 print  3 variables  4 expressions  5 if  6 while
#         7 functions  8 builtins  9 programs  10 FUNEXP  11 BOOLTHEN
#         12 CONTROL  13 VALMEM  14 EXTKW  15 PARAMLISTS
#
# Files of every test (source, stdin, generated code, stdout):
#   build/out/<test>.{ifj26,in,code,out}
#
# Fork mode is required for more than one test: the scanner keeps static
# state and errors end the program with exit().

.RECIPEPREFIX := >

CC      := gcc
# absolute paths: the debugger maps /mnt/c/... back to C:\... (launch.json)
SRC_DIR := $(abspath ../../src)
BUILD   := build

# _POSIX_C_SOURCE: strdup() in scanner.c, open_memstream() in cg_harness.c
# -I src/ast: codegen.c includes "ast.h"
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -g -O0 -MMD -MP \
           -I$(SRC_DIR) -I$(SRC_DIR)/parser -I$(SRC_DIR)/ast \
           -I$(SRC_DIR)/hashtable/include $(EXTRA_CFLAGS)
LDFLAGS := $(EXTRA_LDFLAGS)

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

# everything the compiler needs, nothing replaced
UUT_SRCS := $(SRC_DIR)/parser/parser.c \
            $(SRC_DIR)/parser/expression.c \
            $(SRC_DIR)/scanner.c \
            $(SRC_DIR)/dstring.c \
            $(SRC_DIR)/hashtable/src/htab.c \
            $(SRC_DIR)/hashtable/src/htab_utils.c \
            $(SRC_DIR)/stack/src/stack.c \
            $(SRC_DIR)/stack_gs/stack_gs.c \
            $(SRC_DIR)/linked_list/linked_list_params.c \
            $(SRC_DIR)/ast/ast.c \
            $(SRC_DIR)/ast/ast_postfix.c \
            $(SRC_DIR)/ast/ast_resolve.c \
            $(SRC_DIR)/global_utils/allocator/allocator.c \
            $(SRC_DIR)/symtable/symtable.c \
            $(SRC_DIR)/codegen/codegen.c
TEST_SRCS := test_codegen.c cg_harness.c ic26_vm.c
vpath %.c $(CURDIR) $(sort $(dir $(UUT_SRCS)))

BIN  := $(BUILD)/test_codegen
OBJS := $(addprefix $(BUILD)/,$(notdir $(TEST_SRCS:.c=.o) $(UUT_SRCS:.c=.o)))

RUN_ENV := CK_FORK=yes
ifneq ($(strip $(EXCLUDE)),)
RUN_ENV += CK_EXCLUDE_TAGS="$(EXCLUDE)"
endif
ifneq ($(strip $(INCLUDE)),)
RUN_ENV += CK_INCLUDE_TAGS="$(INCLUDE)"
endif
ifneq ($(strip $(STAGE)),)
RUN_ENV += STAGE=$(STAGE)
endif
ifneq ($(strip $(VERBOSE)),)
RUN_ENV += CK_VERBOSITY=verbose
endif

.DEFAULT_GOAL := all
.PHONY: all test tdd list show gdb valgrind asan selftest clean need-T

VM_BIN := $(BUILD)/test_ic26_vm

all: $(BIN) $(VM_BIN)

$(BIN): $(OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(VM_BIN): $(BUILD)/test_ic26_vm.o $(BUILD)/ic26_vm.o
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

selftest: $(VM_BIN)
> ./$(VM_BIN)

$(BUILD)/test_codegen.o $(BUILD)/cg_harness.o $(BUILD)/test_ic26_vm.o: CFLAGS += $(CHECK_CFLAGS)

$(BUILD)/%.o: %.c | $(BUILD)
> $(CC) $(CFLAGS) -c $(abspath $<) -o $@

$(BUILD):
> mkdir -p $(BUILD)/out

test: $(BIN)
> $(RUN_ENV) ./$(BIN) $(T)

tdd: $(BIN)
> @./$(BIN) --tdd

list: $(BIN)
> @./$(BIN) --list

need-T:
> @if [ -z "$(T)" ]; then echo "usage: make $(MAKECMDGOALS) T=<test name>   (make list)"; exit 2; fi

show: $(BIN) need-T
> -CK_FORK=no CG_SHOW_CODE=1 ./$(BIN) $(T)

gdb: $(BIN) need-T
> CK_FORK=no gdb -q -ex 'break cg_report_failure' --args ./$(BIN) $(T)

valgrind: $(BIN) need-T
> CK_FORK=no valgrind --leak-check=full --errors-for-leak-kinds=none -q ./$(BIN) $(T)

# leak detection is off: the compiler exit()s on errors without freeing memory
asan: clean
> ASAN_OPTIONS=detect_leaks=0 $(MAKE) --no-print-directory test \
>   EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
>   EXTRA_LDFLAGS="-fsanitize=address,undefined"

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

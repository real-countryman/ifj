# Parser tests (Check framework, gcc, C11)
#
#   make                 build both test binaries
#   make test            run expression + parser tests
#   make test-expression run only the expression parser tests
#   make test-parser     run only the whole-parser tests
#   make test-base       run only base-language tests (no extensions)
#   make asan            rebuild with AddressSanitizer/UBSan and run all
#   make clean
#
# Skip extensions you have not implemented (tags: base FUNEXP BOOLTHEN
# CONTROL VALMEM EXTKW PARAMLISTS):
#   make test EXCLUDE="CONTROL EXTKW"
# Run a single test case:     CK_RUN_CASE=prolog ./build/test_parser
# Verbose output:             make test VERBOSE=1
#
# The real scanner is NOT linked; mock_scanner.c replaces it.
# Tests rely on Check's fork mode (the parser reports errors via exit()), so
# do not run them with CK_FORK=no.

.RECIPEPREFIX := >

CC      := gcc
SRC_DIR := ../../src
BUILD   := build

CFLAGS  := -std=c11 -Wall -Wextra -g -O0 -MMD -MP \
           -I$(SRC_DIR) -I$(SRC_DIR)/parser -I$(SRC_DIR)/hashtable/include $(EXTRA_CFLAGS)
LDFLAGS := $(EXTRA_LDFLAGS)

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

# modules under test and the project code they depend on
# (can be overridden, e.g. to run the tests against another implementation)
SUPPORT_SRCS ?= $(SRC_DIR)/stack/src/stack.c \
                $(SRC_DIR)/stack_gs/stack_gs.c \
                $(SRC_DIR)/linked_list/linked_list_params.c \
                $(SRC_DIR)/hashtable/src/htab.c \
                $(SRC_DIR)/hashtable/src/htab_utils.c \
                $(SRC_DIR)/ast/ast.c \
                $(SRC_DIR)/ast/ast_postfix.c \
                $(SRC_DIR)/ast/ast_resolve.c \
                $(SRC_DIR)/global_utils/allocator/allocator.c
EXPR_SRCS    ?= $(SRC_DIR)/parser/expression.c $(SUPPORT_SRCS)
PARSER_SRCS  ?= $(SRC_DIR)/parser/parser.c $(EXPR_SRCS)
# the real symtable (the parser registers functions, parameters and built-ins)
SYMTAB_STUB  := $(SRC_DIR)/symtable/symtable.c

obj = $(addprefix $(BUILD)/,$(notdir $(1:.c=.o)))
vpath %.c $(sort $(dir $(PARSER_SRCS) $(EXPR_SRCS) $(SYMTAB_STUB)))

EXPR_BIN   := $(BUILD)/test_expression
PARSER_BIN := $(BUILD)/test_parser
# expression.c calls syntax_error(), which lives in parser.c; the expression
# binary does not link parser.c, so it gets the stub from expression/
EXPR_OBJS   := $(BUILD)/test_expression.o $(BUILD)/mock_scanner.o \
               $(BUILD)/syntax_error_stub.o $(call obj,$(EXPR_SRCS) $(SYMTAB_STUB))
PARSER_OBJS := $(BUILD)/test_parser.o $(BUILD)/mock_scanner.o \
               $(call obj,$(PARSER_SRCS) $(SYMTAB_STUB))

RUN_ENV := CK_FORK=yes
ifneq ($(strip $(EXCLUDE)),)
RUN_ENV += CK_EXCLUDE_TAGS="$(EXCLUDE)"
endif
ifneq ($(strip $(VERBOSE)),)
RUN_ENV += CK_VERBOSITY=verbose
endif

.PHONY: all test test-expression test-parser test-base asan clean

all: $(EXPR_BIN) $(PARSER_BIN)

$(EXPR_BIN): $(EXPR_OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(PARSER_BIN): $(PARSER_OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

# test sources need the Check headers
$(BUILD)/test_%.o: test_%.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

$(BUILD)/mock_scanner.o: mock_scanner.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/syntax_error_stub.o: expression/syntax_error_stub.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

# project sources (found through vpath)
$(BUILD)/%.o: %.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
> mkdir -p $(BUILD)

# run both binaries even if the first one fails
test: all
> @$(RUN_ENV) ./$(EXPR_BIN); e=$$?; $(RUN_ENV) ./$(PARSER_BIN) && exit $$e

test-expression: $(EXPR_BIN)
> $(RUN_ENV) ./$(EXPR_BIN)

test-parser: $(PARSER_BIN)
> $(RUN_ENV) ./$(PARSER_BIN)

test-base: all
> CK_FORK=yes CK_INCLUDE_TAGS=base ./$(EXPR_BIN)
> CK_FORK=yes CK_INCLUDE_TAGS=base ./$(PARSER_BIN)

# leak detection is off: the parser exit()s on errors without freeing memory,
# which would change the exit code that the error tests check
asan: clean
> ASAN_OPTIONS=detect_leaks=0 $(MAKE) test \
>   EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
>   EXTRA_LDFLAGS="-fsanitize=address,undefined"

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

# End-to-end parser tests: real scanner + parser + expression parser, no mocks
# (Check framework, gcc, C11)
#
#   make              build the test binary
#   make test         build and run all tests
#   make test-base    run only base-language tests (no extensions)
#   make asan         rebuild with AddressSanitizer/UBSan and run
#   make clean
#
# Tags: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW PARAMLISTS INTERPOLATEDS
# Skip extensions that are not implemented yet:
#   make test EXCLUDE="INTERPOLATEDS PARAMLISTS"
# Run only some tags:        make test INCLUDE="base FUNEXP"
# Run one test case group:   make test CASE=id_statement
# Verbose output:            make test VERBOSE=1
#
# Every test writes an IFJ26 program to stdin and calls parse().
# Tests need Check's fork mode: the scanner keeps its state in static
# variables, and errors end the program with exit().

.RECIPEPREFIX := >

CC      := gcc
SRC_DIR := ../../src
BUILD   := build

# _POSIX_C_SOURCE: scanner.c uses strdup()
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -g -O0 -MMD -MP \
           -I$(SRC_DIR) -I$(SRC_DIR)/parser -I$(SRC_DIR)/hashtable/include \
           $(EXTRA_CFLAGS)
LDFLAGS := $(EXTRA_LDFLAGS)

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

# everything parse() needs, nothing replaced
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
            $(SRC_DIR)/ast/ast_postfix.c $(SRC_DIR)/ast/ast_resolve.c \
            $(SRC_DIR)/global_utils/allocator/allocator.c
# The integration tests judge syntax only. By default a permissive symtable is
# linked (every name exists), so expression.c does not exit with SEM_ERR_UNDEF
# for built-ins / functions / parameters. `make test SYMTAB=real` links the
# real src/symtable/symtable.c instead.
SYMTAB ?= stub
ifeq ($(SYMTAB),real)
UUT_SRCS += $(SRC_DIR)/symtable/symtable.c
else
UUT_SRCS += syntax_only_symtable.c
endif
vpath %.c . $(sort $(dir $(UUT_SRCS)))

BIN  := $(BUILD)/test_integration
OBJS := $(BUILD)/test_integration.o \
        $(addprefix $(BUILD)/,$(notdir $(UUT_SRCS:.c=.o)))

RUN_ENV := CK_FORK=yes
ifneq ($(strip $(EXCLUDE)),)
RUN_ENV += CK_EXCLUDE_TAGS="$(EXCLUDE)"
endif
ifneq ($(strip $(INCLUDE)),)
RUN_ENV += CK_INCLUDE_TAGS="$(INCLUDE)"
endif
ifneq ($(strip $(CASE)),)
RUN_ENV += CK_RUN_CASE="$(CASE)"
endif
ifneq ($(strip $(VERBOSE)),)
RUN_ENV += CK_VERBOSITY=verbose
endif

.PHONY: all test test-base asan clean

all: $(BIN)

$(BIN): $(OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(BUILD)/test_integration.o: test_integration.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

# project sources (found through vpath)
$(BUILD)/%.o: %.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
> mkdir -p $(BUILD)

test: $(BIN)
> $(RUN_ENV) ./$(BIN)

test-base: $(BIN)
> CK_FORK=yes CK_INCLUDE_TAGS=base ./$(BIN)

# leak detection is off: the parser exit()s on errors without freeing memory
asan: clean
> ASAN_OPTIONS=detect_leaks=0 $(MAKE) test \
>   EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
>   EXTRA_LDFLAGS="-fsanitize=address,undefined"

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

# Expression parser TDD tests (Check framework, gcc, C11)
#
#   make                build both test binaries
#   make test           run both suites
#   make test-postfix   postfix order (test_postfix.c)
#   make test-semantic  types, conversions, semantic errors (test_semantic.c)
#   make asan           rebuild with AddressSanitizer/UBSan and run
#   make clean
#
# The syntax-only expression tests live in tests/parser (make test-expression).
#
# Tags: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW PARAMLISTS
# Skip extensions that are not implemented yet:
#   make test EXCLUDE="EXTKW PARAMLISTS"
# Run only some extensions:
#   make test INCLUDE="base FUNEXP"
# Run one test case group:   make test-semantic CASE=conversion
# Verbose output:            make test VERBOSE=1
#
# The real scanner and symtable are not linked; mock_scanner.c and
# mock_symtable.c replace them. Tests need Check's fork mode (the parser
# reports errors with exit()); CK_FORK=no only for debugging single tests.

.RECIPEPREFIX := >

CC      := gcc
SRC_DIR := ../../../src
BUILD   := build

CFLAGS  := -std=c11 -Wall -Wextra -g -O0 -MMD -MP \
           -I$(SRC_DIR) -I$(SRC_DIR)/parser $(EXTRA_CFLAGS)
LDFLAGS := $(EXTRA_LDFLAGS)

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

# unit under test + the project code it needs
UUT_SRCS := $(SRC_DIR)/parser/expression.c $(SRC_DIR)/stack_gs/stack_gs.c \
            $(SRC_DIR)/linked_list/linked_list_params.c
vpath %.c $(sort $(dir $(UUT_SRCS)))

PF_BIN  := $(BUILD)/test_postfix
PF_OBJS := $(BUILD)/test_postfix.o $(BUILD)/mock_scanner.o \
           $(BUILD)/mock_symtable.o $(BUILD)/syntax_error_stub.o \
           $(addprefix $(BUILD)/,$(notdir $(UUT_SRCS:.c=.o)))

SEM_BIN  := $(BUILD)/test_semantic
SEM_OBJS := $(BUILD)/test_semantic.o $(BUILD)/mock_scanner.o \
            $(BUILD)/mock_symtable.o $(BUILD)/syntax_error_stub.o \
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

.PHONY: all test test-postfix test-semantic asan clean

all: $(PF_BIN) $(SEM_BIN)

$(PF_BIN): $(PF_OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(BUILD)/test_postfix.o: test_postfix.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

$(SEM_BIN): $(SEM_OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(BUILD)/test_semantic.o: test_semantic.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

$(BUILD)/mock_scanner.o: mock_scanner.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

# the symtable mock fails tests through Check, so it needs the Check headers
$(BUILD)/mock_symtable.o: mock_symtable.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

$(BUILD)/syntax_error_stub.o: syntax_error_stub.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

# project sources (found through vpath)
$(BUILD)/%.o: %.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
> mkdir -p $(BUILD)

# runs both suites even if the first one fails, fails if either failed
test: $(PF_BIN) $(SEM_BIN)
> @rc=0; $(RUN_ENV) ./$(PF_BIN) || rc=1; $(RUN_ENV) ./$(SEM_BIN) || rc=1; exit $$rc

test-postfix: $(PF_BIN)
> $(RUN_ENV) ./$(PF_BIN)

test-semantic: $(SEM_BIN)
> $(RUN_ENV) ./$(SEM_BIN)

# leak detection is off: the parser exit()s on errors without freeing memory,
# which would change the exit codes the error tests check
asan: clean
> ASAN_OPTIONS=detect_leaks=0 $(MAKE) test \
>   EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
>   EXTRA_LDFLAGS="-fsanitize=address,undefined"

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

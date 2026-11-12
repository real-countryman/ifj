# Expression parser tests (Check framework, gcc, C11)
#
#   make              build the test binary
#   make test         build and run all tests
#   make test-base    run only base-language tests (no extensions)
#   make asan         rebuild with AddressSanitizer/UBSan and run
#   make test-postfix run the postfix output tests (test_postfix.c)
#   make test-semantic run the semantic/postfix TDD tests (test_semantic.c,
#                     scanner and symtable mocked)
#   make clean
#
# Tags: base FUNEXP BOOLTHEN CONTROL VALMEM EXTKW PARAMLISTS INTERPOLATEDS
# Skip extensions that are not implemented yet:
#   make test EXCLUDE="EXTKW PARAMLISTS"
# Run only some extensions:
#   make test INCLUDE="base FUNEXP"
# Run one test case group:   make test CASE=base_arith
# Verbose output:            make test VERBOSE=1
#
# The real scanner is not linked; mock_scanner.c replaces it.
# Tests need Check's fork mode (the parser reports errors with exit()).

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
UUT_SRCS := $(SRC_DIR)/parser/expression.c $(SRC_DIR)/stack/src/stack.c
vpath %.c $(sort $(dir $(UUT_SRCS)))

BIN  := $(BUILD)/test_expression
OBJS := $(BUILD)/test_expression.o $(BUILD)/mock_scanner.o \
        $(BUILD)/mock_symtable.o $(BUILD)/syntax_error_stub.o \
        $(addprefix $(BUILD)/,$(notdir $(UUT_SRCS:.c=.o)))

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

.PHONY: all test test-base test-postfix test-semantic asan clean

all: $(BIN)

$(BIN): $(OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(BUILD)/test_expression.o: test_expression.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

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

test: $(BIN)
> $(RUN_ENV) ./$(BIN)

# postfix / semantic output of parse_expression (test_postfix.c)
test-postfix: $(PF_BIN)
> CK_FORK=yes $(if $(CASE),CK_RUN_CASE="$(CASE)") ./$(PF_BIN)

# semantic analysis + postfix with mocked scanner and symtable
test-semantic: $(SEM_BIN)
> $(RUN_ENV) ./$(SEM_BIN)

test-base: $(BIN)
> CK_FORK=yes CK_INCLUDE_TAGS=base ./$(BIN)

# leak detection is off: the parser exit()s on errors without freeing memory,
# which would change the exit codes the error tests check
asan: clean
> ASAN_OPTIONS=detect_leaks=0 $(MAKE) test \
>   EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
>   EXTRA_LDFLAGS="-fsanitize=address,undefined"

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

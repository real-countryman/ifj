# parser.c tests with the expression parser mocked (Check framework, gcc, C11)
#
#   make            build the test binary
#   make test       run all tests
#   make test-base  run only base-language tests (no extensions)
#   make asan       rebuild with AddressSanitizer/UBSan and run all
#   make clean
#
# Linked:     src/parser/parser.c       (unit under test)
#             mock_scanner.c            replaces src/scanner.c
#             fake_expression.c         replaces src/parser/expression.c
#
# Skip extensions you have not implemented (tags: base FUNEXP BOOLTHEN
# CONTROL VALMEM EXTKW PARAMLISTS INTERPOLATEDS delegation):
#   make test EXCLUDE="CONTROL EXTKW"
# Run a single test case:     CK_RUN_CASE=prolog ./build/test_parser
# Verbose output:             make test VERBOSE=1
#
# Tests rely on Check's fork mode (the parser reports errors via exit()).

.RECIPEPREFIX := >

CC      := gcc
SRC_DIR := ../../src
BUILD   := build

CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -g -O0 -MMD -MP \
           -I$(SRC_DIR) -I$(SRC_DIR)/parser -I$(SRC_DIR)/hashtable/include -I. $(EXTRA_CFLAGS)
LDFLAGS := $(EXTRA_LDFLAGS)

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

# unit under test (overridable, e.g. to point at another implementation)
PARSER_SRC ?= $(SRC_DIR)/parser/parser.c

TARGET := $(BUILD)/test_parser
# parser.c needs the symtable (real one) and what it is built on
SYM_SRCS := $(SRC_DIR)/symtable/symtable.c $(SRC_DIR)/stack/src/stack.c \
            $(SRC_DIR)/hashtable/src/htab.c $(SRC_DIR)/hashtable/src/htab_utils.c \
            $(SRC_DIR)/global_utils/allocator/allocator.c \
            $(SRC_DIR)/ast/ast.c $(SRC_DIR)/ast/ast_postfix.c
vpath %.c $(sort $(dir $(SYM_SRCS)))

OBJS   := $(BUILD)/test_parser.o $(BUILD)/mock_scanner.o \
          $(BUILD)/fake_expression.o $(BUILD)/parser.o \
          $(addprefix $(BUILD)/,$(notdir $(SYM_SRCS:.c=.o)))

RUN_ENV := CK_FORK=yes
ifneq ($(strip $(EXCLUDE)),)
RUN_ENV += CK_EXCLUDE_TAGS="$(EXCLUDE)"
endif
ifneq ($(strip $(VERBOSE)),)
RUN_ENV += CK_VERBOSITY=verbose
endif

.PHONY: all test test-base asan clean

all: $(TARGET)

$(TARGET): $(OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(LDFLAGS) $(CHECK_LIBS)

$(BUILD)/test_parser.o: test_parser.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

$(BUILD)/mock_scanner.o: mock_scanner.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/fake_expression.o: fake_expression.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/parser.o: $(PARSER_SRC) | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
> mkdir -p $(BUILD)

test: $(TARGET)
> $(RUN_ENV) ./$(TARGET)

test-base: $(TARGET)
> CK_FORK=yes CK_INCLUDE_TAGS=base ./$(TARGET)

# leak detection is off: the parser exit()s on errors without freeing memory,
# which would change the exit code that the error tests check
asan: clean
> ASAN_OPTIONS=detect_leaks=0 $(MAKE) test \
>   EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
>   EXTRA_LDFLAGS="-fsanitize=address,undefined"

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)

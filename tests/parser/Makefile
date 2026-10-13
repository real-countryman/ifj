# Makefile for the parser tests (Check framework, gcc, C11)
#
#   make              build the test binary
#   make test         run everything (core + pending suites)
#   make test-core    run only the suite for behaviour the parser should
#                     already handle
#   make test-pending run only the suite for documented-but-unimplemented
#                     constructs (statements, blocks, calls)
#   make clean
#
# Run a single test case:   CK_RUN_CASE=prolog ./build/test_parser
# Verbose output:           CK_VERBOSITY=verbose make test
# Extra flags:              make EXTRA_CFLAGS='-DMODULE_TOKEN=LIT_STR\(\"ifj26\"\)'
#
# NOTE: tests rely on Check's fork mode (parser reports errors via exit()).
# Do not run with CK_FORK=no.

.RECIPEPREFIX := >

CC      := gcc
SRC_DIR := ../../src
BUILD   := build

CFLAGS  := -std=c11 -Wall -Wextra -g -O0 -MMD -MP \
           -I$(SRC_DIR) -I$(SRC_DIR)/parser $(EXTRA_CFLAGS)

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

TARGET := $(BUILD)/test_parser
OBJS   := $(BUILD)/test_parser.o $(BUILD)/mock_scanner.o $(BUILD)/parser.o

.PHONY: all test test-core test-pending clean

all: $(TARGET)

$(TARGET): $(OBJS)
> $(CC) $(CFLAGS) $^ -o $@ $(CHECK_LIBS)

# tests and mock (need Check headers)
$(BUILD)/test_parser.o: test_parser.c | $(BUILD)
> $(CC) $(CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

$(BUILD)/mock_scanner.o: mock_scanner.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

# unit under test; the real scanner is NOT linked, mock_scanner.c replaces it
$(BUILD)/parser.o: $(SRC_DIR)/parser/parser.c | $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
> mkdir -p $(BUILD)

test: $(TARGET)
> ./$(TARGET)

test-core: $(TARGET)
> CK_RUN_SUITE=parser_core ./$(TARGET)

test-pending: $(TARGET)
> CK_RUN_SUITE=parser_pending ./$(TARGET)

clean:
> rm -rf $(BUILD)

-include $(OBJS:.o=.d)

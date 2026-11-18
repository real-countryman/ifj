# Makefile for the stack module tests (Check framework)
# Place it next to test_stack_gs.c (tests/stack_gs).
#
#   make test      build and run the tests
#   make memcheck  run the tests under valgrind
#   make clean

CC     ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -g -O0

# Project root (two levels up from tests/stack_gs) and its source tree.
ROOT    ?= ../..
SRC_DIR := $(ROOT)/src

# Every directory under src/ is added to the include path, so
# expression_p.h, global_utils/safe_alloc_utils.h etc. are found
# regardless of where exactly they live.
INC_DIRS := $(filter-out $(SRC_DIR)/stack $(SRC_DIR)/stack/%,\
            $(shell find $(SRC_DIR) -type d 2>/dev/null))
INCLUDES := -I. -I$(ROOT) -I$(SRC_DIR)/stack_gs $(addprefix -I,$(INC_DIRS))

# Sources
TEST_SRC  := test_stack_gs.c
STACK_SRC := $(shell find $(SRC_DIR) -name stack_gs.c 2>/dev/null | head -n 1)
# Implementation of the SAFE_CALLOC / SAFE_REALLOC helpers (if it exists
# as a .c file; if it is header-only, this stays empty).
EXTRA_SRC ?= $(shell find $(SRC_DIR) -name safe_alloc_utils.c 2>/dev/null | head -n 1)

# Check library: prefer pkg-config, fall back to plain flags.
CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

TARGET := test_stack
SRCS   := $(TEST_SRC) $(STACK_SRC) $(EXTRA_SRC)
OBJS   := $(SRCS:.c=.o)
DEPS   := $(OBJS:.o=.d)

.PHONY: all test memcheck clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(CHECK_LIBS)

%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) $(CHECK_CFLAGS) -MMD -MP -c $< -o $@

test: $(TARGET)
	./$(TARGET)

# Check forks per test by default; disable it so valgrind follows one process.
memcheck: $(TARGET)
	CK_FORK=no valgrind --leak-check=full --error-exitcode=1 ./$(TARGET)

clean:
	$(RM) $(OBJS) $(DEPS) $(TARGET)

-include $(DEPS)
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

INCLUDES := -I. -I$(SRC_DIR)

# Sources
TEST_SRC  := test_stack_gs.c
STACK_SRC := $(SRC_DIR)/stack_gs.c

# Check library: prefer pkg-config, fall back to plain flags.
CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

TARGET := test_stack
SRCS   := $(TEST_SRC) $(STACK_SRC)
# objects go to build/ so nothing is written into src/
OBJS   := $(addprefix build/,$(notdir $(SRCS:.c=.o)))
DEPS   := $(OBJS:.o=.d)

.PHONY: all test memcheck clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(CHECK_LIBS)

vpath %.c . $(SRC_DIR)

build/%.o: %.c
	@mkdir -p build
	$(CC) $(CFLAGS) $(INCLUDES) $(CHECK_CFLAGS) -MMD -MP -c $< -o $@

test: $(TARGET)
	./$(TARGET)

# Check forks per test by default; disable it so valgrind follows one process.
memcheck: $(TARGET)
	CK_FORK=no valgrind --leak-check=full --error-exitcode=1 ./$(TARGET)

clean:
	$(RM) -r build $(TARGET)

-include $(DEPS)
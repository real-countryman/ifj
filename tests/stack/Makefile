# Build and run the stack tests.  Usage (from root/tests/stack): make test
CC      ?= gcc
ROOT    := ../..
STACK   := $(ROOT)/src/stack

# Add further .c files here if safe_alloc_utils.h needs one at link time.
SRCS    := $(STACK)/src/stack.c test_stack.c

CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -O0 \
           -fsanitize=address,undefined -fno-omit-frame-pointer \
           -I$(STACK)/include $(shell pkg-config --cflags check)
LDLIBS  := $(shell pkg-config --libs check)

test_stack: $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDLIBS)

test: test_stack
	./test_stack

clean:
	rm -f test_stack

.PHONY: test clean

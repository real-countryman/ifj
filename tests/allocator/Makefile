# Tests for root/src/global_utils/allocator
# Usage (from root/tests/allocator):
#   make test        build + run with ASan/UBSan
#   make valgrind    build without sanitizers, run under valgrind
#   make clean

CC      := gcc
SRC_DIR := ../../src/global_utils/allocator
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -O0 -I$(SRC_DIR) $(shell pkg-config --cflags check 2>/dev/null)
LDLIBS  := $(shell pkg-config --libs check 2>/dev/null || echo -lcheck -lm -lpthread -lrt -lsubunit)

# If SAFE_MALLOC (safe_alloc_utils.h) or error.h need extra .c files to link,
# append them here, e.g. EXTRA_SRCS := ../../src/error.c
EXTRA_SRCS :=

SRCS := test_allocator.c $(SRC_DIR)/allocator.c $(EXTRA_SRCS)

.PHONY: test valgrind clean

test: test_allocator
	./test_allocator

test_allocator: $(SRCS)
	$(CC) $(CFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $^ -o $@ $(LDLIBS)

valgrind: $(SRCS)
	$(CC) $(CFLAGS) $^ -o test_allocator_vg $(LDLIBS)
	CK_FORK=no valgrind --leak-check=full --error-exitcode=1 ./test_allocator_vg

clean:
	rm -f test_allocator test_allocator_vg

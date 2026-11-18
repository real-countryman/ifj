# Build and run the hashtable tests.  Usage (from this directory):  make test
ROOT    := ../..
HT_DIR  := $(ROOT)/src/hashtable

CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -g -I$(HT_DIR)/include
SAN     := -fsanitize=address,undefined
CHECK   := $(shell pkg-config --cflags --libs check 2>/dev/null)
ifeq ($(strip $(CHECK)),)
CHECK   := -lcheck -lm -lpthread -lrt -lsubunit
endif

SRC     := $(HT_DIR)/src/htab.c $(HT_DIR)/src/htab_utils.c $(ROOT)/src/global_utils/allocator/allocator.c
TESTS   := test_htab test_htab_destroy

all: $(TESTS)

test_htab: test_htab.c $(SRC)
	$(CC) $(CFLAGS) $(SAN) $^ $(CHECK) -o $@

test_htab_destroy: test_htab_destroy.c $(SRC)
	$(CC) $(CFLAGS) $(SAN) $^ $(CHECK) -o $@

# CK_FORK=no lets LeakSanitizer see leaks (Check otherwise runs tests in forked children)
test: $(TESTS)
	@for t in $(TESTS); do echo "== $$t"; CK_FORK=no ./$$t || exit 1; done

clean:
	rm -f $(TESTS)

.PHONY: all test clean

# Unit tests for src/symtable (symtable.c/.h).        Run from this directory:
#
#   make                 build + run everything                (= make test)
#   make test SAN=1      with AddressSanitizer + UBSan  (run `make clean` first)
#   make test STRICT=1   open FINDINGs also make the run fail
#   make run T=scopes    run only tests whose "group.name" contains T
#   make list            list all tests
#   make verbose         print every passing test too
#   make strict-compile  compile symtable.c with the main Makefile's flags
#   make mutate          mutation check: do the tests notice 27 injected bugs?
#   make clean
#
# No third-party dependency (own fork-per-test harness inside test_symtable.c).
# Leaks are measured with ld --wrap=malloc/... (hooks in the same file), OOM paths with
# one-shot allocation failure injection, so LeakSanitizer is not needed.

CC      ?= gcc
ROOT    := ../..
SRC     := $(ROOT)/src
HT      := $(SRC)/hashtable
BIN     := build/test_symtable

# symtable.c itself does not compile under -std=c11 -Werror (see strict-compile),
# so the tests build it as gnu11 and only warn.
CFLAGS  := -std=gnu11 -Wall -Wextra -g -O0 -I. -I$(SRC) -I$(HT)/include
LDFLAGS := -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup

ifdef SAN
CFLAGS  += -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS += -fsanitize=address,undefined
# leaks are checked by the counting wrappers; LSan would only disturb the
# exit codes of the tests that deliberately call exit()
export ASAN_OPTIONS := detect_leaks=0:abort_on_error=0
endif

UUT   := $(SRC)/symtable/symtable.c $(HT)/src/htab.c $(HT)/src/htab_utils.c \
         $(SRC)/stack/src/stack.c $(SRC)/global_utils/allocator/allocator.c
TESTS := test_symtable.c
HDRS  := $(wildcard $(SRC)/symtable/*.h)

.PHONY: all test run list verbose strict-compile mutate clean
all: test

$(BIN): $(TESTS) $(UUT) $(HDRS)
	@mkdir -p build
	$(CC) $(CFLAGS) $(TESTS) $(UUT) -o $@ $(LDFLAGS)

test: $(BIN)
	./$(BIN)

run: $(BIN)
	./$(BIN) $(T)

verbose: $(BIN)
	./$(BIN) -v

list: $(BIN)
	./$(BIN) -l

strict-compile:
	$(CC) -g -std=c11 -Wall -Wextra -Werror -I$(SRC) -I$(HT)/include \
	      -c $(SRC)/symtable/symtable.c -o /dev/null

mutate: build/mutation_check
	./build/mutation_check $(ROOT)

build/mutation_check: mutation_check.c
	@mkdir -p build
	$(CC) -std=gnu11 -Wall -Wextra -g -O0 $< -o $@

clean:
	rm -rf build

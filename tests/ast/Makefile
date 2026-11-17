# Unit tests (TDD) for the IFJ26 AST. Lives in <root>/tests/ast/.
#
# The tests are split into STAGES (see the top of ast-tests.c), so the AST can be
# built test-first, one step at a time:
#
#   make tdd                  run every stage on its own and show which are
#                             GREEN / RED and which one to work on NEXT
#   make test STAGE=3         build + run stages 1..3 (default STAGE=8 = all)
#   make test STAGE=3 FILTER=test_s3_   only the groups of stage 3
#   make test FILTER=binary   only groups whose name contains FILTER
#   make test SAN=1           with AddressSanitizer + UBSan (make clean first)
#   make test-red             RED check: the same tests against an EMPTY
#                             implementation (ast_stub.c) - groups must FAIL
#   make memcheck             run under valgrind (one process, no fork)
#   make clean
#
# Workflow for a new stage N:
#   1. declare the API in ast.h + write EMPTY bodies in ast.c (or copy them from
#      ast_stub.c)          -> make test STAGE=N FILTER=test_sN_   is RED
#   2. implement           -> the same command turns GREEN
#   3. make tdd            -> nothing earlier broke
#
# Every group runs in its own child process, so an empty or crashing
# implementation fails that group instead of killing the whole suite.
# AST_TEST_NOFORK=1 ./build/test_ast_sN runs it all in one process (debugger).
# Everything generated (binaries, logs) goes to build/  ->  .gitignore: build/
# Uses the project's own testlib.h from ../scanner/.

CC = gcc
SRC ?= ../../src
CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -O0 -I. -I$(SRC)
# allocation tracking in ast-tests.c (live_allocs, track_sweep)
CFLAGS += -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free

ifdef SAN
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif

STAGE ?= 8
STAGE_LIST = 1:memory 2:literals 3:operators 4:calls 5:statements 6:if 7:functions 8:shapes

AST_SRCS = $(SRC)/ast/ast.c
TEST_HDRS = ../scanner/testlib.h
PROJ_HDRS = $(wildcard $(SRC)/ast/*.h $(SRC)/parser/*.h $(SRC)/symtable/*.h $(SRC)/global_utils/*.h) $(SRC)/error.h
BUILD = build
TDD_DIR = $(BUILD)/tdd

.DEFAULT_GOAL := test
.PHONY: test test-red memcheck tdd clean

test: $(BUILD)/test_ast_s$(STAGE)
	./$(BUILD)/test_ast_s$(STAGE) $(FILTER)

test-red: $(BUILD)/test_ast_red_s$(STAGE)
	-./$(BUILD)/test_ast_red_s$(STAGE) $(FILTER) | tee $(BUILD)/red.log
	@echo; echo "groups that PASS against an empty implementation (should be none):"; \
	  grep "^\[  OK  \]" $(BUILD)/red.log || echo "  none - good"

$(BUILD)/test_ast_s%: ast-tests.c $(AST_SRCS) $(TEST_HDRS) $(PROJ_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -DAST_STAGE=$* -o $@ ast-tests.c $(AST_SRCS)

$(BUILD)/test_ast_red_s%: ast-tests.c ast_stub.c $(TEST_HDRS) $(PROJ_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -DAST_STAGE=$* -o $@ ast-tests.c ast_stub.c

memcheck: $(BUILD)/test_ast_s$(STAGE)
	AST_TEST_NOFORK=1 valgrind --leak-check=full --error-exitcode=1 -q ./$(BUILD)/test_ast_s$(STAGE) $(FILTER)

# Each stage separately: build with AST_STAGE=N, run only the groups test_sN_*.
# A stage that does not compile/link is RED too - declare + stub its API first.
tdd:
	@mkdir -p $(TDD_DIR); status=0; next=""; \
	for entry in $(STAGE_LIST); do \
	  s=$${entry%%:*}; n=$${entry#*:}; \
	  printf '  stage %s %-11s ' "$$s" "$$n"; \
	  rm -f $(BUILD)/test_ast_s$$s; \
	  if ! $(MAKE) -s --no-print-directory $(BUILD)/test_ast_s$$s STAGE=$$s >$(TDD_DIR)/s$$s.build.log 2>&1; then \
	    echo "RED    does not compile/link yet  ($(TDD_DIR)/s$$s.build.log)"; res=1; \
	  elif ./$(BUILD)/test_ast_s$$s test_s$${s}_ >$(TDD_DIR)/s$$s.run.log 2>&1; then \
	    echo "GREEN  $$(sed -n 's/^== ast: \([0-9]*\) groups.*/\1/p' $(TDD_DIR)/s$$s.run.log) groups"; res=0; \
	  else \
	    echo "RED    $$(sed -n 's/^== ast: \([0-9]*\) groups (\([0-9]*\) failed).*/\2 of \1 groups fail/p' $(TDD_DIR)/s$$s.run.log)  ($(TDD_DIR)/s$$s.run.log)"; res=1; \
	  fi; \
	  if [ $$res = 1 ]; then status=1; [ -z "$$next" ] && next=$$s; fi; \
	done; \
	if [ -n "$$next" ]; then echo; echo "  next: stage $$next  ->  make test STAGE=$$next FILTER=test_s$${next}_"; fi; \
	exit $$status

clean:
	rm -rf $(BUILD)

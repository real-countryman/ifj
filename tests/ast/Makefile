# All AST tests of IFJ26. Lives in <root>/tests/ast/.
#
# Three groups:
#   unit     ast-tests.c          src/ast/ast.c alone (constructors, lists,
#                                 freeing), split into TDD stages, own testlib
#   postfix  test_ast_postfix.c   ast_from_postfix() with hand-written postfixes
#                                 and the real symtable (Check)
#   parser   test_parser_ast.c    the AST built by parse(): real scanner,
#            test_ast_tree.c      parser, expression parser, symtable (Check)
#
#   make / make test          build and run all three groups
#   make unit                 only the unit tests (STAGE=, FILTER= below)
#   make postfix              only ast_from_postfix()
#   make parser               only the AST built by parse()
#   make memcheck             unit + postfix under valgrind (no fork)
#   make asan                 everything with AddressSanitizer + UBSan
#   make clean
#
# unit (TDD stages, see the top of ast-tests.c):
#   make tdd                  every stage on its own: GREEN / RED, what is next
#   make unit STAGE=3         stages 1..3 (default STAGE=9 = all)
#   make unit STAGE=3 FILTER=test_s3_   only the groups of stage 3
#   make unit FILTER=binary   only groups whose name contains FILTER
#   make test-red             the unit tests against an EMPTY implementation
#                             (ast_stub.c) - every group must FAIL
#   Every unit group runs in its own child process;
#   AST_TEST_NOFORK=1 ./build/test_ast_sN runs it in one process (debugger).
#
# parser (Check, fork mode is required: the scanner keeps static state,
# errors end the program with exit()):
#   make parser EXCLUDE="INTERPOLATEDS PARAMLISTS"   skip tags
#   make parser INCLUDE="base FUNEXP"                only some tags
#   make parser CASE=functions                       one test case group
#   make parser VERBOSE=1
#
# Everything generated goes to build/ (.gitignore: tests/ast/build).
# The unit tests use the project's testlib.h from ../scanner/.

CC    = gcc
SRC  ?= ../../src
BUILD = build

ifdef SAN
SAN_FLAGS = -fsanitize=address,undefined -fno-omit-frame-pointer
endif

CHECK_CFLAGS := $(shell pkg-config --cflags check 2>/dev/null)
CHECK_LIBS   := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(CHECK_LIBS)),)
CHECK_LIBS := -lcheck -lm -lpthread -lrt -lsubunit
endif

.DEFAULT_GOAL := test
.PHONY: test unit postfix parser test-red tdd memcheck asan clean

# run all groups even if one fails, fail at the end
test:
	@status=0; \
	$(MAKE) --no-print-directory unit || status=1; \
	$(MAKE) --no-print-directory postfix || status=1; \
	$(MAKE) --no-print-directory parser || status=1; \
	echo; if [ $$status = 0 ]; then echo "== tests/ast: all groups passed =="; \
	else echo "== tests/ast: SOME GROUPS FAILED =="; fi; exit $$status

# ------------------------------------------------------------------ unit ---

STAGE ?= 9
STAGE_LIST = 1:memory 2:literals 3:operators 4:calls 5:statements 6:if 7:functions 8:shapes 9:freeing

UNIT_CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -O0 \
              -I. -I$(SRC) $(SAN_FLAGS)
# allocation tracking in ast-tests.c (live_allocs, track_sweep)
UNIT_CFLAGS += -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free

AST_SRCS  = $(SRC)/ast/ast.c
TEST_HDRS = ../scanner/testlib.h
PROJ_HDRS = $(wildcard $(SRC)/ast/*.h $(SRC)/parser/*.h $(SRC)/symtable/*.h $(SRC)/global_utils/*.h) $(SRC)/error.h
TDD_DIR   = $(BUILD)/tdd

unit: $(BUILD)/test_ast_s$(STAGE)
	./$(BUILD)/test_ast_s$(STAGE) $(FILTER)

test-red: $(BUILD)/test_ast_red_s$(STAGE)
	-./$(BUILD)/test_ast_red_s$(STAGE) $(FILTER) | tee $(BUILD)/red.log
	@echo; echo "groups that PASS against an empty implementation (should be none):"; \
	  grep "^\[  OK  \]" $(BUILD)/red.log || echo "  none - good"

$(BUILD)/test_ast_s%: ast-tests.c $(AST_SRCS) $(TEST_HDRS) $(PROJ_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(UNIT_CFLAGS) -DAST_STAGE=$* -o $@ ast-tests.c $(AST_SRCS)

$(BUILD)/test_ast_red_s%: ast-tests.c ast_stub.c $(TEST_HDRS) $(PROJ_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(UNIT_CFLAGS) -DAST_STAGE=$* -o $@ ast-tests.c ast_stub.c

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
	if [ -n "$$next" ]; then echo; echo "  next: stage $$next  ->  make unit STAGE=$$next FILTER=test_s$${next}_"; fi; \
	exit $$status

# --------------------------------------------------------------- postfix ---

# symtable.c needs gnu11 (see tests/symtable)
POSTFIX_CFLAGS = -std=gnu11 -Wall -Wextra -g -O0 -I$(SRC) -I$(SRC)/hashtable/include $(SAN_FLAGS)
POSTFIX_SRCS = $(SRC)/ast/ast_postfix.c $(SRC)/ast/ast.c \
               $(SRC)/global_utils/allocator/allocator.c \
               $(SRC)/symtable/symtable.c $(SRC)/hashtable/src/htab.c \
               $(SRC)/hashtable/src/htab_utils.c $(SRC)/stack/src/stack.c
POSTFIX_HDRS = $(wildcard $(SRC)/ast/*.h $(SRC)/symtable/*.h $(SRC)/parser/expression.h)
POSTFIX_BIN  = $(BUILD)/test_ast_postfix

postfix: $(POSTFIX_BIN)
	./$(POSTFIX_BIN)

$(POSTFIX_BIN): test_ast_postfix.c $(POSTFIX_SRCS) $(POSTFIX_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(POSTFIX_CFLAGS) $(CHECK_CFLAGS) -o $@ test_ast_postfix.c $(POSTFIX_SRCS) $(CHECK_LIBS)

# ---------------------------------------------------------------- parser ---

PARSER_BUILD = $(BUILD)/parser
# _POSIX_C_SOURCE: scanner.c uses strdup()
PARSER_CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -g -O0 -MMD -MP \
                -I$(SRC) -I$(SRC)/parser -I$(SRC)/hashtable/include $(SAN_FLAGS)

# everything parse() needs, nothing replaced
PARSER_SRCS = $(SRC)/parser/parser.c \
              $(SRC)/parser/expression.c \
              $(SRC)/scanner.c \
              $(SRC)/dstring.c \
              $(SRC)/hashtable/src/htab.c \
              $(SRC)/hashtable/src/htab_utils.c \
              $(SRC)/stack/src/stack.c \
              $(SRC)/stack_gs/stack_gs.c \
              $(SRC)/linked_list/linked_list_params.c \
              $(SRC)/ast/ast.c \
              $(SRC)/ast/ast_postfix.c \
              $(SRC)/ast/ast_resolve.c \
              $(SRC)/global_utils/allocator/allocator.c \
              $(SRC)/symtable/symtable.c
PARSER_OBJS  = $(addprefix $(PARSER_BUILD)/,$(notdir $(PARSER_SRCS:.c=.o)))
PARSER_TESTS = test_parser_ast test_ast_tree
PARSER_BINS  = $(addprefix $(BUILD)/,$(PARSER_TESTS))

vpath %.c $(sort $(dir $(PARSER_SRCS)))

PARSER_ENV := CK_FORK=yes
ifneq ($(strip $(EXCLUDE)),)
PARSER_ENV += CK_EXCLUDE_TAGS="$(EXCLUDE)"
endif
ifneq ($(strip $(INCLUDE)),)
PARSER_ENV += CK_INCLUDE_TAGS="$(INCLUDE)"
endif
ifneq ($(strip $(CASE)),)
PARSER_ENV += CK_RUN_CASE="$(CASE)"
endif
ifneq ($(strip $(VERBOSE)),)
PARSER_ENV += CK_VERBOSITY=verbose
endif

parser: $(PARSER_BINS)
	@status=0; for t in $(PARSER_BINS); do \
	  $(PARSER_ENV) ./$$t || status=1; \
	done; exit $$status

$(PARSER_BINS): $(BUILD)/%: $(PARSER_BUILD)/%.o $(PARSER_OBJS)
	$(CC) $(PARSER_CFLAGS) $^ -o $@ $(CHECK_LIBS)

$(PARSER_BUILD)/test_%.o: test_%.c | $(PARSER_BUILD)
	$(CC) $(PARSER_CFLAGS) $(CHECK_CFLAGS) -c $< -o $@

# project sources (found through vpath)
$(PARSER_BUILD)/%.o: %.c | $(PARSER_BUILD)
	$(CC) $(PARSER_CFLAGS) -c $< -o $@

$(PARSER_BUILD):
	mkdir -p $(PARSER_BUILD)

-include $(wildcard $(PARSER_BUILD)/*.d)

# ------------------------------------------------------------ everything ---

memcheck: $(BUILD)/test_ast_s$(STAGE) $(POSTFIX_BIN)
	AST_TEST_NOFORK=1 valgrind --leak-check=full --error-exitcode=1 -q ./$(BUILD)/test_ast_s$(STAGE) $(FILTER)
	CK_FORK=no valgrind --leak-check=full --error-exitcode=1 -q ./$(POSTFIX_BIN)

# leak detection is off for parser: it exit()s on errors without freeing memory
asan: clean
	$(MAKE) --no-print-directory unit postfix SAN=1
	ASAN_OPTIONS=detect_leaks=0 $(MAKE) --no-print-directory parser SAN=1

clean:
	rm -rf $(BUILD)

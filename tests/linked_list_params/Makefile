# Run from root/tests/linked_list_params:
#   make test            run the suite (CK_VERBOSITY=verbose for every test)
#   make memcheck        run under valgrind (leaks, invalid reads)
#   make test SAN=1      build with AddressSanitizer + UBSan and run
#   make clean
CC      := gcc
ROOT    := ../..
SRC_DIR := $(ROOT)/src
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -O0 \
           -I$(SRC_DIR) $(shell pkg-config --cflags check 2>/dev/null)
LDLIBS  := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(LDLIBS)),)
LDLIBS  := -lcheck -lm -lpthread -lrt -lsubunit
endif

ifdef SAN
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif

BUILD := build
BIN   := $(BUILD)/test_linked_list_params
SRCS  := test_linked_list_params.c $(SRC_DIR)/linked_list/linked_list_params.c
DEPS  := $(SRCS) $(SRC_DIR)/linked_list/linked_list_params.h

.PHONY: all test memcheck clean
all: $(BIN)

$(BIN): $(DEPS) | $(BUILD)
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDLIBS)

$(BUILD):
	mkdir -p $@

test: $(BIN)
	CK_FORK=yes ./$(BIN)

# no fork, so valgrind sees every test in one process
memcheck: $(BIN)
	CK_FORK=no valgrind -q --leak-check=full --show-leak-kinds=all \
	  --errors-for-leak-kinds=all --error-exitcode=1 ./$(BIN)

clean:
	rm -rf $(BUILD)

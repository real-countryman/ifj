# Run from root/tests/stack:   make test
CC      := gcc
ROOT    := ../..
SRC_DIR := $(ROOT)/src/stack
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -O0 \
           -I$(SRC_DIR)/include $(shell pkg-config --cflags check 2>/dev/null)
LDLIBS  := $(shell pkg-config --libs check 2>/dev/null)
ifeq ($(strip $(LDLIBS)),)
LDLIBS  := -lcheck -lm -lpthread -lrt -lsubunit
endif

# Optional: make test SAN=1  (AddressSanitizer + UBSan; catches leaks/overflows)
ifdef SAN
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif

BUILD := build
BIN   := $(BUILD)/test_stack

.PHONY: all test clean
all: $(BIN)

$(BIN): test_stack.c $(SRC_DIR)/src/stack.c | $(BUILD)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BUILD):
	mkdir -p $@

test: $(BIN)
	CK_FORK=yes ./$(BIN)

clean:
	rm -rf $(BUILD)

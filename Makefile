CC = gcc
CFLAGS = -g -std=c11 -Wall -Wextra -Werror -Isrc
LDFLAGS =
BUILD = build
TARGET = $(BUILD)/main

# every .c file under src/, at any depth
SRC = $(shell find src -name '*.c')
HDR = $(shell find src -name '*.h')
OBJ = $(SRC:src/%.c=$(BUILD)/obj/%.o)
DEP = $(OBJ:.o=.d)

.PHONY: all run clean sanitize format format-check

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) $(OBJ) $(LDFLAGS) -o $@

$(BUILD)/obj/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(DEP)

sanitize: CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer -O1
sanitize: LDFLAGS += -fsanitize=address,undefined
sanitize: clean
	$(MAKE) CFLAGS="$(CFLAGS)" LDFLAGS="$(LDFLAGS)" $(TARGET)

run: $(TARGET)
	$(TARGET)

clean:
	rm -rf $(BUILD)

format:
	clang-format --style=llvm -i $(SRC) $(HDR)

format-check:
	clang-format --style=llvm --dry-run --Werror $(SRC) $(HDR)

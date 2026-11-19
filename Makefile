CC = gcc
CFLAGS = -g -std=c11 -Wall -Wextra -Werror
LDFLAGS =

SRC_DIR = src
BUILD = build
TARGET = $(BUILD)/main

SRC = $(wildcard $(SRC_DIR)/*.c)
HDR = $(wildcard $(SRC_DIR)/*.h)
OBJ = $(SRC:$(SRC_DIR)/%.c=$(BUILD)/obj/%.o)
DEP = $(OBJ:.o=.d)

.PHONY: all run clean sanitize format format-check zip

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) $^ $(LDFLAGS) -o $@

# -MMD -MP: write .d files so a header change rebuilds the files that use it
$(BUILD)/obj/%.o: $(SRC_DIR)/%.c | $(BUILD)/obj
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/obj:
	mkdir -p $@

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

LOGIN = xnovakd00
ZIP_FILES = src tests Makefile dokumentace.pdf rozdeleni rozsireni

TEST_DIRS = $(sort $(dir $(shell find tests -name Makefile)))

# clean the main build and every test suite first, so no build outputs end up
# in the archive
zip: clean
	for d in $(TEST_DIRS); do $(MAKE) -C $$d clean; done
	rm -f $(LOGIN).zip
	zip -r $(LOGIN).zip $(ZIP_FILES)
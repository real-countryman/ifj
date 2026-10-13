CC = gcc
CFLAGS = -g -std=c11 -Wall -Wextra -Werror
LDFLAGS =
TARGET = ./build/main
SRC = $(wildcard src/*/*/*.c src/*/*/*.h src/*.c src/*.h src/parser/*)

.PHONY: all run clean format format-check

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

sanitize: CFLAGS += -fsanitize=address,undefined \
                    -fno-omit-frame-pointer \
                    -O1
sanitize: LDFLAGS += -fsanitize=address,undefined
sanitize: clean $(TARGET)

run: $(TARGET)
	$(TARGET)

clean:
	rm -rf build

format:
	clang-format --style=llvm -i $(SRC)

format-check:
	clang-format --style=llvm --dry-run --Werror $(SRC)

CC = gcc
CFLAGS = -g -std=c11 -Wall -Wextra -Werror
TARGET = ./build/main
SRC = $(wildcard src/*/*/*.c src/*/*/*.h src/*.c src/*.h)

.PHONY: all run clean format format-check

all: $(TARGET)

$(TARGET): $(SRC)
	mkdir -p build
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET)

run: $(TARGET)
	$(TARGET)

clean:
	rm -rf build

format:
	clang-format --style=llvm -i $(SRC)

format-check:
	clang-format --style=llvm --dry-run --Werror $(SRC)

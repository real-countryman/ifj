CC = gcc
CFLAGS = -g -std=c11 -pedantic -Wall -Wextra -Werror
TARGET = ./build/main
SRC = $(wildcard src/*/*/*.c src/*.c)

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
	clang-format --style=file -i src/*.c tests/*.c

format-check:
	clang-format --style=file --dry-run --Werror src/*.c tests/*.c



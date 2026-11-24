# End-to-end input/output tests: IFJ26 source -> compiler -> IFJcode26 ->
# interpreter, stdout and exit codes compared with cases/**/*.txt.
# See run_tests.sh for the file format.
#
#   make                build the compiler and the interpreter build/ic26run
#   make test           run all tests
#   make test T=lex/    only tests whose path contains "lex/"
#   make test V=1       show diffs and stderr of failed tests
#   make clean
#
# IC26INT=/path/to/ic26int make test   uses the official interpreter instead

.RECIPEPREFIX := >

CC      := gcc
CFLAGS  := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -O1 -I../codegen
BUILD   := build
VM_BIN  := $(BUILD)/ic26run

.DEFAULT_GOAL := all
.PHONY: all compiler test clean

all: compiler $(VM_BIN)

compiler:
> $(MAKE) --no-print-directory -C ../..

$(VM_BIN): ic26run.c ../codegen/ic26_vm.c ../codegen/ic26_vm.h
> mkdir -p $(BUILD)
> $(CC) $(CFLAGS) ic26run.c ../codegen/ic26_vm.c -o $@ -lm

test: all
> ./run_tests.sh $(if $(V),-v) $(T)

clean:
> rm -rf $(BUILD)

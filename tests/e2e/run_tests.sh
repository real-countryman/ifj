#!/usr/bin/env bash
# End-to-end input/output tests of the whole compiler (tests/e2e/cases).
#
# Every test is a group of .txt files with a common name in cases/<category>/:
#   NAME.src.txt   IFJ26 source, fed to the compiler on stdin
#   NAME.in.txt    stdin of the compiled program        (optional, default empty)
#   NAME.out.txt   expected stdout of the program       (optional, not compared if missing)
#   NAME.rc.txt    expected exit code                   (optional, default 0)
#
# Meaning of the expected exit code:
#   1-10, 99   the COMPILER must fail with exactly this code (lexical 1,
#              syntax 2, semantic 3-7 and 10, internal 99); nothing is run
#   otherwise  the compiler must succeed (0) and the INTERPRETER must end with
#              this code (0 = OK, 40 = runtime error from generated code,
#              5x = interpreter error, e.g. 57 integer division by zero)
#
# Usage:  ./run_tests.sh [-v] [filter]
#   -v      print the diff / stderr of failed tests
#   filter  run only tests whose path (category/NAME) contains this text
#
# Environment:
#   COMPILER=path   compiler binary       (default ../../build/main)
#   IC26INT=path    official interpreter  (default build/ic26run, built from
#                   ../codegen/ic26_vm.c)
#
# Artifacts of every test: build/out/<category>/NAME.{code,cerr,out,err}

set -u

HERE="$(cd "$(dirname "$0")" && pwd)"
COMPILER="${COMPILER:-$HERE/../../build/main}"
INTERP="${IC26INT:-$HERE/build/ic26run}"
OUT_DIR="$HERE/build/out"
TIMEOUT=5

verbose=0
filter=""
for arg in "$@"; do
  case "$arg" in
    -v) verbose=1 ;;
    *) filter="$arg" ;;
  esac
done

if [ -t 1 ]; then
  GREEN=$'\e[32m'; RED=$'\e[31m'; RESET=$'\e[0m'
else
  GREEN=""; RED=""; RESET=""
fi

for bin in "$COMPILER" "$INTERP"; do
  if [ ! -x "$bin" ]; then
    echo "missing executable: $bin (run make in tests/e2e)" >&2
    exit 2
  fi
done

is_compile_error() {
  case "$1" in
    1|2|3|4|5|6|7|8|9|10|99) return 0 ;;
    *) return 1 ;;
  esac
}

pass=0
fail=0
failed=()

while IFS= read -r src; do
  rel="${src#"$HERE"/cases/}"
  name="${rel%.src.txt}"
  case "$name" in *"$filter"*) ;; *) continue ;; esac

  base="${src%.src.txt}"
  art="$OUT_DIR/$name"
  mkdir -p "$(dirname "$art")"

  expected_rc=0
  [ -f "$base.rc.txt" ] && expected_rc="$(tr -d '[:space:]' < "$base.rc.txt")"
  input="$base.in.txt"
  [ -f "$input" ] || input=/dev/null

  timeout "$TIMEOUT" "$COMPILER" < "$src" > "$art.code" 2> "$art.cerr"
  compiler_rc=$?

  reason=""
  detail=""
  if is_compile_error "$expected_rc"; then
    if [ "$compiler_rc" -ne "$expected_rc" ]; then
      reason="compiler exit code $compiler_rc, expected $expected_rc"
      detail="$(head -c 2000 "$art.cerr")"
    fi
  elif [ "$compiler_rc" -ne 0 ]; then
    reason="compiler exit code $compiler_rc, expected 0"
    detail="$(head -c 2000 "$art.cerr")"
  else
    timeout "$TIMEOUT" "$INTERP" "$art.code" < "$input" > "$art.out" 2> "$art.err"
    run_rc=$?
    if [ "$run_rc" -ne "$expected_rc" ]; then
      reason="interpreter exit code $run_rc, expected $expected_rc"
      detail="$(head -c 2000 "$art.err")"
    fi
    if [ -f "$base.out.txt" ] && ! cmp -s "$art.out" "$base.out.txt"; then
      reason="${reason:+$reason; }stdout differs"
      detail="${detail:+$detail$'\n'}$(diff <(cat -A "$base.out.txt") <(cat -A "$art.out") | head -40)"
    fi
  fi

  if [ -z "$reason" ]; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    failed+=("$name")
    echo "${RED}FAIL${RESET} $name: $reason"
    if [ "$verbose" -eq 1 ] && [ -n "$detail" ]; then
      printf '%s\n' "$detail" | sed 's/^/    /'
    fi
  fi
done < <(find "$HERE/cases" -name '*.src.txt' | sort)

total=$((pass + fail))
if [ "$fail" -eq 0 ]; then
  echo "${GREEN}All $total tests passed${RESET}"
  exit 0
fi
echo "${RED}$fail of $total tests failed${RESET} (artifacts in build/out, -v for details)"
exit 1

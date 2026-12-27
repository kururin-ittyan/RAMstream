#!/usr/bin/env bash
# RAMstream host tests (verification layer 1: host only, no Arduino core,
# no hardware). Also checks that capacity 0 is rejected at compile time.
set -euo pipefail
cd "$(dirname "$0")/.."
CXX="${CXX:-g++}"
CXXFLAGS="-std=c++11 -Wall -Wextra -Werror -O1 -Isrc"
if [ "${RAMSTREAM_SANITIZE:-0}" = "1" ]; then
  CXXFLAGS="$CXXFLAGS -fsanitize=address,undefined -fno-sanitize-recover=all"
fi
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
"$CXX" $CXXFLAGS tests/host_test.cpp -o "$OUT/host_test"
"$OUT/host_test"
# Compile-failure check: capacity 0 must be rejected by static_assert.
if "$CXX" $CXXFLAGS -c tests/compile_fail/capacity_zero.cpp -o "$OUT/capacity_zero.o" 2>"$OUT/capacity_zero.log"; then
  echo "FAIL: tests/compile_fail/capacity_zero.cpp compiled but must not" >&2
  exit 1
fi
echo "compile-fail check passed: capacity_zero.cpp rejected"

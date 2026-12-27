#!/usr/bin/env bash
# Plays the test discs of bodyjar's tools/test-discs through the libvlc linux/build.sh built, so run that first.
#
#   linux/test.sh <folder with the .iso files>
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${KOBVLC_WORK:-$ROOT/work}"
LIB="$WORK/linux/pkg/lib"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

for test in top-menu-test menu-picture-test pause-test streams-test; do
  cc -std=gnu11 -O2 -Wall -Wextra -Werror -I"$WORK/linux/stage/opt/kobvlc/include" \
    "$ROOT/linux/$test.c" -L"$LIB" -lvlc -lvlccore -o "$OUT/$test"
  # The package has libvlc under one name, without its soname's number.
  LD_LIBRARY_PATH="$LIB" LD_PRELOAD="$LIB/libvlc.so" "$OUT/$test" "$1"
done

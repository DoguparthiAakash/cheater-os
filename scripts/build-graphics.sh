#!/bin/bash
# Build the Cheater Graphics renderer objects (cgfx + 8x16 font).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/graphics"
INC="$ROOT/libraries/libcheater/include"
CC="${CC:-$(xcrun -find clang)}"

mkdir -p "$OUT"

CFLAGS=(-target x86_64-apple-macos11 -nostdlib -ffreestanding
        -fno-stack-protector -fno-builtin -fno-common
        -O2 -Wall -Wextra -Wno-unused-parameter
        -I"$INC" -I"$ROOT/graphics/renderer" -I"$ROOT/graphics/fonts")

echo "Building Cheater Graphics (cgfx software renderer)"
if [ ! -f "$OUT/cgfx.o" ] || [ "$ROOT/graphics/renderer/cgfx.c" -nt "$OUT/cgfx.o" ] ||
   [ "$ROOT/graphics/renderer/cgfx.h" -nt "$OUT/cgfx.o" ]; then
    "$CC" "${CFLAGS[@]}" -c "$ROOT/graphics/renderer/cgfx.c" -o "$OUT/cgfx.o"
fi
if [ ! -f "$OUT/iso_font.o" ] || [ "$ROOT/graphics/fonts/iso_font.c" -nt "$OUT/iso_font.o" ] ||
   [ "$ROOT/graphics/fonts/iso_font.h" -nt "$OUT/iso_font.o" ]; then
    "$CC" "${CFLAGS[@]}" -c "$ROOT/graphics/fonts/iso_font.c" -o "$OUT/iso_font.o"
fi
echo "  built $OUT/cgfx.o $OUT/iso_font.o"

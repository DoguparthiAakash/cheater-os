#!/bin/bash
# Build the Cheater Graphics renderer objects (cgfx, Inter atlas, 8x16 font).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/graphics"
TOOLS="$ROOT/build/tools"
INC="$ROOT/libraries/libcheater/include"
CC="${CC:-$(xcrun -find clang)}"

mkdir -p "$OUT" "$TOOLS"

CFLAGS=(-target x86_64-apple-macos11 -nostdlib -ffreestanding
        -fno-stack-protector -fno-builtin -fno-common
        -O2 -Wall -Wextra -Wno-unused-parameter
        -I"$INC" -I"$ROOT/graphics/renderer" -I"$ROOT/graphics/fonts")

echo "Building Cheater Graphics (cgfx software renderer)"

# The default UI font atlas is generated from the bundled OFL Inter font by a
# build-host CoreText tool; only the resulting C tables are linked into the OS.
ATLAS_SRC="$ROOT/assets/fonts/Inter.ttf"
ATLAS_C="$OUT/velocity_font.c"
TOOL="$TOOLS/font2atlas"
if [ ! -x "$TOOL" ] || [ "$ROOT/scripts/font2atlas.m" -nt "$TOOL" ]; then
    "$CC" -fobjc-arc -O2 -Wall -Wextra \
        -framework Foundation -framework CoreText -framework CoreGraphics \
        "$ROOT/scripts/font2atlas.m" -o "$TOOL"
fi
if [ ! -f "$ATLAS_C" ] || [ "$TOOL" -nt "$ATLAS_C" ] ||
   [ "$ATLAS_SRC" -nt "$ATLAS_C" ] || [ "$ROOT/graphics/fonts/font_atlas.h" -nt "$ATLAS_C" ]; then
    "$TOOL" "$ATLAS_SRC" "$ATLAS_C"
fi

if [ ! -f "$OUT/cgfx.o" ] || [ "$ROOT/graphics/renderer/cgfx.c" -nt "$OUT/cgfx.o" ] ||
   [ "$ROOT/graphics/renderer/cgfx.h" -nt "$OUT/cgfx.o" ] ||
   [ "$ROOT/graphics/fonts/font_atlas.h" -nt "$OUT/cgfx.o" ]; then
    "$CC" "${CFLAGS[@]}" -c "$ROOT/graphics/renderer/cgfx.c" -o "$OUT/cgfx.o"
fi
if [ ! -f "$OUT/velocity_font.o" ] || [ "$ATLAS_C" -nt "$OUT/velocity_font.o" ] ||
   [ "$ROOT/graphics/fonts/font_atlas.h" -nt "$OUT/velocity_font.o" ]; then
    "$CC" "${CFLAGS[@]}" -c "$ATLAS_C" -o "$OUT/velocity_font.o"
fi
if [ ! -f "$OUT/iso_font.o" ] || [ "$ROOT/graphics/fonts/iso_font.c" -nt "$OUT/iso_font.o" ] ||
   [ "$ROOT/graphics/fonts/iso_font.h" -nt "$OUT/iso_font.o" ]; then
    "$CC" "${CFLAGS[@]}" -c "$ROOT/graphics/fonts/iso_font.c" -o "$OUT/iso_font.o"
fi
echo "  built $OUT/cgfx.o $OUT/velocity_font.o $OUT/iso_font.o"

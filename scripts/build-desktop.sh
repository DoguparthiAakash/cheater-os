#!/bin/bash
# Build the Velocity desktop compositor (static Mach-O) and its CRI assets.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/userspace"
OBJ="$OUT/obj"
BIN="$OUT/bin"
INC="$ROOT/libraries/libcheater/include"
DESK="$ROOT/desktop/velocity"
GRAPHICS="$ROOT/build/graphics"
CC="${CC:-$(xcrun -find clang)}"
LD="${LD:-$(xcrun -find ld)}"

mkdir -p "$OBJ" "$BIN" "$GRAPHICS"

# The graphics renderer objects and libcheater crt/runtime are prerequisites.
# Rebuild the renderer if it is missing or any of its sources changed.
if [ ! -f "$GRAPHICS/cgfx.o" ] || [ ! -f "$GRAPHICS/velocity_font.o" ] ||
   [ ! -f "$GRAPHICS/iso_font.o" ] ||
   [ "$ROOT/graphics/renderer/cgfx.c" -nt "$GRAPHICS/cgfx.o" ] ||
   [ "$ROOT/graphics/renderer/cgfx.h" -nt "$GRAPHICS/cgfx.o" ] ||
   [ "$ROOT/graphics/fonts/font_atlas.h" -nt "$GRAPHICS/cgfx.o" ] ||
   [ "$ROOT/graphics/fonts/font_atlas.h" -nt "$GRAPHICS/velocity_font.o" ] ||
   [ "$ROOT/assets/fonts/Inter.ttf" -nt "$GRAPHICS/velocity_font.c" ] ||
   [ "$ROOT/graphics/fonts/iso_font.c" -nt "$GRAPHICS/iso_font.o" ] ||
   [ "$ROOT/graphics/fonts/iso_font.h" -nt "$GRAPHICS/iso_font.o" ]; then
    bash "$ROOT/scripts/build-graphics.sh"
fi
if [ ! -f "$OBJ/crt0.o" ] || [ ! -f "$OBJ/runtime.o" ]; then
    bash "$ROOT/scripts/build-userspace.sh"
fi

echo "Generating Velocity CRI assets"
python3 "$ROOT/scripts/mkassets.py" --root "$ROOT" --src-root "$ROOT" \
    --out "$ROOT/build/assets"

CFLAGS=(-target x86_64-apple-macos11 -nostdlib -ffreestanding
        -fno-stack-protector -fno-builtin -fno-common
        -O2 -Wall -Wextra -Wno-unused-parameter
        -I"$INC" -I"$ROOT/graphics/renderer" -I"$DESK")

echo "Building Velocity desktop (static Mach-O)"
OBJECTS=()
for src in main.c window.c render.c terminal.c apps.c format.c; do
    name="${src%.c}"
    echo "  CC  velocity/$src"
    "$CC" "${CFLAGS[@]}" -c "$DESK/$src" -o "$OBJ/velocity-$name.o"
    OBJECTS+=("$OBJ/velocity-$name.o")
done

echo "  LD  velocityd"
"$LD" -arch x86_64 -platform_version macos 11.0 11.0 \
    -static -e _start \
    "$OBJ/crt0.o" "$OBJ/runtime.o" \
    "${OBJECTS[@]}" "$GRAPHICS/cgfx.o" "$GRAPHICS/velocity_font.o" "$GRAPHICS/iso_font.o" \
    -o "$BIN/velocityd"

file "$BIN/velocityd"
ls -lh "$BIN/velocityd" "$ROOT/build/assets"/*.cri

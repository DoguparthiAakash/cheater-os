#!/bin/bash
# Build the first Cheater OS userspace generation as static Mach-O binaries.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/userspace"
OBJ="$OUT/obj"
BIN="$OUT/bin"
INC="$ROOT/libraries/libcheater/include"
CC="${CC:-$(xcrun -find clang)}"
LD="${LD:-$(xcrun -find ld)}"

mkdir -p "$OBJ" "$BIN"

CFLAGS=(-target x86_64-apple-macos11 -nostdlib -ffreestanding
        -fno-stack-protector -fno-builtin -fno-common
        -O2 -Wall -Wextra -Wno-unused-parameter
        -I"$INC")

echo "Building Cheater userspace (static Mach-O)"

"$CC" -target x86_64-apple-macos11 -c "$ROOT/libraries/libcheater/crt0.S" -o "$OBJ/crt0.o"
"$CC" "${CFLAGS[@]}" -c "$ROOT/libraries/libcheater/runtime.c" -o "$OBJ/runtime.o"

build_program() {
    local name="$1" src="$2"
    echo "  CC  $name"
    "$CC" "${CFLAGS[@]}" -c "$src" -o "$OBJ/$name.o"
    "$LD" -arch x86_64 -platform_version macos 11.0 11.0 \
        -static -e _start "$OBJ/crt0.o" "$OBJ/runtime.o" "$OBJ/$name.o" -o "$BIN/$name"
}

build_program cheater-init  "$ROOT/userspace/init/init.c"
build_program csh-cheater   "$ROOT/userspace/shell/shell.c"
build_program cheaterfetch  "$ROOT/userspace/cheaterfetch/cheaterfetch.c"

echo "Userspace binaries:"
file "$BIN"/*

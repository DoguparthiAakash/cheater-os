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

# mockfs exposes only /sbin/launchd (PID 1); link a shell into it instead of
# depending on /bin/csh-cheater being present on that minimal root filesystem.
"$CC" "${CFLAGS[@]}" -Dmain=cheater_shell_main -c "$ROOT/userspace/shell/shell.c" -o "$OBJ/rescue-shell.o"
"$CC" "${CFLAGS[@]}" -c "$ROOT/userspace/init/init.c" -o "$OBJ/cheater-init.o"
"$LD" -arch x86_64 -platform_version macos 11.0 11.0 \
    -static -e _start "$OBJ/crt0.o" "$OBJ/cheater-init.o" "$OBJ/rescue-shell.o" -o "$BIN/cheater-init"
build_program csh-cheater   "$ROOT/userspace/shell/shell.c"
build_program cheaterfetch  "$ROOT/userspace/cheaterfetch/cheaterfetch.c"

echo "Userspace binaries:"
file "$BIN"/*

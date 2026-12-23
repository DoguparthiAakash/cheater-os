#!/bin/bash
# Build the Cheater .capp runtime utility and package the sample Hello app.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/userspace"
OBJ="$OUT/obj"
BIN="$OUT/bin"
APPS="$ROOT/build/apps"
INC="$ROOT/libraries/libcheater/include"
CC="${CC:-$(xcrun -find clang)}"
LD="${LD:-$(xcrun -find ld)}"

if [ ! -f "$OBJ/crt0.o" ] || [ ! -f "$OBJ/runtime.o" ]; then
    bash "$ROOT/scripts/build-userspace.sh" >/dev/null
fi
if [ ! -f "$ROOT/build/assets/icon-terminal-64.cri" ]; then
    bash "$ROOT/scripts/build-desktop.sh" >/dev/null
fi
mkdir -p "$OBJ" "$BIN" "$APPS"

CFLAGS=(-target x86_64-apple-macos11 -nostdlib -ffreestanding
        -fno-stack-protector -fno-builtin -fno-common
        -O2 -Wall -Wextra -Wno-unused-parameter
        -I"$INC")

link_program() {
    local name="$1" obj="$2"
    "$LD" -arch x86_64 -platform_version macos 11.0 11.0 \
        -static -e _start "$OBJ/crt0.o" "$OBJ/runtime.o" "$obj" -o "$BIN/$name"
}

echo "Building Cheater app bundle runtime (capp)"
"$CC" "${CFLAGS[@]}" -c "$ROOT/userspace/capp/capp.c" -o "$OBJ/capp.o"
link_program capp "$OBJ/capp.o"

echo "Building sample application Hello.capp"
"$CC" "${CFLAGS[@]}" -c "$ROOT/userspace/apps/hello.c" -o "$OBJ/hello-app.o"
link_program hello "$OBJ/hello-app.o"

python3 "$ROOT/scripts/mkcapp.py" pack \
    --exec "$BIN/hello" \
    --name "Hello" \
    --identifier "os.cheater.hello" \
    --version "1.0.0" \
    --out "$APPS/Hello.capp" \
    --icon "$ROOT/build/assets/icon-terminal-64.cri" \
    --description "Cheater OS sample application bundle"
python3 "$ROOT/scripts/mkcapp.py" check "$APPS/Hello.capp"

file "$BIN/capp" "$BIN/hello"

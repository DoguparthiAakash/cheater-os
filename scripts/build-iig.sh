#!/bin/bash
# Build the PureDarwin iig compatibility tool with the host toolchain.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/upstream/iig-tools"
OUT="$ROOT/build/toolchain/bin/iig"
SDK="$(xcrun --show-sdk-path)"
CXX="$(xcrun -find clang++)"

if [ ! -d "$SRC" ]; then
    echo "error: $SRC missing. Run: make fetch" >&2
    exit 1
fi

mkdir -p "$(dirname "$OUT")"
echo "Building iig from PureDarwin iig-tools"
"$CXX" -isysroot "$SDK" -stdlib=libc++ \
    -nostdinc++ -isystem "$SDK/usr/include/c++/v1" \
    -std=c++17 -O2 -Wall \
    -I"$SRC/include" \
    "$SRC/src/main.cpp" "$SRC/src/parse.cpp" "$SRC/src/codegen.cpp" \
    -o "$OUT"

"$OUT" --help >/dev/null
echo "Built: $OUT"

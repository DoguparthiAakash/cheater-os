#!/bin/bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/velocity"
mkdir -p "$OUT"
python3 "$ROOT/scripts/gen-velocity-font.py" "$OUT/font-atlas.h"
cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -I"$OUT" -I"$ROOT/graphics/velocity" "$ROOT/graphics/velocity/velocity.c" \
    "$ROOT/tests/velocity-render-test.c" -o "$OUT/render-test"
"$OUT/render-test" "$OUT/host-preview.ppm"

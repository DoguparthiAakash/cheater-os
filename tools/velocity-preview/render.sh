#!/bin/bash
# Build and render host-side previews of the Velocity desktop (not part of OS).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/preview"
CC="${CC:-$(xcrun -find clang)}"
mkdir -p "$OUT"

if [ ! -f "$ROOT/build/assets/logo.cri" ] ||
   [ ! -f "$ROOT/build/assets/icon-files-48.cri" ] ||
   [ ! -f "$ROOT/build/assets/icon-menu-search-16.cri" ] ||
   [ ! -f "$ROOT/build/assets/icon-pref-software-30.cri" ] ||
   [ ! -f "$ROOT/build/assets/icon-window-close-12.cri" ]; then
    python3 "$ROOT/scripts/mkassets.py" --root "$ROOT" --out "$ROOT/build/assets" >/dev/null
fi

if [ ! -f "$ROOT/build/graphics/velocity_font.c" ]; then
    bash "$ROOT/scripts/build-graphics.sh" >/dev/null
fi

SRCS=(
    "$ROOT/tools/velocity-preview/main.c"
    "$ROOT/desktop/velocity/window.c"
    "$ROOT/desktop/velocity/render.c"
    "$ROOT/desktop/velocity/terminal.c"
    "$ROOT/desktop/velocity/apps.c"
    "$ROOT/desktop/velocity/format.c"
    "$ROOT/graphics/renderer/cgfx.c"
    "$ROOT/build/graphics/velocity_font.c"
    "$ROOT/graphics/fonts/iso_font.c"
)

# The preview's <cheater/syscall.h> must be found before libcheater's.
CFLAGS=(-O2 -Wall -Wextra -Wno-unused-parameter
        -isysroot "$(xcrun --show-sdk-path)"
        -I"$ROOT/tools/velocity-preview"
        -I"$ROOT/desktop/velocity"
        -I"$ROOT/libraries/libcheater/include"
        -I"$ROOT/graphics/renderer"
        -I"$ROOT/graphics/fonts")

"$CC" "${CFLAGS[@]}" "${SRCS[@]}" -o "$OUT/velocity-preview"

for sc in start terminal files settings settings_appearance \
          settings_wallpaper about welcome start_dock \
          wallpaper_lagoon wallpaper_dusk wallpaper_graphite; do
    ( cd "$ROOT" && "$OUT/velocity-preview" "$sc" "$OUT/$sc.ppm" >/dev/null )
    sips -s format png "$OUT/$sc.ppm" --out "$OUT/$sc.png" >/dev/null 2>&1
    echo "  $OUT/$sc.png"
done

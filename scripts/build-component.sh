#!/bin/bash
# Build or verify Cheater OS components (drivers, graphics, desktop).
#
#   drivers   verify the built-in framebuffer/input kernel driver (patch 0019)
#   graphics  build the cgfx software renderer and 8x16 bitmap font
#   desktop   build the Velocity desktop compositor and its CRI assets
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
COMPONENT="${1:-}"

case "$COMPONENT" in
    drivers|graphics|desktop) ;;
    *)
        echo "usage: $0 {drivers|graphics|desktop}" >&2
        exit 2
        ;;
esac

case "$COMPONENT" in
drivers)
    # /dev/fb0 and /dev/input0 are delivered as kernel patch 0019 and built
    # into the XNU kernel; this target checks that the patch is applied.
    echo "Checking Cheater display and input driver (kernel patch 0019)"
    PATCH="$ROOT/kernel/patches/0019-xnu-8020-cheater-fb-and-ps2-devices.patch"
    XNU="$ROOT/upstream/xnu-8020"
    [ -f "$PATCH" ] || { echo "error: missing $PATCH" >&2; exit 1; }
    [ -d "$XNU/.git" ] || { echo "error: XNU checkout missing at $XNU (run: make fetch)" >&2; exit 1; }
    if ! git -C "$XNU" apply --reverse --check "$PATCH" >/dev/null 2>&1; then
        echo "error: kernel patch 0019 is not applied; run 'make kernel' (or make configure)" >&2
        exit 1
    fi
    [ -f "$XNU/bsd/dev/cheater/cheater_gfx.c" ] || {
        echo "error: $XNU/bsd/dev/cheater/cheater_gfx.c is missing" >&2
        exit 1
    }
    echo "[ok]   $(basename "$PATCH") applied in upstream/xnu-8020"
    echo "  /dev/fb0 and /dev/input0 are built into the kernel; rebuild with: make kernel"
    ;;
graphics)
    bash "$ROOT/scripts/build-graphics.sh"
    ;;
desktop)
    bash "$ROOT/scripts/build-desktop.sh"
    ;;
esac

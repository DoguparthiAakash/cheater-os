#!/bin/bash
# Build optional Cheater OS components (drivers, graphics, desktop).
#
# These trees are intentionally empty in the first milestone.  The target
# reports that honestly instead of failing with a fake success.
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

DIR="$ROOT/$COMPONENT"
if [ -d "$DIR" ] && find "$DIR" -type f \( -name '*.c' -o -name '*.cpp' -o -name '*.cc' -o -name '*.S' \) | grep -q .; then
    echo "error: $COMPONENT sources exist but no build rules are defined yet." >&2
    echo "Add a Makefile or CMakeLists.txt under $COMPONENT and wire it here." >&2
    exit 1
fi

echo "No $COMPONENT sources yet; nothing to build."
echo "This target is a placeholder for the milestone described in docs/ROADMAP.md."

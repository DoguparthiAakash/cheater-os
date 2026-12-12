#!/bin/bash
# Apply the version-controlled XNU patches in order.  Idempotent: a patch that
# is already present is skipped.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
XNU="${XNU_DIR:-$ROOT/upstream/xnu-8020}"
PATCHES="$ROOT/kernel/patches"

if [ ! -d "$XNU/.git" ]; then
    echo "error: XNU checkout missing at $XNU (run: make fetch)" >&2
    exit 1
fi

shopt -s nullglob
files=("$PATCHES"/*.patch)
if [ ${#files[@]} -eq 0 ]; then
    echo "No patches found in $PATCHES"
    exit 0
fi

for p in "${files[@]}"; do
    name="$(basename "$p")"
    if git -C "$XNU" apply --reverse --check "$p" >/dev/null 2>&1; then
        echo "[ok]   $name (already applied)"
    elif git -C "$XNU" apply --check "$p" >/dev/null 2>&1; then
        git -C "$XNU" apply "$p"
        echo "[apply] $name"
    else
        echo "error: $name does not apply cleanly to $XNU" >&2
        echo "       The tree may have local edits. Inspect with: git -C $XNU status" >&2
        exit 1
    fi
done

echo "XNU patches applied."

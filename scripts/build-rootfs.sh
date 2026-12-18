#!/bin/bash
# Stage the Cheater OS userspace and build a raw HFS+ root filesystem image.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/userspace/bin"
STAGE="$ROOT/build/rootfs"
IMG="$ROOT/build/rootfs.img"
SIZE="${ROOTFS_SIZE:-64m}"

if [ ! -x "$BIN/cheater-init" ]; then
    echo "error: userspace not built (run: make userspace)" >&2
    exit 1
fi

rm -rf "$STAGE"
mkdir -p "$STAGE"/{sbin,bin,usr/bin,etc,dev,tmp,var,root,proc,system}

install -m 0755 "$BIN/cheater-init"  "$STAGE/sbin/cheater-init"
install -m 0755 "$BIN/csh-cheater"   "$STAGE/bin/csh-cheater"
install -m 0755 "$BIN/cheaterfetch"  "$STAGE/usr/bin/cheaterfetch"

# XNU's bsd_init looks for /sbin/launchd.  For the first userspace generation
# cheater-init takes that role directly; it is deliberately launchd-adjacent
# (PID 1, console setup, supervision) without pretending to implement launchd's
# private protocols.
ln -sf cheater-init "$STAGE/sbin/launchd"

cat > "$STAGE/etc/cheater-release" <<'EOF'
CHEATER_NAME="Cheater OS"
CHEATER_VERSION="0.1.0"
CHEATER_CODENAME="Velocity"
CHEATER_KERNEL="XNU 8020.140.41"
CHEATER_ARCH="x86_64"
CHEATER_BUILD="development"
EOF

cat > "$STAGE/etc/motd" <<'EOF'
Welcome to Cheater OS.
Engineered for Speed.
EOF

cat > "$STAGE/etc/fstab" <<'EOF'
# Cheater OS fstab. The root filesystem is supplied by the boot loader.
EOF

# A small rc file documents the intended boot flow.  cheater-init does not
# parse it yet; it exists so the layout is stable for the next generation.
cat > "$STAGE/etc/rc" <<'EOF'
# Cheater OS single-user startup (documentation placeholder).
# Future: mount devfs/procfs, start services, then launch the graphical session.
EOF

echo "Root filesystem staged at $STAGE"
echo "Files:"
find "$STAGE" -type f -o -type l | sed "s|$STAGE|  |"

# mockfs bring-up ramdisk: pack the staged root into a read-only CheaterFS
# archive.  XNU's extended mockfs parses this archive at mountroot time and
# exposes /sbin/launchd, /bin/csh-cheater, /usr/bin/cheaterfetch, /etc/* and
# the directory hierarchy (with /dev provided by the built-in devfs mountpoint).
MOCKFS_IMG="$ROOT/build/mockfs.img"
python3 "$ROOT/scripts/mkcheaterfs.py" "$STAGE" "$MOCKFS_IMG"

if [ "${SKIP_IMAGE:-0}" = "1" ]; then
    echo "SKIP_IMAGE=1: not creating $IMG"
    exit 0
fi

if ! command -v hdiutil >/dev/null 2>&1; then
    echo "warning: hdiutil not available; rootfs directory is ready but no image was built" >&2
    exit 0
fi

echo "Creating HFS+ image (${SIZE})"
rm -f "$IMG" "$IMG.dmg"
hdiutil create -fs HFS+ -layout NONE -format UDRW -size "$SIZE" \
    -volname Cheater -srcfolder "$STAGE" -ov "$IMG.dmg" >/dev/null
mv "$IMG.dmg" "$IMG"

echo "Root image: $IMG"
ls -lh "$IMG"
echo "mockfs payload: $MOCKFS_IMG (CheaterFS archive)"
ls -lh "$MOCKFS_IMG"

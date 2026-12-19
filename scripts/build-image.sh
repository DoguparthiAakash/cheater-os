#!/bin/bash
# Assemble a FAT EFI System Partition image for QEMU/OVMF.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE_DIR="$ROOT/build/image"
ESP_DIR="$IMAGE_DIR/esp"
ESP_IMG="$IMAGE_DIR/esp.img"
KERNEL="$ROOT/build/kernel/kernel.release"
LOADER="$ROOT/build/bootloader/BOOTX64.EFI"
ROOTFS="$ROOT/build/rootfs.img"
MOCKFS="$ROOT/build/mockfs.img"
SIZE="${ESP_SIZE:-128m}"

die() {
    echo "error: $*" >&2
    exit 1
}

[ -f "$KERNEL" ] || die "kernel missing; run 'make kernel' first"
[ -f "$LOADER" ] || die "bootloader missing; run 'make bootloader' first"
case "${RAMDISK_MODE:-auto}" in
    auto) if [ -f "$MOCKFS" ]; then RAMDISK="$MOCKFS"; else RAMDISK="$ROOTFS"; fi ;;
    mockfs) RAMDISK="$MOCKFS" ;;
    hfs) RAMDISK="$ROOTFS" ;;
    *) die "RAMDISK_MODE must be auto, mockfs or hfs" ;;
esac
[ -s "$RAMDISK" ] || die "selected ramdisk missing; run 'make rootfs' first"

rm -rf "$ESP_DIR"
mkdir -p "$ESP_DIR/EFI/BOOT"

cp "$LOADER" "$ESP_DIR/EFI/BOOT/BOOTX64.EFI"
cp "$KERNEL" "$ESP_DIR/EFI/BOOT/kernel"
# mockfs bring-up: boot the root device as a single Mach-O executable.
# The full HFS+ root image remains at build/rootfs.img for the HFS+ path.
cp "$RAMDISK" "$ESP_DIR/ramdisk.img"
echo "ramdisk.img payload: $(basename "$RAMDISK")"

# boot-args.txt is read by xnu-loader from \EFI\BOOT\boot-args.txt.
# Keep it separate from the kernel so boot options can be changed without
# rebuilding anything.
cat > "$ESP_DIR/EFI/BOOT/boot-args.txt" <<'EOF'
-v debug=0x8 keepsyms=1 serial=3
EOF

python3 "$ROOT/scripts/verify-image.py" --require-xnu --staging "$ESP_DIR"
echo "ESP staged at $ESP_DIR"
find "$ESP_DIR" -type f -exec ls -lh {} \; | awk '{print "  " $5 "  " $9}'

if [ "${SKIP_IMAGE:-0}" = "1" ]; then
    echo "SKIP_IMAGE=1: not creating $ESP_IMG"
    exit 0
fi

command -v hdiutil >/dev/null 2>&1 || die "hdiutil not available; cannot create FAT image"

echo "Creating FAT image (${SIZE})"
rm -f "$ESP_IMG" "$ESP_IMG.dmg"
# -layout NONE produces a raw FAT filesystem (a "superfloppy"), which the
# EDK2 FAT driver can mount directly.  UDRW keeps it writable but raw.
hdiutil create -fs MS-DOS -layout NONE -format UDRW -size "$SIZE" \
    -volname CHEATER -srcfolder "$ESP_DIR" -ov "$ESP_IMG.dmg" >/dev/null
mv "$ESP_IMG.dmg" "$ESP_IMG"

echo "ESP image: $ESP_IMG"
ls -lh "$ESP_IMG"
file "$ESP_IMG"

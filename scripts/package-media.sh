#!/bin/bash
# Build UEFI-only ISO + GPT disk and VirtualBox VDI images. Never accepts a block device as output.
set -euo pipefail
[ "$#" = 3 ] || { echo "usage: $0 STAGING OUTPUT_DIRECTORY BASENAME" >&2; exit 2; }
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
STAGE="$(cd "$1" && pwd)"
OUT="$2"
NAME="$3"
[[ "$NAME" =~ ^[a-zA-Z0-9_-]+$ ]] || exit 2
for t in mformat mcopy mdir sgdisk xorriso sha256sum qemu-img; do command -v "$t" >/dev/null || { echo "missing $t" >&2; exit 1; }; done
[ -s "$STAGE/EFI/BOOT/BOOTX64.EFI" ]
python3 - "$ROOT" "$STAGE" <<'PY'
import importlib.util, sys
from pathlib import Path
root, stage = map(Path, sys.argv[1:])
spec = importlib.util.spec_from_file_location('verify', root/'scripts/verify-image.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
module.validate_efi((stage/'EFI/BOOT/BOOTX64.EFI').read_bytes())
if any(p.is_symlink() for p in stage.rglob('*')):
    raise SystemExit('EFI staging must contain no symlinks')
PY
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
TMP="$(mktemp -d "$OUT/.media.XXXXXXXX")"
trap 'rm -rf "$TMP"' EXIT
ESP="$TMP/esp.img"
# 30 MiB avoids exceeding the El Torito 16-bit sector-count field.
SECTORS=61440
truncate -s $((SECTORS*512)) "$ESP"
mformat -i "$ESP" -T "$SECTORS" -v CHEATER ::
mcopy -s -i "$ESP" "$STAGE"/* ::/
mdir -i "$ESP" ::/EFI/BOOT

DISK="$TMP/$NAME.img"
START=2048
truncate -s $(((START+SECTORS+2048)*512)) "$DISK"
sgdisk --clear --new=1:$START:$((START+SECTORS-1)) --typecode=1:ef00 --change-name=1:CHEATER "$DISK"
dd if="$ESP" of="$DISK" bs=512 seek="$START" conv=notrunc status=none
sgdisk -v "$DISK"
mcopy -i "$DISK@@$((START*512))" ::/EFI/BOOT/BOOTX64.EFI "$TMP/check.efi"
cmp "$TMP/check.efi" "$STAGE/EFI/BOOT/BOOTX64.EFI"

# A format-native VirtualBox hard disk avoids optical El Torito detection.
# Validate that conversion preserved the complete GPT disk byte-for-byte.
qemu-img convert -f raw -O vdi "$DISK" "$TMP/$NAME.vdi"
qemu-img compare -f raw -F vdi "$DISK" "$TMP/$NAME.vdi"

mkdir "$TMP/iso"
# Expose the standard fallback path in the ISO filesystem too, for firmware
# that enumerates the optical filesystem rather than the embedded FAT ESP.
cp -R "$STAGE"/. "$TMP/iso/"
cp "$ESP" "$TMP/iso/esp.img"
xorriso -as mkisofs -R -J -V CHEATER -e esp.img -no-emul-boot -o "$TMP/$NAME.iso" "$TMP/iso"
xorriso -indev "$TMP/$NAME.iso" -report_el_torito plain
xorriso -osirrox on -indev "$TMP/$NAME.iso" -extract /esp.img "$TMP/check.iso.esp"
cmp "$ESP" "$TMP/check.iso.esp"
xorriso -osirrox on -indev "$TMP/$NAME.iso" -extract /EFI/BOOT/BOOTX64.EFI "$TMP/check.iso.efi"
cmp "$STAGE/EFI/BOOT/BOOTX64.EFI" "$TMP/check.iso.efi"
for ext in iso img vdi; do
    # Reject preexisting symlinks, special files, or directories.
    target="$OUT/$NAME.$ext"
    if [ -e "$target" ] || [ -L "$target" ]; then
        [ -f "$target" ] && [ ! -L "$target" ] || exit 1
    fi
    mv -f "$TMP/$NAME.$ext" "$target"
done
(cd "$OUT" && sha256sum "$NAME.iso" "$NAME.img" "$NAME.vdi" > SHA256SUMS.txt)
ls -lh "$OUT"

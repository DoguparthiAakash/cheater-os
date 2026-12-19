#!/bin/bash
# Build a bootable UEFI ISO 9660 image for VirtualBox and QEMU/OVMF.
#
# The ISO contains:
#   - an ISO 9660/Joliet tree with the ESP payload and README.TXT;
#   - an El Torito EFI System Partition image (FAT16, <= 32 MiB so the
#     catalog's 16-bit sector count can describe it) holding
#     EFI/BOOT/BOOTX64.EFI, EFI/BOOT/kernel, EFI/BOOT/boot-args.txt and
#     ramdisk.img;
#   - a Boot Record + catalog whose validation entry is platform 0xEF (EFI)
#     and whose bootable initial/default entry (no emulation) points at the
#     FAT image with its size in 512-byte sectors.
#
# VirtualBox: enable EFI (disable Secure Boot), give the VM >= 2048 MB RAM and
# 1 CPU, attach build/image/cheater-os.iso to the optical drive and boot from
# it. Use the "Other/Unknown (64-bit)" guest type; VMSVGA graphics is fine.
# The ISO is EFI-only: it is not a PC-BIOS (legacy) boot disc.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE_DIR="$ROOT/build/image"
ESP_DIR="$IMAGE_DIR/esp"
TREE="$IMAGE_DIR/iso-tree"
BOOT_IMG="$IMAGE_DIR/iso-esp.img"
ISO="$IMAGE_DIR/cheater-os.iso"
BOOT_IMG_SIZE="${ISO_ESP_SIZE:-28m}"

die() {
    echo "error: $*" >&2
    exit 1
}

[ -d "$ESP_DIR/EFI/BOOT" ] || die "staged ESP missing; run 'make image' first"
for f in \
    "$ESP_DIR/EFI/BOOT/BOOTX64.EFI" \
    "$ESP_DIR/EFI/BOOT/kernel" \
    "$ESP_DIR/EFI/BOOT/boot-args.txt" \
    "$ESP_DIR/ramdisk.img"; do
    [ -f "$f" ] || die "missing $f; run 'make image' first"
done

echo "==> stage ISO filesystem tree"
rm -rf "$TREE"
mkdir -p "$TREE"
cp -R "$ESP_DIR/." "$TREE/"
cat > "$TREE/README.TXT" <<'EOF'
Cheater OS 0.1.0 - Velocity Desktop ISO
=======================================

This is an independent UEFI-bootable ISO for Cheater OS (XNU 8020.140.41).
The El Torito EFI System Partition image carries EFI/BOOT/BOOTX64.EFI, the
Cheater kernel, boot-args.txt and ramdisk.img (the read-only CheaterFS root
with cheater-init, csh-cheater, cheaterfetch, velocityd and its CRI assets).

VirtualBox setup
----------------
1. Create a VM with type "Other/Unknown (64-bit)".
2. System > Motherboard: enable EFI, give the VM at least 2048 MB RAM and
   1 CPU (SMP is not supported yet). Disable Secure Boot if shown.
3. Storage: attach this ISO to the virtual optical drive; boot order put
   Optical before Hard Disk.
4. Display: VMSVGA with 2D/3D acceleration off is fine. The desktop adapts
   to any 32-bit GOP framebuffer up to 1280x800 (1280x800 is the QEMU target).
5. Start the VM. PS/2 keyboard and mouse are polled; click inside the VM to
   capture input. This ISO is EFI-only; legacy BIOS boot will not work.

VirtualBox VBoxManage equivalent (run from the repository root)
------------------------------------------------------------------------
  VBoxManage createvm --name "Cheater OS" --ostype Other_64 --register
  VBoxManage modifyvm "Cheater OS" --firmware efi --memory 2048 --cpus 1 \
      --vram 16 --graphicscontroller vmsvga --accelerate3d off \
      --boot1 dvd --boot2 none --boot3 none --boot4 none --nic1 none
  VBoxManage storagectl "Cheater OS" --name IDE --add ide --controller PIIX4
  VBoxManage storageattach "Cheater OS" --storagectl IDE --port 1 \
      --device 0 --type dvddrive --medium "$PWD/build/image/cheater-os.iso"
  VBoxManage startvm "Cheater OS"
  # Later: VBoxManage unregistervm "Cheater OS" --delete

QEMU/OVMF test
--------------
  cp "$QEMU_SHARE/edk2-i386-vars.fd" /tmp/ovmf-vars.fd   # fresh NVRAM copy
  qemu-system-x86_64 -machine q35 -m 2048 -smp 1 -cpu Haswell \
    -drive if=pflash,format=raw,readonly=on,file="$QEMU_SHARE/edk2-x86_64-code.fd" \
    -drive if=pflash,format=raw,file=/tmp/ovmf-vars.fd \
    -cdrom cheater-os.iso -boot d -display none -serial stdio -no-reboot

1 CPU is required because the current platform expert does not start APs.
For serial diagnostics, attach COM1 in VirtualBox at 115200 baud.
EOF

echo "==> create El Torito EFI System Partition image ($BOOT_IMG_SIZE, FAT16)"
[ -f "$BOOT_IMG" ] && rm -f "$BOOT_IMG"
command -v hdiutil >/dev/null 2>&1 || die "hdiutil not available; cannot create FAT image"
rm -f "$BOOT_IMG.dmg"
hdiutil create -fs MS-DOS -layout NONE -format UDRW -size "$BOOT_IMG_SIZE" \
    -volname CHEATER -srcfolder "$ESP_DIR" -ov "$BOOT_IMG.dmg" >/dev/null
mv "$BOOT_IMG.dmg" "$BOOT_IMG"

echo "==> build ISO 9660 + Joliet + El Torito image"
python3 "$ROOT/scripts/mkiso.py" \
    --tree "$TREE" \
    --boot-image "$BOOT_IMG" \
    --out "$ISO"

echo "ISO image: $ISO"
ls -lh "$ISO" "$BOOT_IMG"
file "$ISO"

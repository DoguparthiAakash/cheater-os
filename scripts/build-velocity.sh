#!/bin/bash
# Linux x86_64 only: pinned GNU-EFI plus original native desktop renderer.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/upstream/gnu-efi"
OUT="$ROOT/build/velocity"
OBJ="$OUT/gnu-efi"
[ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] || { echo 'Velocity EFI build needs Linux x86_64' >&2; exit 1; }
[ -d "$SRC/inc" ] || { echo 'Run python3 scripts/fetch.py --component gnu_efi first' >&2; exit 1; }
mkdir -p "$OUT/esp/EFI/BOOT"
python3 "$ROOT/scripts/gen-velocity-font.py" "$OUT/font-atlas.h"
make -C "$SRC" ARCH=x86_64 OBJDIR="$OBJ" HOSTCC=gcc CC=gcc NO_GLIBC=1 \
    CFLAGS='-fshort-wchar -fno-stack-protector' -j"${JOBS:-4}" lib gnuefi > "$OUT/gnu-efi.log" 2>&1 || { tail -50 "$OUT/gnu-efi.log" >&2; exit 1; }
CFLAGS=(-std=c11 -O2 -Wall -Wextra -Werror -ffreestanding -fPIC -fno-builtin -fno-stack-protector -fshort-wchar -mno-red-zone -mno-avx -maccumulate-outgoing-args -DGNU_EFI_USE_MS_ABI)
INCLUDES=(-I"$SRC/inc" -I"$SRC/inc/x86_64" -I"$ROOT/graphics/velocity" -I"$OUT")
gcc "${CFLAGS[@]}" "${INCLUDES[@]}" -c "$ROOT/graphics/velocity/velocity.c" -o "$OUT/velocity.o"
gcc "${CFLAGS[@]}" "${INCLUDES[@]}" -c "$ROOT/desktop/velocity/uefi.c" -o "$OUT/uefi.o"
ld -nostdlib -znocombreloc -T "$SRC/gnuefi/elf_x86_64_efi.lds" -shared -Bsymbolic \
    "$OBJ/gnuefi/crt0-efi-x86_64.o" "$OUT/uefi.o" "$OUT/velocity.o" \
    -L"$OBJ/lib" -L"$OBJ/gnuefi" -lefi -lgnuefi -o "$OUT/velocity.so"
# Use the pinned GNU-EFI Make.rules section list. ELF hash tables live at
# RVA zero and must not become PE sections overlapping the image headers.
objcopy -j .text -j .sdata -j .data -j .dynamic -j .rodata -j .rel \
    -j .rela -j '.rel.*' -j '.rela.*' -j '.rel*' -j '.rela*' -j .areloc -j .reloc \
    -O efi-app-x86_64 "$OUT/velocity.so" "$OUT/esp/EFI/BOOT/BOOTX64.EFI"
file "$OUT/esp/EFI/BOOT/BOOTX64.EFI"

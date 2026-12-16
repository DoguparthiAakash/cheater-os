#!/bin/bash
# Boot the Cheater OS image under QEMU with OVMF/EDK2 firmware.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MODE="${1:-run}"
LOGS="$ROOT/build/logs"
IMAGE="$ROOT/build/image/esp.img"
VARS="$ROOT/build/image/OVMF_VARS.fd"
LOG="$LOGS/qemu-serial.log"

die() {
    echo "error: $*" >&2
    exit 1
}

QEMU="${QEMU:-}"
if [ -z "$QEMU" ]; then
    QEMU="$(command -v qemu-system-x86_64 || true)"
fi
[ -n "$QEMU" ] && [ -x "$QEMU" ] || die "qemu-system-x86_64 not found (install QEMU first)"

# Locate the EDK2 firmware shipped with QEMU.
QEMU_SHARE=""
for p in /usr/local/share/qemu /opt/homebrew/share/qemu \
         /usr/local/Cellar/qemu/*/share/qemu /opt/homebrew/Cellar/qemu/*/share/qemu; do
    if [ -f "$p/edk2-x86_64-code.fd" ]; then
        QEMU_SHARE="$p"
        break
    fi
done
[ -n "$QEMU_SHARE" ] || die "edk2-x86_64-code.fd not found; install QEMU with EDK2 firmware"

CODE="$QEMU_SHARE/edk2-x86_64-code.fd"
[ -f "$IMAGE" ] || die "ESP image missing; run 'make image' first"

mkdir -p "$LOGS" "$ROOT/build/image"
if [ ! -f "$VARS" ]; then
    VARS_SRC="$QEMU_SHARE/edk2-i386-vars.fd"
    [ -f "$VARS_SRC" ] || die "edk2-i386-vars.fd not found"
    cp "$VARS_SRC" "$VARS"
fi

ARGS=(
    -machine q35
    -m 2048
    # XNU starts secondary CPUs through the platform expert's ACPI/MADT
    # driver.  CheaterPlatformExpert is a bring-up stub and does not bring
    # APs up yet, so ml_wait_max_cpus() would wait forever with SMP > 1.
    # Override with QEMU_SMP once AP startup is implemented.
    -smp "${QEMU_SMP:-1}"
    # XNU's Skylake code path divides by CPUID leaf 0x15's TSC divisor,
    # which QEMU/TCG leaves at zero.  Haswell takes the generic path, where
    # patch 0004 supplies a fallback bus ratio.  Override with QEMU_CPU.
    -cpu "${QEMU_CPU:-Haswell}"
    -drive "if=pflash,format=raw,readonly=on,file=$CODE"
    -drive "if=pflash,format=raw,file=$VARS"
    -drive "format=raw,file=$IMAGE"
    -display none
    -serial stdio
    -no-reboot
    -d guest_errors
)

if [ "$MODE" = "debug" ]; then
    ARGS+=(-s -S)
    echo "QEMU stopped; connect a GDB client to localhost:1234."
fi

echo "Booting Cheater OS in QEMU"
echo "  firmware: $CODE"
echo "  vars:     $VARS"
echo "  disk:     $IMAGE"
echo "  serial log: $LOG"
echo

set -o pipefail
"$QEMU" "${ARGS[@]}" 2>&1 | tee -a "$LOG"

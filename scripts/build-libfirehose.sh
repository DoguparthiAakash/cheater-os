#!/bin/bash
# Build libfirehose_kernel.a for XNU from Apple's open-source libdispatch.
#
# XNU's kernel links against -lfirehose_kernel, which Apple normally provides
# in the KDK as $(SDKROOT)/usr/local/lib/kernel/libfirehose_kernel.a.  The
# source for that library is Apple's libdispatch (Apache-2.0); it is not part
# of the XNU tarball.  We build it from pinned upstream source so the Cheater
# kernel can be EAL: Everything from actual source.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
XNU="$ROOT/upstream/xnu-8020"
LDISP="$ROOT/upstream/libdispatch"
LPLAT="$ROOT/upstream/libplatform"
SDK="$ROOT/build/sdk-real"
OUT="$ROOT/build/toolchain/lib"
CC="${CC:-$(xcrun -find clang)}"

for d in "$XNU" "$LDISP" "$LPLAT" "$SDK"; do
    if [ ! -d "$d" ]; then
        echo "error: missing $d (run: make fetch && make toolchain)" >&2
        exit 1
    fi
done

mkdir -p "$OUT" "$SDK/usr/local/lib/kernel" "$SDK/usr/local/include/kernel/os"

echo "Building libfirehose_kernel.a from libdispatch"

# The define set mirrors XNU's RELEASE x86_64 compile flags closely enough for
# this single kernel-side source file.  Feature defines that libdispatch does
# not use are omitted; the ones that affect kernel headers are kept.
"$CC" -c -g -nostdinc \
    -ferror-limit=10000 -fno-builtin -fno-common -ftrivial-auto-var-init=zero \
    -fsigned-bitfields -fmerge-all-constants -fno-c++-static-destructors \
    -arch x86_64 -Dx86_64 -DX86_64 -D__X86_64__ -DLP64 -DPAGE_SIZE_FIXED \
    -mkernel -msoft-float -DKERNEL_BASE_OFFSET=0x100000 -O2 \
    -DXNU_TARGET_OS_OSX -DPLATFORM_MacOSX -DAPPLE \
    -DKERNEL -DKERNEL_PRIVATE -DXNU_KERNEL_PRIVATE -DPRIVATE \
    -D__MACHO__=1 -Dvolatile=__volatile \
    -DINET -DMACH -DSOCKETS -DPF -DNECP \
    -DIOKIT -DIOKITCPP -DLIBKERN_KERNEL_PRIVATE \
    -DDISPATCH_USE_DTRACE=0 \
    -DOS_ATOMIC_CONFIG_MEMORY_ORDER_DEPENDENCY=1 \
    -DOS_ATOMIC_CONFIG_STARVATION_FREE_ONLY=0 \
    -Wno-packed -Wno-pre-c11-compat -Wno-declaration-after-statement \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/libkern" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/osfmk" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/bsd" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/iokit" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/pexpert" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/security" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/san" \
    -I"$XNU/BUILD/obj/EXPORT_HDRS/libsa" \
    -I"$XNU/EXTERNAL_HEADERS" \
    -I"$SDK/usr/local/include/kernel" \
    -I"$LDISP" -I"$LDISP/os" -I"$LDISP/src" \
    -I"$LDISP/src/firehose" \
    -I"$LPLAT/private/os" \
    -I"$XNU/libkern/firehose" \
    -o "$OUT/firehose_buffer.o" \
    "$LDISP/src/firehose/firehose_buffer.c"

rm -f "$SDK/usr/local/lib/kernel/libfirehose_kernel.a"
ar rcs "$SDK/usr/local/lib/kernel/libfirehose_kernel.a" "$OUT/firehose_buffer.o"

# XNU includes <os/firehose_buffer_private.h> from the SDK's kernel private
# header directory.  Apple's installed copy is preprocessed with KERNEL=1 and
# OS_FIREHOSE_SPI=1 (see libdispatch's libfirehose_kernel.xcconfig), so do the
# same rather than shipping a header that expands to nothing.
status=0
unifdef -DKERNEL=1 -DOS_FIREHOSE_SPI=1 \
    "$LDISP/os/firehose_buffer_private.h" \
    > "$SDK/usr/local/include/kernel/os/firehose_buffer_private.h" || status=$?
# unifdef returns 1 when directives were removed successfully.
[ "$status" -le 1 ] || exit "$status"

echo "Built: $SDK/usr/local/lib/kernel/libfirehose_kernel.a"
echo "Header: $SDK/usr/local/include/kernel/os/firehose_buffer_private.h"

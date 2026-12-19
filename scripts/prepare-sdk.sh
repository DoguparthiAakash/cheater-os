#!/bin/bash
# Prepare the Cheater OS build SDK.
#
# The public Command Line Tools SDK is missing one helper that XNU's build
# system hard-codes: /usr/local/libexec/availability.pl. We copy the SDK into
# build/sdk-real (an ordinary local copy, not a modification of the host) and
# add our independent implementation. We also create the private-header
# directories XNU adds to its include path; they are empty because the public
# source tree does not actually use their contents on x86_64.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REAL_SDK="${SDKROOT_REAL:-$(xcrun --show-sdk-path)}"
OUT="$ROOT/build/sdk-real"
FORCE="${1:-}"

if [ ! -d "$REAL_SDK" ]; then
    echo "error: SDK not found: $REAL_SDK" >&2
    exit 1
fi

if [ -f "$OUT/SDKSettings.plist" ] && [ "$FORCE" != "--force" ]; then
    echo "SDK copy already present: $OUT"
else
    mkdir -p "$(dirname "$OUT")"
    rm -rf "$OUT"
    echo "Copying SDK $REAL_SDK -> $OUT"
    cp -R "$REAL_SDK" "$OUT"
fi

mkdir -p "$OUT/usr/local/libexec"
install -m 0755 "$ROOT/toolchain/sdk-support/availability.pl" \
    "$OUT/usr/local/libexec/availability.pl"

# Empty compatibility include targets required by XNU 8020's makefiles.
mkdir -p \
    "$OUT/usr/local/include/kernel" \
    "$OUT/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders/AppleFeatures" \
    "$OUT/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders/platform" \
    "$ROOT/upstream/xnu-8020/BUILD/obj/EXPORT_HDRS/libsa"

echo "SDK ready: $OUT"
echo "  availability.pl: independent replacement installed"

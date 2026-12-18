#!/bin/bash
# Host-side tests that do not require a working Cheater boot.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/userspace/bin"

echo "Cheater OS host tests"
echo "====================="

fail=0
check() {
    local name="$1"; shift
    if "$@"; then
        echo "[pass] $name"
    else
        echo "[fail] $name"
        fail=1
    fi
}

if [ ! -x "$BIN/csh-cheater" ]; then
    echo "Userspace binaries missing; building them."
    bash "$ROOT/scripts/build-userspace.sh" >/dev/null
fi

echo
echo "-- binary format --"
for p in cheater-init csh-cheater cheaterfetch; do
    if file "$BIN/$p" | grep -q "Mach-O 64-bit executable x86_64"; then
        echo "[pass] $p is Mach-O x86_64"
    else
        echo "[fail] $p is not Mach-O x86_64"
        fail=1
    fi
done

echo
echo "-- shell built-ins --"
out="$(printf 'echo cheater-test\nuname\nexit\n' | "$BIN/csh-cheater" 2>&1)"
if printf '%s' "$out" | grep -q "cheater-test"; then
    echo "[pass] echo"
else
    echo "[fail] echo"
    fail=1
fi
if printf '%s' "$out" | grep -q "XNU 8020.140.41"; then
    echo "[pass] uname"
else
    echo "[fail] uname"
    fail=1
fi

echo
echo "-- shell file access --"
out="$(printf 'cat /etc/hosts\nexit\n' | "$BIN/csh-cheater" 2>&1)"
if printf '%s' "$out" | grep -q "localhost"; then
    echo "[pass] cat /etc/hosts"
else
    echo "[warn] cat /etc/hosts did not contain localhost (host-dependent)"
fi

echo
echo "-- cheaterfetch --"
out="$("$BIN/cheaterfetch" 2>&1)"
case "$out" in
    *"Cheater OS"*)
        echo "[pass] cheaterfetch banner"
        ;;
    *)
        echo "[fail] cheaterfetch banner"
        fail=1
        ;;
esac

echo
echo "-- CheaterFS archive packer --"
if python3 - "$ROOT" <<'PY'
import os, struct, subprocess, sys, tempfile
root = sys.argv[1]
with tempfile.TemporaryDirectory() as tmp:
    stage = os.path.join(tmp, "root")
    os.makedirs(os.path.join(stage, "bin"))
    os.makedirs(os.path.join(stage, "dev"))
    with open(os.path.join(stage, "bin", "hello"), "wb") as f:
        f.write(b"hello cheaterfs")
    os.symlink("hello", os.path.join(stage, "bin", "link"))
    out = os.path.join(tmp, "archive.img")
    subprocess.run([sys.executable, os.path.join(root, "scripts", "mkcheaterfs.py"), stage, out],
                   check=True, stdout=subprocess.DEVNULL)
    data = open(out, "rb").read()
    magic, version, count, total = struct.unpack_from("<8sIIQ", data, 0)
    assert magic == b"CHFS0001" and version == 1
    assert total == len(data) and total % 512 == 0
    entries = {}
    for i in range(count):
        path, offset, size, mode, typ = struct.unpack_from("<192sQQII", data, 512 + i * 256)
        entries[path.split(b"\0", 1)[0].decode()] = (offset, size, mode, typ)
    assert "/dev" not in entries, "root /dev must be skipped (devfs mountpoint)"
    assert entries["/bin/hello"][1] == 15 and entries["/bin/hello"][3] == 1
    assert entries["/bin/link"][1] == 15, "symlinks must be dereferenced"
    off = entries["/bin/hello"][0]
    assert off % 512 == 0 and data[off:off + 15] == b"hello cheaterfs"
PY
then
    echo "[pass] CheaterFS archive format"
else
    echo "[fail] CheaterFS archive format"
    fail=1
fi

echo
if [ "$fail" -ne 0 ]; then
    echo "Some tests failed."
    exit 1
fi
echo "All host tests passed."

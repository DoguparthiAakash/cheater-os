#!/bin/bash
# Host-side tests that do not require a working Cheater boot.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="$ROOT/build/userspace/bin"

echo "Cheater OS host tests"
echo "====================="

echo
echo "-- Python diagnostic tests --"
python3 -m unittest discover -s "$ROOT/tests" -p 'test_*.py' -v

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
if "$BIN/cheaterfetch" | grep -q "Cheater OS"; then
    echo "[pass] cheaterfetch banner"
else
    echo "[fail] cheaterfetch banner"
    fail=1
fi

echo
echo "-- shell navigation --"
out="$(printf 'pwd\ncd /tmp\npwd\ncd ..\npwd\nexit\n' | "$BIN/csh-cheater" 2>&1)"
if printf '%s' "$out" | grep -q 'cheater:/tmp' && printf '%s' "$out" | grep -q 'cheater:/
    echo "Some tests failed."
    exit 1
fi
echo "All host tests passed."
; then
    echo "[pass] cd and pwd"
else
    echo "[fail] cd and pwd"
    fail=1
fi

echo
if [ "$fail" -ne 0 ]; then
    echo "Some tests failed."
    exit 1
fi
echo "All host tests passed."

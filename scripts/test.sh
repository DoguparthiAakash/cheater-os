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
if [ ! -x "$BIN/velocityd" ] || [ ! -f "$ROOT/build/assets/icon-files-48.cri" ] ||
   [ ! -f "$ROOT/build/assets/icon-pref-software-30.cri" ]; then
    echo "Velocity desktop or assets missing; building them."
    bash "$ROOT/scripts/build-desktop.sh" >/dev/null
fi

echo
echo "-- binary format --"
for p in cheater-init csh-cheater cheaterfetch velocityd; do
    if file "$BIN/$p" | grep -q "Mach-O 64-bit executable x86_64"; then
        echo "[pass] $p is Mach-O x86_64"
    else
        echo "[fail] $p is not Mach-O x86_64"
        fail=1
    fi
done

echo
echo "-- desktop assets --"
if python3 - "$ROOT" <<'PY'
import os, struct, sys
root = sys.argv[1]
assets = os.path.join(root, "build", "assets")
expect = {
    "logo.cri": (420, 0),
    "logo-220.cri": (220, 0),
    "logo-86.cri": (86, 0),
    "icon-files-48.cri": (48, 48),
    "icon-terminal-48.cri": (48, 48),
    "icon-settings-48.cri": (48, 48),
    "icon-terminal-64.cri": (64, 64),
    "icon-folder-64.cri": (64, 64),
    "icon-volume-64.cri": (64, 64),
    "icon-menu-search-16.cri": (16, 16),
    "icon-menu-volume-16.cri": (16, 16),
    "icon-menu-wifi-16.cri": (16, 16),
    "icon-folder-16.cri": (16, 16),
    "icon-volume-16.cri": (16, 16),
    "icon-pref-display-30.cri": (30, 30),
    "icon-pref-locale-30.cri": (30, 30),
    "icon-pref-software-30.cri": (30, 30),
}
assert not os.path.exists(os.path.join(assets, "wallpaper.cri")), \
    "stale wallpaper.cri is present (wallpapers are procedural)"
found = sorted(n for n in os.listdir(assets) if n.endswith(".cri"))
assert found == sorted(expect), f"asset set mismatch: {found}"
for name, (ew, eh) in expect.items():
    data = open(os.path.join(assets, name), "rb").read()
    assert data[:4] == b"CRI1", f"{name}: bad magic"
    w, h, reserved = struct.unpack_from("<III", data, 4)
    assert w == ew and reserved == 0, f"{name}: header {w}x{h} res={reserved}"
    if eh:
        assert h == eh, f"{name}: expected {ew}x{eh}, got {w}x{h}"
    else:
        assert h > 0, f"{name}: zero height"
    assert len(data) == 16 + w * h * 4, f"{name}: size {len(data)} mismatch"
    pixels = struct.unpack_from("<%dI" % (w * h), data, 16)
    if name.startswith("logo"):
        alphas = {p >> 24 for p in pixels}
        assert 0 in alphas and 255 in alphas, f"{name}: alpha channel not populated"
    else:
        visible = sum(1 for p in pixels if p >> 24)
        assert visible > (w * h) // 20, f"{name}: rasterised icon is empty"
dims = {n: (struct.unpack_from("<II", open(os.path.join(assets, n), "rb").read(), 4))
        for n in ("logo.cri", "logo-220.cri", "logo-86.cri")}
aspect = dims["logo.cri"][1] / dims["logo.cri"][0]
for name in ("logo-220.cri", "logo-86.cri"):
    w, h = dims[name]
    assert abs(h / w - aspect) < 0.03, f"{name}: aspect {h/w:.3f} vs {aspect:.3f}"
PY
then
    echo "[pass] CRI assets (3 logos + 14 PureDarwin icons, no wallpaper.cri)"
else
    echo "[fail] CRI assets"
    fail=1
fi

echo
echo "-- display/input driver patch --"
if bash "$ROOT/scripts/build-component.sh" drivers >/dev/null 2>&1; then
    echo "[pass] kernel patch 0019 applied (cheater_gfx.c)"
else
    echo "[fail] kernel patch 0019 not applied"
    fail=1
fi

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
echo "-- rootfs archive with Velocity --"
if [ ! -f "$ROOT/build/mockfs.img" ] || [ ! -f "$ROOT/build/rootfs/usr/bin/velocityd" ]; then
    echo "Staged rootfs missing; running build-rootfs.sh without HFS image."
    SKIP_IMAGE=1 bash "$ROOT/scripts/build-rootfs.sh" >/dev/null
fi
if python3 - "$ROOT" <<'PY'
import os, struct, sys
root = sys.argv[1]
data = open(os.path.join(root, "build", "mockfs.img"), "rb").read()
magic, version, count, total = struct.unpack_from("<8sIIQ", data, 0)
assert magic == b"CHFS0001" and version == 1
assert total == len(data)
entries = {}
for i in range(count):
    path, offset, size, mode, typ = struct.unpack_from("<192sQQII", data, 512 + i * 256)
    entries[path.split(b"\0", 1)[0].decode()] = (offset, size, typ)
assert "/usr/share/velocity/wallpaper.cri" not in entries, \
    "wallpaper.cri must not be staged (procedural wallpapers)"
icon_assets = ["logo.cri", "logo-220.cri", "logo-86.cri",
               "icon-files-48.cri", "icon-terminal-48.cri", "icon-settings-48.cri",
               "icon-terminal-64.cri", "icon-folder-64.cri", "icon-volume-64.cri",
               "icon-menu-search-16.cri", "icon-menu-volume-16.cri", "icon-menu-wifi-16.cri",
               "icon-folder-16.cri", "icon-volume-16.cri",
               "icon-pref-display-30.cri", "icon-pref-locale-30.cri",
               "icon-pref-software-30.cri"]
for name in ["/usr/bin/velocityd"] + ["/usr/share/velocity/" + a for a in icon_assets]:
    assert name in entries and entries[name][2] == 1, f"{name} missing from archive"
for name in icon_assets:
    off, size, _ = entries["/usr/share/velocity/" + name]
    assert data[off:off + 4] == b"CRI1", f"{name} extent is not a CRI file"
off, size, _ = entries["/usr/bin/velocityd"]
assert data[off:off + 4] in (b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf"), "velocityd extent is not Mach-O"
PY
then
    echo "[pass] rootfs archive contains velocityd and CRI assets"
else
    echo "[fail] rootfs archive contents"
    fail=1
fi

echo
echo "-- Velocity desktop host preview --"
if bash "$ROOT/tools/velocity-preview/render.sh" >/dev/null 2>&1 &&
   python3 - "$ROOT/build/preview" <<'PY'
import os, sys
d = sys.argv[1]
names = ("start", "terminal", "files", "settings", "settings_appearance",
         "settings_wallpaper", "about", "welcome", "start_dock",
         "wallpaper_lagoon", "wallpaper_dusk", "wallpaper_graphite")
bodies = {}
for name in names:
    data = open(os.path.join(d, name + ".ppm"), "rb").read()
    assert data.startswith(b"P6\n1280 800\n255\n"), f"{name}: wrong PPM header"
    body = data[len(b"P6\n1280 800\n255\n"):]
    assert len(body) == 1280 * 800 * 3, f"{name}: wrong PPM length"
    assert len(set(body[:30000])) > 8, f"{name}: image looks blank"
    bodies[name] = body

def px(name, x, y):
    i = (y * 1280 + x) * 3
    return tuple(bodies[name][i:i + 3])

wps = [bodies["wallpaper_lagoon"], bodies["wallpaper_dusk"],
       bodies["wallpaper_graphite"], bodies["welcome"]]
assert len(set(wps)) == 4, "wallpaper presets are not distinct"
assert bodies["start"] != bodies["terminal"], "terminal differs from start"
assert bodies["start"] != bodies["start_dock"], "dock hover differs from start"
assert bodies["settings"] != bodies["settings_appearance"], "settings pane differs"
assert bodies["settings_wallpaper"] != bodies["settings"], "wallpaper pane differs"
assert px("start", 900, 365) == (47, 49, 52), px("start", 900, 365)
assert px("start", 602, 365) == (255, 95, 87), px("start", 602, 365)
assert px("start", 300, 700) == (240, 181, 131), px("start", 300, 700)
assert px("settings_wallpaper", 548, 275) == (242, 107, 29), \
    px("settings_wallpaper", 548, 275)
assert px("files", 270, 640) == (232, 230, 230), px("files", 270, 640)
assert px("files", 282, 95) == (255, 95, 87), px("files", 282, 95)
PY
then
    echo "[pass] host preview renders all desktop scenarios"
else
    echo "[fail] host preview"
    fail=1
fi

echo
echo "-- UEFI ISO image --"
if [ -f "$ROOT/build/image/cheater-os.iso" ]; then
    if python3 "$ROOT/scripts/mkiso.py" --verify "$ROOT/build/image/cheater-os.iso" >/dev/null; then
        echo "[pass] build/image/cheater-os.iso (ISO 9660 + El Torito EFI catalog)"
    else
        echo "[fail] build/image/cheater-os.iso"
        fail=1
    fi
else
    echo "[skip] ISO not built (run 'make iso' to test it)"
fi

echo
if [ "$fail" -ne 0 ]; then
    echo "Some tests failed."
    exit 1
fi
echo "All host tests passed."

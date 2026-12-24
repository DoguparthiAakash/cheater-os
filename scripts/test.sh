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
   [ ! -f "$ROOT/build/assets/icon-pref-software-30.cri" ] ||
   [ ! -f "$ROOT/build/assets/icon-window-close-12.cri" ]; then
    echo "Velocity desktop or assets missing; building them."
    bash "$ROOT/scripts/build-desktop.sh" >/dev/null
fi
if [ ! -x "$BIN/capp" ] || [ ! -f "$ROOT/build/apps/Hello.capp/Info.capp" ]; then
    echo "Cheater app bundle runtime missing; building it."
    bash "$ROOT/scripts/build-apps.sh" >/dev/null
fi

echo
echo "-- binary format --"
for p in cheater-init csh-cheater cheaterfetch velocityd capp; do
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
    "icon-window-close-12.cri": (12, 12),
    "icon-window-minimize-12.cri": (12, 12),
    "icon-window-zoom-12.cri": (12, 12),
}
for svg in ("folder-open.svg", "square-terminal.svg", "settings.svg",
            "folder.svg", "hard-drive.svg", "search.svg", "volume-2.svg",
            "wifi.svg", "palette.svg", "image.svg", "info.svg", "x.svg",
            "minus.svg", "plus.svg"):
    assert os.path.isfile(os.path.join(root, "assets", "lucide", "icons", svg)), \
        f"missing Lucide source icons/{svg}"
license_text = open(os.path.join(root, "assets", "lucide", "LICENSE")).read()
assert "ISC License" in license_text and "Lucide Icons and Contributors" in license_text, \
    "Lucide LICENSE is missing or not ISC"
assert "The MIT License (MIT)" in license_text and "Cole Bemis" in license_text, \
    "Lucide LICENSE is missing the Feather-derived MIT notice"
notices_text = open(os.path.join(root, "THIRD_PARTY_NOTICES")).read()
assert "Lucide Icons" in notices_text and "Cole Bemis" in notices_text, \
    "THIRD_PARTY_NOTICES is missing the Lucide ISC/MIT notice"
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
    echo "[pass] CRI assets (3 logos + 14 Lucide UI icons + 3 Lucide window controls, no wallpaper.cri)"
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
echo "-- Cheater .capp app bundles --"
if python3 - "$ROOT" <<'PYCAPP'
import hashlib, os, shutil, subprocess, sys, tempfile
root = sys.argv[1]
mkcapp = os.path.join(root, "scripts", "mkcapp.py")
bundle = os.path.join(root, "build", "apps", "Hello.capp")
capp = os.path.join(root, "build", "userspace", "bin", "capp")
shell = os.path.join(root, "build", "userspace", "bin", "csh-cheater")

manifest = open(os.path.join(bundle, "Info.capp")).read()
assert manifest.startswith("CAPPMAGIC=1\n"), manifest
for line in ("name=Hello", "identifier=os.cheater.hello", "version=1.0.0",
             "executable=Contents/MacOS/hello",
             "icon=Contents/Resources/icon-terminal-64.cri"):
    assert line in manifest, line
exe = open(os.path.join(bundle, "Contents", "MacOS", "hello"), "rb").read()
assert exe[:4] == b"\xcf\xfa\xed\xfe", "app executable is not Mach-O"
assert os.access(os.path.join(bundle, "Contents", "MacOS", "hello"), os.X_OK)
icon = open(os.path.join(bundle, "Contents", "Resources", "icon-terminal-64.cri"), "rb").read()
assert icon[:4] == b"CRI1"

def run(args, **kw):
    return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          text=True, **kw)

r = run([sys.executable, mkcapp, "check", bundle])
assert r.returncode == 0, r.stderr
assert "static x86_64 Mach-O" in r.stdout
r = run([capp, "check", bundle])
assert r.returncode == 0 and "Hello 1.0.0" in r.stdout, (r.stdout, r.stderr)
r = run([capp, "info", bundle])
assert r.returncode == 0 and "identifier: os.cheater.hello" in r.stdout, r.stdout
r = run([capp, "run", bundle, "alpha", "beta"])
assert r.returncode == 0 and "Hello from a Cheater .capp bundle!" in r.stdout, r.stdout
assert "Arguments: alpha beta" in r.stdout, r.stdout
r = run([shell], input=bundle + " arg-one\nexit\n")
assert "Hello from a Cheater .capp bundle!" in r.stdout, r.stdout
assert "Arguments: arg-one" in r.stdout, r.stdout

with tempfile.TemporaryDirectory() as tmp:
    # A manifest without CAPPMAGIC or with a traversal path must be rejected.
    bad = os.path.join(tmp, "Bad.capp")
    shutil.copytree(bundle, bad)
    info = os.path.join(bad, "Info.capp")
    text = open(info).read().replace("CAPPMAGIC=1\n", "")
    open(info, "w").write(text)
    assert run([sys.executable, mkcapp, "check", bad]).returncode != 0
    assert run([capp, "check", bad]).returncode != 0

    bad2 = os.path.join(tmp, "Escape.capp")
    shutil.copytree(bundle, bad2)
    info = os.path.join(bad2, "Info.capp")
    text = open(info).read().replace("Contents/MacOS/hello", "../outside")
    open(info, "w").write(text)
    assert run([sys.executable, mkcapp, "check", bad2]).returncode != 0
    assert run([capp, "check", bad2]).returncode != 0

    # A dynamically linked Mach-O must never be accepted into a bundle.
    clang = shutil.which("clang")
    if clang:
        src = os.path.join(tmp, "dyn.c")
        dyn = os.path.join(tmp, "dyn")
        open(src, "w").write("int main(void){return 0;}\n")
        c = run([clang, "-target", "x86_64-apple-macos11", src, "-o", dyn])
        if c.returncode == 0:
            r = run([sys.executable, mkcapp, "pack", "--exec", dyn,
                     "--name", "Dyn", "--identifier", "os.cheater.dyn",
                     "--version", "1.0", "--out", os.path.join(tmp, "Dyn.capp")])
            assert r.returncode != 0 and "dynamic load command" in r.stderr, (r.stdout, r.stderr)
PYCAPP
then
    echo "[pass] Cheater .capp format, runtime utility and shell launch"
else
    echo "[fail] Cheater .capp bundles"
    fail=1
fi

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
if [ ! -f "$ROOT/build/mockfs.img" ] || [ ! -f "$ROOT/build/rootfs/usr/bin/velocityd" ] ||
   [ ! -x "$ROOT/build/rootfs/usr/bin/capp" ] ||
   [ ! -f "$ROOT/build/rootfs/Applications/Hello.capp/Info.capp" ] ||
   [ ! -f "$ROOT/build/rootfs/usr/share/velocity/icon-window-close-12.cri" ]; then
    echo "Staged rootfs missing or stale; running build-rootfs.sh without HFS image."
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
               "icon-pref-software-30.cri",
               "icon-window-close-12.cri", "icon-window-minimize-12.cri",
               "icon-window-zoom-12.cri"]
for name in ["/usr/bin/velocityd"] + ["/usr/share/velocity/" + a for a in icon_assets]:
    assert name in entries and entries[name][2] == 1, f"{name} missing from archive"
for name in icon_assets:
    off, size, _ = entries["/usr/share/velocity/" + name]
    assert data[off:off + 4] == b"CRI1", f"{name} extent is not a CRI file"
off, size, _ = entries["/usr/bin/velocityd"]
assert data[off:off + 4] in (b"\xcf\xfa\xed\xfe", b"\xfe\xed\xfa\xcf"), "velocityd extent is not Mach-O"
for name in ("/usr/bin/capp", "/Applications/Hello.capp/Contents/MacOS/hello"):
    assert name in entries and entries[name][2] == 1, f"{name} missing from archive"
    off, size, _ = entries[name]
    assert data[off:off + 4] == b"\xcf\xfa\xed\xfe", f"{name} is not Mach-O"
for name in ("/Applications/Hello.capp/Info.capp",
             "/Applications/Hello.capp/Contents/Resources/icon-terminal-64.cri"):
    assert name in entries and entries[name][2] == 1, f"{name} missing from archive"
off, size, _ = entries["/Applications/Hello.capp/Info.capp"]
assert data[off:off + 12] == b"CAPPMAGIC=1\n", "Info.capp extent is wrong"
off, size, _ = entries["/Applications/Hello.capp/Contents/Resources/icon-terminal-64.cri"]
assert data[off:off + 4] == b"CRI1", "bundle icon extent is not CRI1"
assert not any(p.endswith(".dmg") or "/.app/" in p for p in entries), "Apple image leaked into rootfs"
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
# Traffic-light samples sit 5 px left of centre so they read the circle fill
# rather than the Lucide close glyph drawn in the middle.
assert px("start", 597, 365) == (255, 95, 87), px("start", 597, 365)
assert px("start", 61, 105) == (201, 198, 194), px("start", 61, 105)
assert px("start", 300, 700) == (240, 181, 131), px("start", 300, 700)
assert px("settings_wallpaper", 548, 275) == (242, 107, 29), \
    px("settings_wallpaper", 548, 275)
assert px("files", 270, 640) == (232, 230, 230), px("files", 270, 640)
assert px("files", 277, 95) == (255, 95, 87), px("files", 277, 95)
# Window-control glyphs are visible at the traffic-light centres: each centre
# is darker than its circle fill (close, minimize and zoom over red/amber/green).
for cx, fill in ((602, (255, 95, 87)), (626, (254, 188, 46)),
                 (650, (40, 200, 64))):
    centre = px("start", cx, 365)
    assert sum(centre) < sum(fill), (cx, centre, fill)
assert sum(px("start", 66, 105)) < sum((201, 198, 194)), px("start", 66, 105)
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

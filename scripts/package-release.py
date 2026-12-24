#!/usr/bin/env python3
"""Stage the bootable Cheater OS media as GitHub-release-ready assets.

Reads the already-built artifacts under build/ (build with `make iso` first)
and writes named copies plus compressed raw images, checksums, licence files
and release notes into dist/ (ignored by git). It does not upload anything;
use scripts/github-release.py with a token to publish the bundle.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read_release_metadata(root: Path) -> tuple[str, str]:
    version = "0.1.0"
    arch = "x86_64"
    rel = root / "build" / "rootfs" / "etc" / "cheater-release"
    if rel.is_file():
        for line in rel.read_text().splitlines():
            if line.startswith("CHEATER_VERSION="):
                version = line.split("=", 1)[1].strip().strip('"')
            elif line.startswith("CHEATER_ARCH="):
                arch = line.split("=", 1)[1].strip().strip('"')
    return version, arch


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def git_commit(root: Path) -> str:
    try:
        out = subprocess.check_output(
            ["git", "-C", str(root), "rev-parse", "HEAD"],
            stderr=subprocess.DEVNULL,
        )
        return out.decode().strip()
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


def zip_single(src: Path, dst: Path, arcname: str) -> None:
    """Store one file in a deflated zip archive with a fixed timestamp."""
    tmp = dst.with_name(dst.name + ".tmp")
    with zipfile.ZipFile(tmp, "w", compression=zipfile.ZIP_DEFLATED,
                         compresslevel=6) as zf:
        info = zipfile.ZipInfo(arcname, date_time=(2026, 12, 23, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        info.external_attr = 0o644 << 16
        with src.open("rb") as fin, zf.open(info, "w", force_zip64=True) as fout:
            shutil.copyfileobj(fin, fout, length=1024 * 1024)
    os.replace(tmp, dst)


RELEASE_NOTES = """# Cheater OS {version} ({arch}) — development snapshot

Independent XNU-based operating system with a PureDarwin-adapted Velocity
desktop. Source commit: `{commit}`.

## Assets

| Asset | What it is |
|---|---|
| `{name}.iso` | Bootable **EFI-only** ISO 9660 + Joliet disc (El Torito platform `0xEF`, embedded 28 MiB FAT16 ESP). Boot this in a UEFI VM/optical drive. |
| `{name}-esp.img.zip` | Raw 128 MiB FAT16 EFI System Partition (`esp.img`) for QEMU/OVMF disk boot. |
| `{name}-iso-esp.img.zip` | The 28 MiB FAT16 ESP image embedded in the ISO (for inspection/reuse). |
| `{name}-rootfs.img.zip` | Raw 64 MiB HFS+ root image staged with the userspace tree (kept for the future HFS+ root path; the current kernel boots the CheaterFS mockfs archive). |
| `{name}-mockfs.img` | Read-only CheaterFS root archive (`ramdisk.img`), containing `cheater-init`, `csh-cheater`, `cheaterfetch`, `velocityd` and the 20 CRI assets. |
| `{name}-kernel` | XNU 8020.140.41 x86_64 `kernel.release` Mach-O. |
| `RELEASE_NOTES.md` | This file. |
| `release-manifest.json` | Machine-readable tag, commit and asset list used by the upload script. |
| `SHA256SUMS.txt` | SHA-256 checksums for every asset above. |
| `LICENSE`, `THIRD_PARTY_NOTICES` | Project licence and third-party notices. |

## Boot in QEMU/OVMF (tested path)

```sh
cp /usr/local/share/qemu/edk2-i386-vars.fd /tmp/cheater-vars.fd
qemu-system-x86_64 -machine q35 -m 2048 -smp 1 -cpu Haswell \\
  -drive if=pflash,format=raw,readonly=on,file=/usr/local/share/qemu/edk2-x86_64-code.fd \\
  -drive if=pflash,format=raw,file=/tmp/cheater-vars.fd \\
  -cdrom {name}.iso -boot d -net none -no-reboot
```

Add `-display gtk` (or your usual display option) instead of `-display none`
to see the framebuffer. Use a fresh copy of the OVMF variable store for
optical boots. The ISO is EFI-only; legacy PC-BIOS boot does not work. One CPU
is required because the current platform expert does not start APs.

VirtualBox is not installed on the build host; the documented EFI VM setup
(`--firmware efi`, 2048 MB, 1 CPU, optical ISO first) remains unverified.

## What is included

- Real Apple XNU 8020.140.41 (Mach + BSD + I/O Kit) built for x86_64, with
  the project's patches under `kernel/patches/`.
- UEFI loader (`EFI/BOOT/BOOTX64.EFI`), built-in `/dev/fb0` and `/dev/input0`
  bring-up driver, and a read-only CheaterFS root.
- Static Mach-O userspace: `cheater-init`, `csh-cheater`, `cheaterfetch`,
  `velocityd`, the `capp` bundle utility and the sample `/Applications/Hello.capp`.
- Velocity desktop adapting PureDarwin's interface: translucent menu bar,
  floating dock, right-aligned desktop icons, Welcome/Terminal/Files/Settings/
  About windows, four procedural wallpapers (Sunset, Lagoon, Dusk, Graphite),
  and 20 CRI assets (3 logos + 14 Lucide UI icons + 3 Lucide window-control
  glyphs). The default UI font is an anti-aliased atlas baked from the bundled
  OFL Inter font (8x16 bitmap face for the terminal).

## Known limitations

- No dynamic linker, libSystem, Apple frameworks, HFS+ root mount, network
  driver, SMP or writable root yet.
- Official Apple apps, Apple disk images (`.dmg`), Apple's San Francisco
  font and official Apple icon artwork are not included: they are proprietary
  and cannot be redistributed here. The default UI font is the bundled OFL
  Inter font, the UI icons and window controls come from the ISC-licensed
  Lucide icon pack, and the PureDarwin/Trenta SVG sources remain attributed
  reference-only assets (CC BY-SA 4.0).
- PureDarwin's AppKit/Wayland applications are not run; the interface is a
  freestanding C adaptation inside one process.
"""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("--out", default=None, help="output directory (default: dist/)")
    ap.add_argument("--version", default=None)
    ap.add_argument("--arch", default=None)
    ap.add_argument("--force", action="store_true",
                    help="replace an existing release bundle")
    args = ap.parse_args()

    root = Path(args.root).resolve()
    out = Path(args.out).resolve() if args.out else root / "dist"

    meta_version, meta_arch = read_release_metadata(root)
    version = args.version or meta_version
    arch = args.arch or meta_arch
    name = f"cheater-os-{version}-{arch}"

    build = root / "build"
    sources = {
        "iso": build / "image" / "cheater-os.iso",
        "esp": build / "image" / "esp.img",
        "iso_esp": build / "image" / "iso-esp.img",
        "rootfs": build / "rootfs.img",
        "mockfs": build / "mockfs.img",
        "kernel": build / "kernel" / "kernel.release",
    }
    missing = [str(p) for p in sources.values() if not p.is_file() or p.stat().st_size == 0]
    if missing:
        print("error: missing build artifacts (run 'make iso' first):", file=sys.stderr)
        for p in missing:
            print(f"  {p}", file=sys.stderr)
        return 1

    if out.exists():
        if not args.force:
            print(f"error: {out} already exists (pass --force to replace)", file=sys.stderr)
            return 1
        if out.name in ("", ".", "..") or out == root:
            print(f"error: refusing to replace {out}", file=sys.stderr)
            return 1
        shutil.rmtree(out)
    out.mkdir(parents=True)

    assets: list[str] = []

    def add_copy(src: Path, dst_name: str) -> None:
        shutil.copy2(src, out / dst_name)
        assets.append(dst_name)

    def add_zip(src: Path, dst_name: str, arcname: str) -> None:
        dst = out / dst_name
        print(f"  compressing {src.relative_to(root)} -> {dst.name}")
        zip_single(src, dst, arcname)
        assets.append(dst_name)

    print(f"Packaging {name} into {out}")
    add_copy(sources["iso"], f"{name}.iso")
    add_zip(sources["esp"], f"{name}-esp.img.zip", f"{name}-esp.img")
    add_zip(sources["iso_esp"], f"{name}-iso-esp.img.zip", f"{name}-iso-esp.img")
    add_zip(sources["rootfs"], f"{name}-rootfs.img.zip", f"{name}-rootfs.img")
    add_copy(sources["mockfs"], f"{name}-mockfs.img")
    add_copy(sources["kernel"], f"{name}-kernel")

    for doc in ("LICENSE", "THIRD_PARTY_NOTICES"):
        src = root / doc
        if src.is_file():
            add_copy(src, doc)

    commit = git_commit(root)
    (out / "RELEASE_NOTES.md").write_text(
        RELEASE_NOTES.format(version=version, arch=arch, name=name, commit=commit)
    )
    assets.append("RELEASE_NOTES.md")

    lines = []
    for asset in sorted(set(assets)):
        lines.append(f"{sha256_file(out / asset)}  {asset}")
    (out / "SHA256SUMS.txt").write_text("\n".join(lines) + "\n")

    # A tiny manifest lets the upload script find the tag/asset set without
    # guessing from directory contents.
    (out / "release-manifest.json").write_text(
        json.dumps(
            {
                "name": name,
                "version": version,
                "arch": arch,
                "tag": f"v{version}",
                "commit": commit,
                "assets": sorted(set(assets)),
            },
            indent=2,
        )
        + "\n"
    )

    total = sum(p.stat().st_size for p in out.iterdir() if p.is_file())
    file_count = sum(1 for p in out.iterdir() if p.is_file())
    print(f"Release bundle ready: {out} ({total} bytes, {file_count} files)")
    for p in sorted(out.iterdir()):
        if p.is_file():
            print(f"  {p.name:<48} {p.stat().st_size:>12} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

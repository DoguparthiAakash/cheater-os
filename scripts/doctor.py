#!/usr/bin/env python3
"""Cheater OS host and dependency inspection.

Read-only: this tool never installs software and never modifies host disks.
Exit status is 0 unless a required build input for the current phase is
missing in a way that makes progress impossible.
"""
from __future__ import annotations

import json
import os
import platform
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

TOOLS = [
    ("clang", "clang", True, "Xcode Command Line Tools", "xcode-select --install"),
    ("clang++", "clang++", True, "Xcode Command Line Tools", "xcode-select --install"),
    ("make", "make", True, "Xcode Command Line Tools", "xcode-select --install"),
    ("git", "git", True, "Git", "xcode-select --install or brew install git"),
    ("python3", "python3", True, "Python 3", "xcode-select --install"),
    ("tar", "tar", True, "base system", "preinstalled on macOS"),
    ("qemu-system-x86_64", "qemu-system-x86_64", False, "QEMU x86_64 system emulator", "brew install qemu"),
    ("qemu-img", "qemu-img", False, "QEMU disk image tool", "brew install qemu"),
    ("cmake", "cmake", False, "CMake (bootloader build)", "brew install cmake"),
    ("ninja", "ninja", False, "Ninja (optional, bootloader)", "brew install ninja"),
    ("nasm", "nasm", False, "Netwide Assembler (OVMF/EDK2 work)", "brew install nasm"),
    ("iasl", "iasl", False, "ACPI compiler (driver work)", "brew install acpica"),
    ("lld", "lld", False, "LLVM linker", "brew install lld"),
    ("ld.lld", "ld.lld", False, "ELF linker (bootloader)", "brew install lld"),
    ("llvm-ar", "llvm-ar", False, "LLVM archiver (bootloader)", "brew install llvm"),
    ("objcopy", "objcopy", False, "GNU objcopy with PE/EFI support (bootloader)", "brew install binutils"),
    ("ld64.lld", "ld64.lld", False, "Mach-O LLVM linker", "brew install llvm"),
    ("mtoc", "mtoc", False, "Mach-O to PE/COFF (OVMF kext work)", "build cctools or use PureDarwin tools"),
    ("rustc", "rustc", False, "Rust compiler (userspace utilities)", "curl https://sh.rustup.rs -sSf | sh"),
    ("cargo", "cargo", False, "Rust package manager", "installed with rustc"),
    ("rsvg-convert", "rsvg-convert", False, "SVG rasterizer (branding)", "brew install librsvg"),
]

SDK_DIRS = [
    "/Library/Developer/CommandLineTools/SDKs",
    "/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs",
]

REQUIRED_PHASE = {"make doctor": ["clang", "make", "git", "python3"]}

# Homebrew installs llvm/lld/binutils as keg-only formulae, so their binaries
# are not always on PATH.  Look in the usual Intel and Apple Silicon prefixes.
EXTRA_TOOL_DIRS = [
    "/usr/local/opt/llvm/bin",
    "/usr/local/opt/lld/bin",
    "/usr/local/opt/binutils/bin",
    "/usr/local/opt/cmake/bin",
    "/opt/homebrew/opt/llvm/bin",
    "/opt/homebrew/opt/lld/bin",
    "/opt/homebrew/opt/binutils/bin",
    "/opt/homebrew/opt/cmake/bin",
]


def find_tool(binary: str) -> str | None:
    path = shutil.which(binary)
    if path:
        return path
    for d in EXTRA_TOOL_DIRS:
        candidate = Path(d) / binary
        if candidate.exists():
            return str(candidate)
    return None


def run(cmd: list[str]) -> str:
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=15).stdout.strip()
    except Exception:
        return ""


def human(n: int) -> str:
    for unit in ("B", "KiB", "MiB", "GiB", "TiB"):
        if n < 1024 or unit == "TiB":
            return f"{n:.1f} {unit}"
        n /= 1024
    return f"{n:.1f} TiB"


def main() -> int:
    print("Cheater OS dependency doctor")
    print("=" * 62)

    print("\nHost")
    print(f"  OS:            {platform.system()} {platform.mac_ver()[0]} ({run(['sw_vers', '-buildVersion'])})")
    print(f"  Kernel:        {platform.release()}")
    print(f"  Architecture:  {platform.machine()}")
    cpu = run(["sysctl", "-n", "machdep.cpu.brand_string"]) or "unknown"
    ncpu = run(["sysctl", "-n", "hw.ncpu"]) or "?"
    mem = int(run(["sysctl", "-n", "hw.memsize"]) or 0)
    print(f"  CPU:           {cpu} ({ncpu} logical cores)")
    print(f"  RAM:           {human(mem)}")
    du = shutil.disk_usage(ROOT)
    print(f"  Project disk:  {human(du.free)} free of {human(du.total)} ({ROOT})")
    if du.free < 8 * 1024**3:
        print("  WARNING: less than 8 GiB free; XNU builds plus QEMU images need headroom.")

    print("\nCompilers and SDKs")
    print(f"  clang:         {run(['clang', '--version']).splitlines()[0] if shutil.which('clang') else 'MISSING'}")
    sdk = run(["xcrun", "--show-sdk-path"])
    print(f"  SDK:           {sdk or 'MISSING'}")
    print(f"  Command Line Tools: {run(['xcode-select', '-p']) or 'not selected'}")
    sdk_versions = []
    for d in SDK_DIRS:
        p = Path(d)
        if p.is_dir():
            sdk_versions += sorted(x.name for x in p.iterdir() if x.is_dir())
    print(f"  Installed SDKs: {', '.join(sorted(set(sdk_versions))) or 'none'}")
    macho = Path("/usr/bin/ld")
    print(f"  Mach-O linker: {macho if macho.exists() else 'MISSING'}")

    print("\nTools")
    missing_required = []
    missing_optional = []
    for name, binary, required, purpose, install in TOOLS:
        path = find_tool(binary)
        if path:
            print(f"  [ok]   {name:<22} {path}")
        else:
            tag = "REQUIRED" if required else "optional"
            print(f"  [miss] {name:<22} {tag}: {purpose}")
            print(f"         install: {install}")
            (missing_required if required else missing_optional).append(name)

    print("\nUpstream and generated state")
    for label, rel in [
        ("xnu 8020 source", "upstream/xnu-8020"),
        ("iig-tools source", "upstream/iig-tools"),
        ("xnu-loader source", "upstream/xnu-loader"),
        ("kernel patches", "kernel/patches"),
        ("compatibility SDK", "build/sdk-real"),
        ("iig binary", "build/toolchain/bin/iig"),
        ("GNU-EFI build", "build/toolchain/gnu-efi"),
        ("UEFI bootloader", "build/bootloader/BOOTX64.EFI"),
        ("EFI system image", "build/image/esp.img"),
    ]:
        p = ROOT / rel
        print(f"  {'[ok]  ' if p.exists() else '[miss]'} {label:<22} {rel}")

    out = ROOT / "build" / "doctor.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({
        "host": {"os": platform.mac_ver()[0], "arch": platform.machine(), "cpu": cpu,
                 "cores": ncpu, "ram_bytes": mem, "free_bytes": du.free},
        "sdk": sdk,
        "missing_required": missing_required,
        "missing_optional": missing_optional,
    }, indent=2) + "\n")
    print(f"\nMachine-readable report: {out.relative_to(ROOT)}")

    if missing_required:
        print("\nResult: required tools missing. Install them before building.")
        return 1
    print("\nResult: required host tools present.")
    if missing_optional:
        print("Optional tools missing: " + ", ".join(missing_optional))
        print("QEMU/OVMF and the GNU-EFI bootloader build will need them; nothing was installed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Pack, validate and inspect Cheater application bundles (.capp).

A .capp is a directory bundle for a freestanding static Mach-O x86_64 program:

    Hello.capp/
      Info.capp                 key=value manifest (CAPPMAGIC=1)
      Contents/
        MacOS/<executable>      static Mach-O, MH_EXECUTE, no dynamic deps
        Resources/<icon>.cri    optional CRI1 icon

`pack` copies a built static executable into a new bundle and validates it.
`check` validates an existing bundle. `info` prints its manifest.
This format is Cheater OS's own; it does not read Apple .app, .dmg or
HFS+/APFS images and never accepts dynamically linked binaries.
"""

import argparse
import os
import re
import shutil
import stat
import struct
import sys

MAGIC_LINE = "CAPPMAGIC=1"
REQUIRED_KEYS = ("name", "identifier", "version", "executable")
OPTIONAL_KEYS = ("icon", "description")
ALLOWED_KEYS = set(REQUIRED_KEYS) | set(OPTIONAL_KEYS)

NAME_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9 ._+-]{0,63}$")
IDENT_RE = re.compile(r"^[a-z][a-z0-9]*(\.[a-z0-9][a-z0-9-]*)+$")
VERSION_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+-]{0,31}$")
EXEC_RE = re.compile(r"^Contents/MacOS/[A-Za-z0-9._+-]{1,64}$")
ICON_RE = re.compile(r"^Contents/Resources/[A-Za-z0-9._+-]{1,64}\.cri$")

MH_MAGIC_64 = 0xFEEDFACF
CPU_TYPE_X86_64 = 0x01000007
MH_EXECUTE = 2
LC_UNIXTHREAD = 0x5
LC_MAIN = 0x80000028
BAD_LOAD_COMMANDS = {
    0x0C: "LC_LOAD_DYLIB",
    0x0D: "LC_ID_DYLIB",
    0x0E: "LC_LOAD_DYLINKER",
    0x0F: "LC_ID_DYLINKER",
    0x20: "LC_LAZY_LOAD_DYLIB",
    0x22: "LC_DYLD_INFO",
    0x80000018: "LC_LOAD_WEAK_DYLIB",
    0x8000001F: "LC_REEXPORT_DYLIB",
    0x80000022: "LC_DYLD_INFO_ONLY",
    0x80000023: "LC_LOAD_UPWARD_DYLIB",
    0x80000033: "LC_DYLD_EXPORTS_TRIE",
    0x80000034: "LC_DYLD_CHAINED_FIXUPS",
}


class CappError(Exception):
    pass


def check_macho_static(path):
    """Return (size, entry_command_name) or raise CappError."""
    try:
        with open(path, "rb") as handle:
            data = handle.read()
    except OSError as exc:
        raise CappError(f"cannot read executable {path}: {exc}") from exc
    if len(data) < 32:
        raise CappError("executable is too small to be a Mach-O file")
    (magic, cputype, cpusubtype, filetype, ncmds, sizeofcmds,
     flags, reserved) = struct.unpack_from("<IiiIIIII", data, 0)
    if magic != MH_MAGIC_64:
        raise CappError("executable is not a 64-bit little-endian Mach-O")
    if cputype != CPU_TYPE_X86_64:
        raise CappError(f"executable CPU type 0x{cputype:x} is not x86_64")
    if filetype != MH_EXECUTE:
        raise CappError(f"Mach-O file type {filetype} is not MH_EXECUTE")
    cmd_end = 32 + sizeofcmds
    if cmd_end > len(data):
        raise CappError("Mach-O load commands extend past end of file")
    cursor = 32
    entry = None
    for _ in range(ncmds):
        if cursor + 8 > cmd_end:
            raise CappError("truncated Mach-O load command")
        cmd, cmdsize = struct.unpack_from("<II", data, cursor)
        if cmdsize < 8 or cursor + cmdsize > cmd_end:
            raise CappError(f"invalid load command size {cmdsize}")
        if cmd in BAD_LOAD_COMMANDS:
            raise CappError(
                f"dynamic load command {BAD_LOAD_COMMANDS[cmd]} is not allowed; "
                "build a static freestanding Mach-O"
            )
        if cmd == LC_UNIXTHREAD:
            entry = "LC_UNIXTHREAD"
        elif cmd == LC_MAIN:
            entry = "LC_MAIN"
        cursor += cmdsize
    if cursor != cmd_end:
        raise CappError("Mach-O load commands do not match sizeofcmds")
    if entry is None:
        raise CappError("Mach-O has no LC_UNIXTHREAD or LC_MAIN entry point")
    return len(data), entry


def check_cri(path):
    try:
        with open(path, "rb") as handle:
            data = handle.read()
    except OSError as exc:
        raise CappError(f"cannot read icon {path}: {exc}") from exc
    if len(data) < 16 or data[:4] != b"CRI1":
        raise CappError("icon is not a CRI1 image")
    w, h, reserved = struct.unpack_from("<III", data, 4)
    if w == 0 or h == 0 or reserved != 0:
        raise CappError("icon has an invalid CRI header")
    if len(data) != 16 + w * h * 4:
        raise CappError("icon pixel payload does not match its dimensions")
    return w, h


def parse_manifest(path):
    try:
        with open(path, "r", encoding="utf-8") as handle:
            text = handle.read()
    except OSError as exc:
        raise CappError(f"cannot read manifest {path}: {exc}") from exc
    except UnicodeDecodeError as exc:
        raise CappError("manifest is not valid UTF-8") from exc
    if len(text) > 4096:
        raise CappError("manifest is larger than 4096 bytes")
    values = {}
    saw_magic = False
    for lineno, raw in enumerate(text.splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line == MAGIC_LINE:
            if saw_magic:
                raise CappError("duplicate CAPPMAGIC line")
            saw_magic = True
            continue
        if not saw_magic:
            raise CappError("manifest must start with CAPPMAGIC=1")
        if "=" not in line:
            raise CappError(f"line {lineno}: expected key=value")
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip()
        if key not in ALLOWED_KEYS:
            raise CappError(f"line {lineno}: unknown key {key!r}")
        if key in values:
            raise CappError(f"line {lineno}: duplicate key {key!r}")
        if not value or any(ord(ch) < 32 or ord(ch) > 126 for ch in value):
            raise CappError(f"line {lineno}: {key} must be printable ASCII")
        values[key] = value
    if not saw_magic:
        raise CappError("manifest is missing CAPPMAGIC=1")
    for key in REQUIRED_KEYS:
        if key not in values:
            raise CappError(f"manifest is missing required key {key}")
    if not NAME_RE.match(values["name"]):
        raise CappError("invalid name (use 1-64 letters, digits, space . _ + -)")
    if not IDENT_RE.match(values["identifier"]):
        raise CappError("invalid identifier (expected reverse-DNS like os.cheater.hello)")
    if not VERSION_RE.match(values["version"]):
        raise CappError("invalid version")
    if not EXEC_RE.match(values["executable"]):
        raise CappError("executable must be Contents/MacOS/<name>")
    if "icon" in values and not ICON_RE.match(values["icon"]):
        raise CappError("icon must be Contents/Resources/<name>.cri")
    if "description" in values and len(values["description"]) > 200:
        raise CappError("description is longer than 200 characters")
    return values


def ensure_inside(bundle_real, rel):
    full = os.path.join(bundle_real, rel)
    real = os.path.realpath(full)
    if os.path.commonpath([bundle_real, real]) != bundle_real or real == bundle_real:
        raise CappError(f"{rel} escapes the bundle")
    if os.path.islink(full):
        raise CappError(f"{rel} must not be a symbolic link")
    return full


def check_bundle(bundle):
    if not bundle.endswith(".capp"):
        raise CappError("bundle directory must have a .capp suffix")
    if not os.path.isdir(bundle):
        raise CappError(f"{bundle} is not a directory bundle")
    real = os.path.realpath(bundle)
    manifest_path = ensure_inside(real, "Info.capp")
    if not os.path.isfile(manifest_path):
        raise CappError("Info.capp is missing")
    values = parse_manifest(manifest_path)
    exe_path = ensure_inside(real, values["executable"])
    if not os.path.isfile(exe_path):
        raise CappError(f"{values['executable']} is missing")
    mode = os.stat(exe_path).st_mode
    if not stat.S_ISREG(mode) or not (mode & 0o111):
        raise CappError(f"{values['executable']} is not an executable regular file")
    size, entry = check_macho_static(exe_path)
    info = dict(values)
    info["_size"] = str(size)
    info["_entry"] = entry
    if "icon" in values:
        icon_path = ensure_inside(real, values["icon"])
        if not os.path.isfile(icon_path):
            raise CappError(f"{values['icon']} is missing")
        w, h = check_cri(icon_path)
        info["_icon_size"] = f"{w}x{h}"
    return info


def cmd_check(args):
    try:
        info = check_bundle(args.bundle)
    except CappError as exc:
        print(f"mkcapp: check failed: {exc}", file=sys.stderr)
        return 1
    print(f"OK {args.bundle}: {info['name']} {info['version']} "
          f"({info['identifier']}), static x86_64 Mach-O "
          f"{info['_size']} bytes, {info['_entry']}")
    return 0


def cmd_info(args):
    try:
        info = check_bundle(args.bundle)
    except CappError as exc:
        print(f"mkcapp: {exc}", file=sys.stderr)
        return 1
    for key in ("name", "identifier", "version", "executable", "icon",
                "description"):
        if key in info:
            print(f"{key}={info[key]}")
    print(f"size={info['_size']}")
    print(f"entry={info['_entry']}")
    if "_icon_size" in info:
        print(f"icon_size={info['_icon_size']}")
    return 0


def cmd_pack(args):
    try:
        if not NAME_RE.match(args.name):
            raise CappError("invalid name")
        if not IDENT_RE.match(args.identifier):
            raise CappError("invalid identifier")
        if not VERSION_RE.match(args.version):
            raise CappError("invalid version")
        if args.description is not None and (
                not args.description or len(args.description) > 200 or
                any(ord(ch) < 32 or ord(ch) > 126 for ch in args.description)):
            raise CappError("description must be 1-200 printable ASCII characters")
        if not args.out.endswith(".capp"):
            raise CappError("--out must end with .capp")
        src = os.path.abspath(args.executable)
        check_macho_static(src)
        exe_name = os.path.basename(src)
        if not re.match(r"^[A-Za-z0-9._+-]{1,64}$", exe_name) or exe_name in (".", ".."):
            raise CappError("executable basename contains unsupported characters")
        icon_src = None
        if args.icon:
            icon_src = os.path.abspath(args.icon)
            check_cri(icon_src)
            if not re.match(r"^[A-Za-z0-9._+-]{1,64}\.cri$", os.path.basename(icon_src)):
                raise CappError("icon basename must end in .cri with safe characters")
        out = os.path.abspath(args.out)
        if os.path.lexists(out):
            if not os.path.isdir(out) or os.path.islink(out):
                raise CappError(f"refusing to replace non-directory {args.out}")
            shutil.rmtree(out)
        os.makedirs(os.path.join(out, "Contents", "MacOS"))
        dst_exe = os.path.join(out, "Contents", "MacOS", exe_name)
        shutil.copyfile(src, dst_exe)
        os.chmod(dst_exe, 0o755)
        lines = [
            MAGIC_LINE,
            f"name={args.name}",
            f"identifier={args.identifier}",
            f"version={args.version}",
            f"executable=Contents/MacOS/{exe_name}",
        ]
        if icon_src:
            os.makedirs(os.path.join(out, "Contents", "Resources"), exist_ok=True)
            icon_name = os.path.basename(icon_src)
            dst_icon = os.path.join(out, "Contents", "Resources", icon_name)
            shutil.copyfile(icon_src, dst_icon)
            os.chmod(dst_icon, 0o644)
            lines.append(f"icon=Contents/Resources/{icon_name}")
        if args.description:
            lines.append(f"description={args.description}")
        with open(os.path.join(out, "Info.capp"), "w", encoding="utf-8",
                  newline="\n") as handle:
            handle.write("\n".join(lines) + "\n")
        info = check_bundle(out)
    except (CappError, OSError) as exc:
        print(f"mkcapp: pack failed: {exc}", file=sys.stderr)
        return 1
    total = sum(os.path.getsize(os.path.join(dp, f))
                for dp, _, files in os.walk(out) for f in files)
    print(f"Packed {out}: {info['name']} {info['version']} "
          f"({info['identifier']}), {total} bytes")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="command", required=True)

    pack = sub.add_parser("pack", help="create a .capp from a static executable")
    pack.add_argument("--exec", dest="executable", required=True,
                      help="static x86_64 Mach-O executable")
    pack.add_argument("--name", required=True)
    pack.add_argument("--identifier", required=True)
    pack.add_argument("--version", required=True)
    pack.add_argument("--out", required=True, help="output directory ending .capp")
    pack.add_argument("--icon", help="optional CRI1 icon file")
    pack.add_argument("--description")
    pack.set_defaults(func=cmd_pack)

    check = sub.add_parser("check", help="validate an existing bundle")
    check.add_argument("bundle")
    check.set_defaults(func=cmd_check)

    info = sub.add_parser("info", help="print manifest and validation result")
    info.add_argument("bundle")
    info.set_defaults(func=cmd_info)

    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())

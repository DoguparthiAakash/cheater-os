#!/usr/bin/env python3
"""Pack a staged root directory into a CheaterFS archive for mockfs.

The on-disk format matches the parser in
upstream/xnu-8020/bsd/miscfs/mockfs/mockfs_vfsops.c:

  512-byte header:
    magic[8] = "CHFS0001", u32 version=1, u32 entry_count,
    u64 total_size, 488 bytes reserved
  256-byte entries:
    path[192], u64 offset, u64 size, u32 mode, u32 type (1=file, 2=dir),
    40 bytes reserved
  file data, each extent aligned to 512 bytes

Symlinks are dereferenced and stored as regular files (so /sbin/launchd is a
copy of cheater-init).  The top-level /dev directory is skipped because XNU
mounts devfs over the built-in mockfs /dev node during bsd_init.
"""

import argparse
import os
import stat
import struct
import sys

MAGIC = b"CHFS0001"
VERSION = 1
HEADER_SIZE = 512
ENTRY_SIZE = 256
TYPE_FILE = 1
TYPE_DIR = 2
PATH_FIELD_SIZE = 192
NAME_MAX = 63
MAX_ENTRIES = 4096

HEADER_FMT = "<8sIIQ488s"
ENTRY_FMT = "<192sQQII40s"

assert struct.calcsize(HEADER_FMT) == HEADER_SIZE
assert struct.calcsize(ENTRY_FMT) == ENTRY_SIZE


def align512(value):
    return (value + 511) & ~511


def collect(root):
    entries = []

    def visit(dir_path, rel):
        try:
            names = sorted(os.listdir(dir_path))
        except OSError as exc:
            raise SystemExit(f"mkcheaterfs: cannot list {dir_path}: {exc}")
        for name in names:
            if name in (".", ".."):
                continue
            if rel == "/" and name == "dev":
                continue
            if len(name.encode("utf-8")) > NAME_MAX:
                raise SystemExit(f"mkcheaterfs: name too long: {name}")
            full = os.path.join(dir_path, name)
            rel_path = rel + name if rel == "/" else rel + "/" + name
            if len(rel_path.encode("utf-8")) >= PATH_FIELD_SIZE:
                raise SystemExit(f"mkcheaterfs: path too long: {rel_path}")
            try:
                st = os.stat(full)  # follows symlinks on purpose
            except OSError as exc:
                raise SystemExit(f"mkcheaterfs: cannot stat {full}: {exc}")
            if stat.S_ISDIR(st.st_mode):
                entries.append({
                    "path": rel_path,
                    "type": TYPE_DIR,
                    "mode": stat.S_IFDIR | 0o755,
                    "data": b"",
                })
                visit(full, rel_path)
            elif stat.S_ISREG(st.st_mode):
                with open(full, "rb") as handle:
                    data = handle.read()
                mode = stat.S_IFREG | (st.st_mode & 0o777)
                entries.append({
                    "path": rel_path,
                    "type": TYPE_FILE,
                    "mode": mode,
                    "data": data,
                })
            else:
                raise SystemExit(f"mkcheaterfs: unsupported file type: {full}")

    visit(root, "/")
    return entries


def build(root, output):
    entries = collect(root)
    if not entries:
        raise SystemExit("mkcheaterfs: root staging directory is empty")
    if len(entries) > MAX_ENTRIES:
        raise SystemExit(f"mkcheaterfs: too many entries ({len(entries)})")

    table_end = HEADER_SIZE + len(entries) * ENTRY_SIZE
    cursor = align512(table_end)
    table = bytearray()
    data_chunks = bytearray()

    for entry in entries:
        if entry["type"] == TYPE_FILE:
            offset = cursor
            size = len(entry["data"])
            entry["offset"] = offset
            entry["size"] = size
            if size:
                pad = align512(size) - size
                data_chunks += entry["data"] + b"\0" * pad
                cursor += align512(size)
            else:
                cursor = align512(cursor)
        else:
            entry["offset"] = 0
            entry["size"] = 0

        path_bytes = entry["path"].encode("utf-8")
        if len(path_bytes) >= PATH_FIELD_SIZE:
            raise SystemExit(f"mkcheaterfs: path too long: {entry['path']}")
        table += struct.pack(
            ENTRY_FMT,
            path_bytes,
            entry["offset"],
            entry["size"],
            entry["mode"] & 0xFFFFFFFF,
            entry["type"],
            b"",
        )

    total_size = cursor
    header = struct.pack(
        HEADER_FMT,
        MAGIC,
        VERSION,
        len(entries),
        total_size,
        b"",
    )

    pre_data = bytearray(header)
    pre_data += table
    if len(pre_data) < table_end:
        raise SystemExit("mkcheaterfs: internal table size error")
    pre_data += b"\0" * (align512(len(pre_data)) - len(pre_data))
    assert len(pre_data) == align512(table_end)
    if len(pre_data) + len(data_chunks) != total_size:
        raise SystemExit("mkcheaterfs: internal size mismatch")

    with open(output, "wb") as handle:
        handle.write(pre_data)
        handle.write(data_chunks)

    return entries, total_size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", help="staged root directory")
    parser.add_argument("output", help="output CheaterFS image")
    args = parser.parse_args()

    entries, total_size = build(args.root, args.output)
    files = sum(1 for e in entries if e["type"] == TYPE_FILE)
    dirs = len(entries) - files
    print(f"CheaterFS archive: {args.output} ({total_size} bytes, "
          f"{files} files, {dirs} dirs)")


if __name__ == "__main__":
    sys.exit(main())

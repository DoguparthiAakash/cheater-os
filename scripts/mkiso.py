#!/usr/bin/env python3
"""Build a bootable ISO 9660 + El Torito (UEFI) image for Cheater OS.

The host toolchain does not include xorriso/mkisofs and macOS's
`hdiutil makehybrid` rejects El Torito options on this system, so this script
writes the small subset of ISO 9660 / Joliet / El Torito needed directly:

  * Primary Volume Descriptor and Joliet Supplementary Volume Descriptor
    with primary path tables (the ISO root mirrors the files in --tree);
  * Boot Record Volume Descriptor pointing at a single-sector El Torito boot
    catalog;
  * a boot catalog whose validation entry declares platform 0xEF (EFI) and
    whose initial/default entry is bootable, no-emulation and points at a
    FAT EFI System Partition image (--boot-image) holding
    EFI/BOOT/BOOTX64.EFI, kernel, boot-args.txt and ramdisk.img.  This is the
    UEFI-spec layout for an EFI-only boot CD (platform 0xEF in the validation
    entry, image size in 512-byte sectors in the initial entry).  It is
    understood by EDK2's PartitionDxe/FatPei El Torito code in QEMU/OVMF and
    VirtualBox's EFI firmware; legacy PC-BIOS intentionally ignores it.

Usage:
    python3 scripts/mkiso.py --tree build/image/iso-tree \
        --boot-image build/image/iso-esp.img \
        --out build/image/cheater-os.iso
"""
from __future__ import annotations

import argparse
import os
import struct
import sys

SECTOR = 2048
VD_SECTOR = 16
SHORT_DATE = bytes([126, 12, 20, 0, 0, 0, 0])  # 2026-12-20 00:00:00 UTC
LONG_DATE = b"2026122000000000\x00"
UNSET_DATE = b"0000000000000000\x00"


def both16(v: int) -> bytes:
    return struct.pack("<H", v) + struct.pack(">H", v)


def both32(v: int) -> bytes:
    return struct.pack("<I", v) + struct.pack(">I", v)


def pad_ascii(s: str, n: int, fill: bytes = b" ") -> bytes:
    b = s.encode("ascii")
    if len(b) > n:
        raise ValueError(f"field too long: {s!r}")
    return b + fill * (n - len(b))


def pad_ucs2(s: str, n_bytes: int) -> bytes:
    b = s.encode("utf-16-be")
    if len(b) > n_bytes:
        raise ValueError(f"Joliet field too long: {s!r}")
    pad = b"\x00 "
    return b + pad * ((n_bytes - len(b)) // 2)


class Entry:
    def __init__(self, name: str, is_dir: bool, parent: "Entry | None" = None,
                 data: bytes | None = None):
        self.name = name
        self.is_dir = is_dir
        self.parent = parent
        self.children: list[Entry] = []
        self.data = data
        self.lba = 0                      # files and boot image use this
        self.dir_lba: dict[str, int] = {}  # directories: per tree
        self.dir_size: dict[str, int] = {}
        self.number = 0


def scan_tree(root: str) -> Entry:
    top = Entry("", True)

    def walk(dirpath: str, node: Entry) -> None:
        for name in sorted(os.listdir(dirpath)):
            if name == ".DS_Store":
                continue
            full = os.path.join(dirpath, name)
            if os.path.isdir(full):
                child = Entry(name, True, node)
                node.children.append(child)
                walk(full, child)
            elif os.path.isfile(full):
                with open(full, "rb") as f:
                    data = f.read()
                node.children.append(Entry(name, False, node, data))
            else:
                raise SystemExit(f"mkiso: unsupported file type: {full}")

    walk(root, top)
    return top


def primary_name(name: str) -> str:
    """Strict ISO 9660 level-1 style identifier (uppercase, safe chars)."""
    out = []
    for ch in name.upper():
        if ("A" <= ch <= "Z") or ("0" <= ch <= "9") or ch in "_.-":
            out.append(ch if ch != "-" else "_")
        else:
            out.append("_")
    s = "".join(out)
    if len(s) > 30:
        s = s[:30]
    return s


def entry_ident(entry: Entry, tree: str) -> bytes:
    if tree == "joliet":
        return entry.name.encode("utf-16-be")
    if entry.is_dir:
        return primary_name(entry.name).encode("ascii")
    return (primary_name(entry.name) + ";1").encode("ascii")


def dir_record(ident: bytes, extent: int, length: int, is_dir: bool) -> bytes:
    n = len(ident)
    rec_len = 33 + n
    if rec_len % 2:
        rec_len += 1
    if rec_len > 255:
        raise ValueError("directory record too long")
    r = bytearray(rec_len)
    r[0] = rec_len
    r[1] = 0  # extended attribute record length
    r[2:10] = both32(extent)
    r[10:18] = both32(length)
    r[18:25] = SHORT_DATE
    r[25] = 0x02 if is_dir else 0x00
    r[26] = 0
    r[27] = 0
    r[28:32] = both16(1)
    r[32] = n
    r[33:33 + n] = ident
    return bytes(r)


def dir_entries(d: Entry, tree: str) -> list[tuple[bytes, Entry, bool]]:
    parent = d.parent if d.parent is not None else d
    out: list[tuple[bytes, Entry, bool]] = [
        (b"\x00", d, True),
        (b"\x01", parent, True),
    ]
    kids = sorted(d.children, key=lambda c: entry_ident(c, tree))
    for c in kids:
        out.append((entry_ident(c, tree), c, c.is_dir))
    return out


def saved_record_len(ident: bytes) -> int:
    n = 33 + len(ident)
    return n + (n % 2)


def compute_dir_size(d: Entry, tree: str) -> int:
    off = 0
    for ident, _target, _is_dir in dir_entries(d, tree):
        rl = saved_record_len(ident)
        if (off % SECTOR) + rl > SECTOR:
            off += SECTOR - (off % SECTOR)
        off += rl
    return ((off + SECTOR - 1) // SECTOR) * SECTOR


def collect_dirs(root: Entry) -> list[Entry]:
    order = [root]
    i = 0
    while i < len(order):
        d = order[i]
        i += 1
        dirs = sorted((c for c in d.children if c.is_dir), key=lambda c: c.name)
        order.extend(dirs)
    return order


def assign_numbers(order: list[Entry]) -> None:
    for idx, d in enumerate(order, 1):
        d.number = idx


def collect_files(root: Entry) -> list[Entry]:
    files: list[Entry] = []

    def walk(d: Entry, prefix: str) -> None:
        for c in sorted(d.children, key=lambda x: (not x.is_dir, x.name)):
            path = f"{prefix}/{c.name}" if prefix else c.name
            if c.is_dir:
                walk(c, path)
            else:
                c.path = path  # type: ignore[attr-defined]
                files.append(c)

    walk(root, "")
    files.sort(key=lambda c: c.path)  # type: ignore[attr-defined]
    return files


def path_table(order: list[Entry], tree: str, big_endian: bool) -> bytes:
    out = bytearray()
    for d in order:
        if d.parent is None:
            ident = b"\x00"
            parent_num = d.number
        else:
            ident = entry_ident(d, tree)
            parent_num = d.parent.number
        out += bytes([len(ident), 0])
        endian = ">" if big_endian else "<"
        out += struct.pack(endian + "I", d.dir_lba[tree])
        out += struct.pack(endian + "H", parent_num)
        out += ident
        if len(ident) % 2:
            out += b"\x00"
    return bytes(out)


def build_volume_descriptor(vd_type: int, joliet: bool, vol_space: int,
                            pt_size: int, lpt_lba: int, mpt_lba: int,
                            root: Entry) -> bytes:
    d = bytearray(SECTOR)
    d[0] = vd_type
    d[1:6] = b"CD001"
    d[6] = 1
    d[7] = 0
    if joliet:
        d[8:40] = pad_ucs2("CHEATEROS", 32)
        d[40:72] = pad_ucs2("CHEATER_OS", 32)
        d[88:91] = b"%/E"
    else:
        d[8:40] = pad_ascii("CHEATEROS", 32)
        d[40:72] = pad_ascii("CHEATER_OS", 32)
    d[80:88] = both32(vol_space)
    d[120:124] = both16(1)
    d[124:128] = both16(1)
    d[128:132] = both16(SECTOR)
    d[132:140] = both32(pt_size)
    d[140:144] = struct.pack("<I", lpt_lba)
    d[144:148] = struct.pack("<I", 0)
    d[148:152] = struct.pack(">I", mpt_lba)
    d[152:156] = struct.pack(">I", 0)
    root_rec = dir_record(b"\x00", root.dir_lba["joliet" if joliet else "primary"],
                          root.dir_size["joliet" if joliet else "primary"], True)
    if len(root_rec) != 34:
        raise AssertionError("root directory record must be 34 bytes")
    d[156:190] = root_rec
    d[190:318] = pad_ascii("CHEATER_OS", 128)
    d[318:446] = pad_ascii("CHEATER_OS", 128)
    d[446:574] = pad_ascii("CHEATER_OS", 128)
    d[574:702] = pad_ascii("CHEATER_OS_MKISO", 128)
    d[702:739] = b" " * 37
    d[740:777] = b" " * 37
    d[778:815] = b" " * 37
    d[813:830] = LONG_DATE
    d[830:847] = LONG_DATE
    d[847:864] = UNSET_DATE
    d[864:881] = UNSET_DATE
    d[881] = 1
    return bytes(d)


def build_boot_record(catalog_lba: int) -> bytes:
    d = bytearray(SECTOR)
    d[0] = 0
    d[1:6] = b"CD001"
    d[6] = 1
    ident = b"EL TORITO SPECIFICATION"
    d[7:39] = ident + b"\x00" * (32 - len(ident))
    # bytes 39..70: boot identifier (zero)
    struct.pack_into("<I", d, 71, catalog_lba)
    return bytes(d)


def build_catalog(boot_lba: int, sector_count: int, ident_text: bytes) -> bytes:
    cat = bytearray(SECTOR)

    # Validation entry: platform 0xEF marks an EFI System Partition image.
    val = bytearray(32)
    val[0] = 0x01
    val[1] = 0xEF
    val[4:4 + len(ident_text[:24])] = ident_text[:24]
    val[30] = 0x55
    val[31] = 0xAA
    total = sum(struct.unpack("<16H", val)) & 0xFFFF
    checksum = (-total) & 0xFFFF
    struct.pack_into("<H", val, 28, checksum)
    if (sum(struct.unpack("<16H", val)) & 0xFFFF) != 0:
        raise AssertionError("El Torito validation checksum is invalid")
    cat[0:32] = val

    # Initial/default entry: the EFI System Partition FAT image, no emulation.
    # SectorCount is the image size in 512-byte sectors (must fit in 16 bits,
    # so the FAT image is capped below 32 MiB by make_iso).
    entry = bytearray(32)
    entry[0] = 0x88  # bootable
    entry[1] = 0x00  # no emulation: firmware mounts the image as an ESP
    struct.pack_into("<H", entry, 2, 0)  # load segment (unused by EFI)
    entry[4] = 0  # system type (unused by EFI)
    entry[5] = 0
    struct.pack_into("<H", entry, 6, sector_count)
    struct.pack_into("<I", entry, 8, boot_lba)
    cat[32:64] = entry
    # Remaining catalog bytes stay zero; no further sections follow.
    return bytes(cat)


def make_iso(tree_dir: str, boot_image: str, out_path: str,
             ident: str = "Cheater OS 0.1.0") -> dict:
    root = scan_tree(tree_dir)
    with open(boot_image, "rb") as f:
        boot_data = f.read()
    if len(boot_data) % 512 != 0 or len(boot_data) < 1024:
        raise SystemExit("mkiso: boot image size must be a multiple of 512 bytes")
    sector_count = len(boot_data) // 512
    if sector_count < 2 or sector_count > 0xFFFF:
        raise SystemExit(
            f"mkiso: boot image is {len(boot_data)} bytes; El Torito sector "
            "count must be between 2 and 65535 (<= 32 MiB - 1 KiB)")
    boot_sectors = (len(boot_data) + SECTOR - 1) // SECTOR

    order = collect_dirs(root)
    assign_numbers(order)
    files = collect_files(root)

    dir_sizes = {
        tree: {id(d): compute_dir_size(d, tree) for d in order}
        for tree in ("primary", "joliet")
    }

    next_lba = VD_SECTOR + 4  # PVD, Boot Record, SVD, terminator

    pts: dict[tuple[str, str], bytes] = {}

    def pt_size_estimate(tree: str, big_endian: bool) -> int:
        size = 0
        for d in order:
            if d.parent is None:
                ident_len = 1
            else:
                ident_len = len(entry_ident(d, tree))
            size += 8 + ident_len + (ident_len % 2)
        return size

    pt_lba: dict[tuple[str, str], int] = {}
    pt_nsectors: dict[tuple[str, str], int] = {}
    for tree in ("primary", "joliet"):
        for endian in ("L", "M"):
            size = pt_size_estimate(tree, endian == "M")
            nsect = max(1, (size + SECTOR - 1) // SECTOR)
            pt_lba[(tree, endian)] = next_lba
            pt_nsectors[(tree, endian)] = nsect
            next_lba += nsect

    # Assign directory extents (primary tree, then Joliet tree).
    for tree in ("primary", "joliet"):
        for d in order:
            d.dir_lba[tree] = next_lba
            d.dir_size[tree] = dir_sizes[tree][id(d)]
            next_lba += d.dir_size[tree] // SECTOR

    catalog_lba = next_lba
    next_lba += 1

    # File data extents are shared by both directory trees.
    for f in files:
        f.lba = next_lba
        next_lba += max(1, (len(f.data) + SECTOR - 1) // SECTOR) if f.data else 0

    boot_lba = next_lba
    next_lba += boot_sectors
    total_sectors = next_lba

    # Build path tables now that directory LBAs exist.
    for tree in ("primary", "joliet"):
        for endian, big in (("L", False), ("M", True)):
            pts[(tree, endian)] = path_table(order, tree, big)

    img = bytearray(total_sectors * SECTOR)

    def put(lba: int, data: bytes) -> None:
        off = lba * SECTOR
        if off + len(data) > len(img):
            raise AssertionError("write past end of image")
        img[off:off + len(data)] = data

    # Pack directory contents.
    for tree in ("primary", "joliet"):
        for d in order:
            out = bytearray()
            for ident_bytes, target, is_dir in dir_entries(d, tree):
                if is_dir:
                    extent = target.dir_lba[tree]
                    length = target.dir_size[tree]
                else:
                    extent = target.lba
                    length = len(target.data) if target.data is not None else 0
                rec = dir_record(ident_bytes, extent, length, is_dir)
                if (len(out) % SECTOR) + len(rec) > SECTOR:
                    out += b"\x00" * (SECTOR - (len(out) % SECTOR))
                out += rec
            if len(out) % SECTOR:
                out += b"\x00" * (SECTOR - (len(out) % SECTOR))
            if len(out) != d.dir_size[tree]:
                raise AssertionError(
                    f"directory size mismatch for {d.name!r} ({tree})")
            put(d.dir_lba[tree], bytes(out))

    # Path tables.
    for tree in ("primary", "joliet"):
        for endian in ("L", "M"):
            data = pts[(tree, endian)]
            put(pt_lba[(tree, endian)], data)

    # File contents.
    for f in files:
        if f.data:
            put(f.lba, f.data)

    # Boot image (FAT ESP).
    put(boot_lba, boot_data)

    # Volume descriptors.
    pvd = build_volume_descriptor(
        1, False, total_sectors, len(pts[("primary", "L")]),
        pt_lba[("primary", "L")], pt_lba[("primary", "M")], root)
    svd = build_volume_descriptor(
        2, True, total_sectors, len(pts[("joliet", "L")]),
        pt_lba[("joliet", "L")], pt_lba[("joliet", "M")], root)
    br = build_boot_record(catalog_lba)
    term = bytearray(SECTOR)
    term[0] = 0xFF
    term[1:6] = b"CD001"
    term[6] = 1
    put(16, pvd)
    put(17, br)
    put(18, svd)
    put(19, bytes(term))

    cat = build_catalog(boot_lba, sector_count, ident.encode("ascii"))
    put(catalog_lba, cat)

    tmp = out_path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(img)
    os.replace(tmp, out_path)
    return verify_iso(out_path)


def verify_iso(path: str) -> dict:
    size = os.path.getsize(path)
    if size % SECTOR:
        raise SystemExit("ISO size is not a multiple of 2048")
    sectors = size // SECTOR
    with open(path, "rb") as f:
        f.seek(VD_SECTOR * SECTOR)
        pvd = f.read(SECTOR)
        if pvd[0] != 1 or pvd[1:6] != b"CD001":
            raise SystemExit("missing ISO 9660 primary volume descriptor")
        vol_space = struct.unpack_from("<I", pvd, 80)[0]
        if vol_space != sectors:
            raise SystemExit(f"PVD volume space {vol_space} != file sectors {sectors}")
        f.seek(17 * SECTOR)
        br = f.read(SECTOR)
        if br[0] != 0 or br[1:6] != b"CD001":
            raise SystemExit("missing El Torito boot record descriptor")
        if not br[7:39].startswith(b"EL TORITO SPECIFICATION"):
            raise SystemExit("boot record lacks El Torito specification id")
        cat_lba = struct.unpack_from("<I", br, 71)[0]
        f.seek(cat_lba * SECTOR)
        cat = f.read(SECTOR)
        if cat[0] != 0x01 or cat[30] != 0x55 or cat[31] != 0xAA:
            raise SystemExit("invalid El Torito validation entry")
        if cat[1] != 0xEF:
            raise SystemExit("El Torito validation entry is not platform EFI (0xEF)")
        if sum(struct.unpack("<16H", cat[:32])) & 0xFFFF:
            raise SystemExit("El Torito catalog checksum mismatch")

        # Scan sections for a bootable EFI (0xEF) entry.
        entries: list[tuple[int, int, int]] = []  # (platform, sector_count, lba)
        # Initial/default entry inherits validation platform (0x00 here).
        init = cat[32:64]
        if init[0] == 0x88 and struct.unpack_from("<I", init, 8)[0] != 0:
            entries.append((cat[1], struct.unpack_from("<H", init, 6)[0],
                            struct.unpack_from("<I", init, 8)[0]))
        pos = 64
        platform = cat[1]
        while pos + 32 <= SECTOR:
            ind = cat[pos]
            if ind in (0x90, 0x91):
                platform = cat[pos + 1]
                count = struct.unpack_from("<H", cat, pos + 2)[0]
                pos += 32
                for _ in range(count):
                    if pos + 32 > SECTOR:
                        break
                    e = cat[pos:pos + 32]
                    if e[0] == 0x88 and struct.unpack_from("<I", e, 8)[0] != 0:
                        entries.append((platform,
                                        struct.unpack_from("<H", e, 6)[0],
                                        struct.unpack_from("<I", e, 8)[0]))
                    pos += 32
                if ind == 0x91:
                    break
            else:
                # Not a section header we understand; stop scanning.
                break
        efi = [e for e in entries if e[0] == 0xEF]
        if not efi:
            raise SystemExit("El Torito catalog has no bootable EFI entry")
        _plat, sec_count, boot_lba = efi[0]
        if sec_count == 0 or sec_count == 1:
            raise SystemExit("EFI section entry has invalid sector count")
        boot_off = boot_lba * SECTOR
        if boot_off + sec_count * 512 > size:
            raise SystemExit("El Torito boot image extends past end of ISO")
        f.seek(boot_off)
        fat = f.read(512)
        if fat[510:512] != b"\x55\xaa" or fat[0] not in (0xEB, 0xE9):
            raise SystemExit("El Torito EFI boot image is not a FAT volume")
        bps = struct.unpack_from("<H", fat, 11)[0]
        if bps != 512:
            raise SystemExit("EFI boot FAT sector size is not 512")
        label = fat[43:54].decode("ascii", "replace").strip()
    return {
        "path": path,
        "bytes": size,
        "sectors": sectors,
        "catalog_lba": cat_lba,
        "boot_lba": boot_lba,
        "boot_sectors": sec_count,
        "boot_bytes": sec_count * 512,
        "fat_label": label,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tree", help="directory tree to place in the ISO filesystem")
    ap.add_argument("--boot-image", help="FAT ESP image for the El Torito EFI entry")
    ap.add_argument("--out", help="output .iso path")
    ap.add_argument("--ident", default="Cheater OS 0.1.0",
                    help="El Torito catalog identification string")
    ap.add_argument("--verify", metavar="ISO",
                    help="only verify an existing ISO image")
    args = ap.parse_args()

    if args.verify:
        info = verify_iso(args.verify)
        print("ISO verified: {path}".format(**info))
        print("  size:        {bytes} bytes ({sectors} x 2048)".format(**info))
        print("  boot catalog LBA {catalog_lba}, EFI image LBA {boot_lba} "
              "({boot_sectors} x 512 bytes, FAT label {fat_label!r})".format(**info))
        return 0

    if not (args.tree and args.boot_image and args.out):
        ap.error("--tree, --boot-image and --out are required (or use --verify)")
    info = make_iso(args.tree, args.boot_image, args.out, args.ident)
    print("ISO built and verified: {path}".format(**info))
    print("  size:        {bytes} bytes ({sectors} x 2048)".format(**info))
    print("  boot catalog LBA {catalog_lba}, EFI image LBA {boot_lba} "
          "({boot_sectors} x 512 bytes, FAT label {fat_label!r})".format(**info))
    return 0


if __name__ == "__main__":
    sys.exit(main())

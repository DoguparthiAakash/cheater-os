#!/usr/bin/env python3
"""Read-only validation of staged Cheater OS UEFI boot assets.

No host disks, partitions or firmware variables are accessed. Does not prove boot.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class ValidationError(ValueError):
    pass


def validate_efi(data: bytes) -> None:
    if len(data) < 0x40 or data[:2] != b'MZ':
        raise ValidationError('EFI loader has no DOS MZ header')
    pe_offset = struct.unpack_from('<I', data, 0x3C)[0]
    if pe_offset < 64 or pe_offset > len(data) - 94 or data[pe_offset:pe_offset + 4] != b'PE\0\0':
        raise ValidationError('EFI loader has no valid PE signature')
    optional_size, = struct.unpack_from('<H', data, pe_offset + 20)
    if optional_size < 70 or pe_offset + 24 + optional_size > len(data):
        raise ValidationError('EFI loader has a truncated optional header')
    machine, = struct.unpack_from('<H', data, pe_offset + 4)
    magic, = struct.unpack_from('<H', data, pe_offset + 24)
    if machine != 0x8664 or magic != 0x20B:
        raise ValidationError('EFI loader is not PE32+ x86_64')
    subsystem, = struct.unpack_from('<H', data, pe_offset + 24 + 68)
    if subsystem != 10:
        raise ValidationError('PE subsystem is not EFI application (10)')


def validate_kernel(data: bytes) -> None:
    if len(data) < 32:
        raise ValidationError('kernel too small for Mach-O header')
    magic, cpu, subtype, filetype = struct.unpack_from('<IIII', data)
    if magic != 0xFEEDFACF or cpu != 0x01000007 or filetype != 2:
        raise ValidationError('kernel must be an x86_64 Mach-O executable')


def validate_xnu_kernel(data: bytes) -> None:
    """Check release-specific evidence in addition to the executable header."""
    validate_kernel(data)
    ncmds, command_bytes = struct.unpack_from('<II', data, 16)
    if not ncmds or ncmds > command_bytes // 8 or command_bytes > len(data) - 32:
        raise ValidationError('kernel has no valid Mach-O load command table')
    off = 32
    found_text = False
    for _ in range(ncmds):
        if off + 8 > 32 + command_bytes:
            raise ValidationError('kernel load command is truncated')
        cmd, size = struct.unpack_from('<II', data, off)
        if size < 8 or size % 8 or off + size > 32 + command_bytes:
            raise ValidationError('kernel load command has invalid size')
        if cmd == 0x19 and size >= 72 and data[off+8:off+24].rstrip(b'\0') == b'__TEXT':
            found_text = True
        off += size
    if off != 32 + command_bytes or not found_text:
        raise ValidationError('kernel is missing a complete __TEXT segment')
    if b'Darwin Kernel Version' not in data:
        raise ValidationError('XNU kernel version banner missing')


def inspect(staging: Path, require_xnu: bool = False) -> dict:
    expected = {
        'loader': staging / 'EFI/BOOT/BOOTX64.EFI',
        'kernel': staging / 'EFI/BOOT/kernel',
        'boot_args': staging / 'EFI/BOOT/boot-args.txt',
        'ramdisk': staging / 'ramdisk.img',
    }
    records = {}
    for name, path in expected.items():
        if not path.is_file() or path.is_symlink():
            raise ValidationError(f'{name} missing or symlink: {path}')
        data = path.read_bytes()
        if not data:
            raise ValidationError(f'{name} empty: {path}')
        if name == 'loader':
            validate_efi(data)
        elif name == 'kernel':
            if require_xnu:
                validate_xnu_kernel(data)
            else:
                validate_kernel(data)
        elif name == 'boot_args':
            if b'\0' in data or len(data) > 4096:
                raise ValidationError('boot arguments must be non-NUL text <= 4096 bytes')
            try:
                args = data.decode('utf-8').strip()
            except UnicodeDecodeError as exc:
                raise ValidationError('boot arguments must be UTF-8') from exc
            if not args:
                raise ValidationError('boot arguments empty')
        records[name] = {'size_bytes': len(data), 'sha256': hashlib.sha256(data).hexdigest(), 'path': str(path.relative_to(staging))}
    return {'schema_version': 1, 'status': 'validated', 'note': 'Static format checks only; boot not verified', 'files': records}


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--staging', type=Path, default=ROOT / 'build/image/esp')
    p.add_argument('--require-xnu', action='store_true', help='also check Mach-O load commands and XNU version banner')
    p.add_argument('--json', action='store_true', help='write machine-readable report to stdout')
    a = p.parse_args(argv)
    try:
        report = inspect(a.staging.resolve(), require_xnu=a.require_xnu)
    except (OSError, ValidationError) as exc:
        print(f'image verification failed: {exc}', file=sys.stderr)
        return 1
    if a.json:
        print(json.dumps(report, indent=2, sort_keys=True))
    else:
        for name, info in report['files'].items():
            print(f"[pass] {name}: {info['size_bytes']} bytes sha256={info['sha256']}")
        print('Staged image formats valid; boot not verified.')
    return 0


if __name__ == '__main__':
    sys.exit(main())

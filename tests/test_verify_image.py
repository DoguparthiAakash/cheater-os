"""Portable, dependency-free static image-verifier regression tests."""
from __future__ import annotations

import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / 'scripts/verify-image.py'
spec = importlib.util.spec_from_file_location('cheater_verify_image', SCRIPT)
module = importlib.util.module_from_spec(spec)
assert spec and spec.loader
spec.loader.exec_module(module)


def efi(*, machine=0x8664, subsystem=10):
    data = bytearray(512)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 0x3C, 0x80)
    data[0x80:0x84] = b'PE\0\0'
    struct.pack_into('<H', data, 0x84, machine)
    struct.pack_into('<H', data, 0x94, 0xF0)
    struct.pack_into('<H', data, 0x98, 0x20B)
    struct.pack_into('<H', data, 0x98 + 68, subsystem)
    return bytes(data)


def kernel():
    return struct.pack('<IIII', 0xFEEDFACF, 0x01000007, 3, 2) + bytes(32)


class ImageVerifierTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.stage = Path(self.tmp.name)
        boot = self.stage / 'EFI/BOOT'
        boot.mkdir(parents=True)
        (boot / 'BOOTX64.EFI').write_bytes(efi())
        (boot / 'kernel').write_bytes(kernel())
        (boot / 'boot-args.txt').write_text('-v serial=3\n', encoding='utf-8')
        (self.stage / 'ramdisk.img').write_bytes(b'payload')

    def test_valid_staging(self):
        result = module.inspect(self.stage)
        self.assertEqual(set(result['files']), {'loader', 'kernel', 'boot_args', 'ramdisk'})
        self.assertEqual(len(result['files']['kernel']['sha256']), 64)

    def test_require_xnu_rejects_header_only_kernel(self):
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage, require_xnu=True)

    def test_reject_wrong_efi_cpu(self):
        (self.stage / 'EFI/BOOT/BOOTX64.EFI').write_bytes(efi(machine=0x14c))
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage)

    def test_reject_wrong_subsystem(self):
        (self.stage / 'EFI/BOOT/BOOTX64.EFI').write_bytes(efi(subsystem=3))
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage)

    def test_reject_truncated_efi(self):
        with self.assertRaises(module.ValidationError):
            module.validate_efi(efi()[:160])

    def test_reject_wrong_kernel(self):
        (self.stage / 'EFI/BOOT/kernel').write_bytes(b'ELF' + bytes(64))
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage)

    def test_reject_missing_ramdisk(self):
        (self.stage / 'ramdisk.img').unlink()
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage)

    def test_reject_boot_args_nul(self):
        (self.stage / 'EFI/BOOT/boot-args.txt').write_bytes(b'-v\0')
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage)

    def test_reject_symlink(self):
        path = self.stage / 'ramdisk.img'
        path.unlink()
        path.symlink_to(self.stage / 'EFI/BOOT/kernel')
        with self.assertRaises(module.ValidationError):
            module.inspect(self.stage)


if __name__ == '__main__':
    unittest.main()

# Booting Cheater OS

## Firmware and media

The first target is QEMU with OVMF/EDK2 x86_64 firmware. No host disk, host
EFI variable store or host boot loader is touched.

Media layout:

```
esp.img (FAT, GPT or plain FAT image)
└── EFI/
    └── BOOT/
        ├── BOOTX64.EFI     xnu-loader
        └── kernel          Mach-O XNU kernel
ramdisk.img                 raw HFS+ root filesystem
```

`xnu-loader` searches every SimpleFileSystem volume for
`\EFI\BOOT\kernel` and `\ramdisk.img`. It can also fetch them over TFTP, but
Cheater OS uses local media for reproducible tests.

## Loader responsibilities

PureDarwin `xnu-loader` performs the following, all of which are non-trivial:

1. Open the kernel file from the ESP.
2. Parse the Mach-O header, segments and entry point.
3. Reserve a contiguous physical region below 2 GB for the kernel.
4. Copy segments to their physical addresses and apply the KASLR slide.
5. Build the XNU `boot_args` structure and device tree.
6. Load `ramdisk.img` into low memory and append `rd=` to the boot arguments.
7. Exit UEFI boot services.
8. Switch through 32-bit mode into the XNU entry point with the expected
   register state.

Cheater OS does not modify the loader's boot ABI. If a loader change is needed
it will be stored as a patch and documented here.

## QEMU invocation

`make run` uses the installed QEMU and EDK2 firmware:

```sh
qemu-system-x86_64 \
  -machine q35 -m 2048 -smp 2 -cpu max \
  -drive if=pflash,format=raw,readonly=on,file=$QEMU/share/qemu/edk2-x86_64-code.fd \
  -drive if=pflash,format=raw,file=build/image/OVMF_VARS.fd \
  -drive format=raw,file=build/image/esp.img \
  -display none -serial stdio
```

A writable copy of the firmware variable store is kept per image so that the
host firmware state is never mutated. `make debug` adds `-s -S` and leaves the
CPU stopped until a GDB client connects.

## Expected milestones

| Milestone | Evidence |
|---|---|
| Loader starts | Loader serial banner and kernel size |
| Mach-O accepted | Segment table and entry point in the serial log |
| Kernel entry | XNU early boot messages / panic |
| Platform expert | ACPI and interrupt initialization messages |
| Root mount | `md`/HFS+ mount messages |
| PID 1 | `cheater-init: PID 1` banner |
| Shell | `cheater:` prompt and `help` output |

Each row becomes true only when the corresponding serial output has been
captured in `docs/TEST_RESULTS.md`. As of the current commit, the kernel binary
and userspace binaries exist but **no QEMU boot has been achieved**.

## Boot arguments

The loader supplies a minimal boot argument string. Planned first-boot options:

- `-v` for verbose kernel output;
- `serial=3` to force serial console output;
- `rd=md0` (or the ramdisk device the loader selects);
- `debug=0x144` only for troubleshooting.

The exact arguments will be recorded here after a real boot log is obtained.
Do not copy macOS boot arguments blindly; XNU 8020 accepts many but not all.

## Platform kexts

XNU on generic x86_64 needs at least:

- an ACPI platform expert (`PDACPIPlatform` / `IOACPIFamily` from PureDarwin);
- interrupt, timer and console support;
- a root device path for the ramdisk.

These are not yet integrated into the kernel build. The first loader test may
therefore stop early with a kernel panic or a missing-platform message. That is
a valid, documented result: it proves the loader reached XNU.

## Security notes

- OVMF is used without Secure Boot in the first development image.
- No host disk is passed through.
- Networking is disabled in the base `run` target.
- A writable OVMF variable store is generated inside `build/image/`.

# Booting Cheater OS

## Firmware and media

The first target is QEMU with OVMF/EDK2 x86_64 firmware. No host disk, host
EFI variable store or host boot loader is touched.

Media layout:

```
esp.img (FAT, GPT or plain FAT image)
├── EFI/
│   └── BOOT/
│       ├── BOOTX64.EFI     xnu-loader
│       ├── kernel          Mach-O XNU kernel
│       └── boot-args.txt   loader boot arguments
└── ramdisk.img             root device payload
```

`xnu-loader` searches every SimpleFileSystem volume for
`\EFI\BOOT\kernel` and `\ramdisk.img`. It can also fetch them over TFTP, but
Cheater OS uses local media for reproducible tests.

During early bring-up `ramdisk.img` is the static `cheater-init` Mach-O
executable, and the kernel mounts it with its built-in `mockfs` filesystem:
mockfs exposes the root device as `/sbin/launchd`, so XNU's init process is
`cheater-init`. The 64 MB HFS+ image with the full staged directory tree
(`/sbin/cheater-init`, `/bin/csh-cheater`, `/usr/bin/cheaterfetch`, `/etc`)
is still built as `build/rootfs.img`; it is the target for the multi-file root
filesystem path and is not what the current ESP boots.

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

Cheater OS does not change the loader's boot ABI. Loader changes are kept as
patches in `boot/patches/` and applied by `scripts/build-bootloader.sh`:

- `0001-xnu-loader-enable-local-ramdisk.patch` enables `load_ramdisk()` for
  local `ramdisk.img`, publishes its physical range in the `/chosen/memory-map`
  `RAMDisk` property, and appends `rd=md0` to the kernel boot arguments when a
  ramdisk was loaded. The pinned upstream commit had these three pieces
  commented out and its append helper appended only a space instead of
  `" rd=md0"`.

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
| Root mount | `BSD root: md0` and mockfs boot messages |
| PID 1 | `cheater-init: PID 1` banner |
| Shell | `cheater:` prompt and `help` output |

Each row becomes true only when the corresponding serial output has been
captured in `docs/TEST_RESULTS.md`. See that file for the current boot state;
the loader and real XNU kernel boot under QEMU/OVMF.

## Boot arguments

`\EFI\BOOToot-args.txt` supplies `-v debug=0x8 keepsyms=1 serial=3`; when a
ramdisk is found the loader appends `rd=md0` unless an `rd=` argument is
already present. The loader also creates `/chosen/boot-args` and the rest of
the XNU device tree from the EFI environment. Do not copy macOS boot arguments
blindly; XNU 8020 accepts many but not all.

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

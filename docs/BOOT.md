# Booting Cheater OS

## Firmware and media

The first target is QEMU with OVMF/EDK2 x86_64 firmware. No host disk, host
EFI variable store or host boot loader is touched.

Media layout:

```
esp.img (128 MB raw FAT16)
├── EFI/
│   └── BOOT/
│       ├── BOOTX64.EFI     xnu-loader
│       ├── kernel          Mach-O XNU kernel
│       └── boot-args.txt   loader boot arguments
└── ramdisk.img             CheaterFS root archive (mockfs)
```

`xnu-loader` searches every SimpleFileSystem volume for
`\EFI\BOOT\kernel` and `\ramdisk.img`. It can also fetch them over TFTP, but
Cheater OS uses local media for reproducible tests.

`ramdisk.img` is the CheaterFS archive built by `scripts/mkcheaterfs.py` from
the staged root (`build/mockfs.img`). XNU mounts it through its extended
built-in `mockfs` filesystem (patch 0018): mountroot reads the device with
`VNOP_READ`, parses the header and fixed-size entry table, and builds an
in-memory tree with real POSIX modes, fileids, directories, `readdir`, and
`blockmap` extents over the archive. `/sbin/launchd` is stored as a regular-file
copy of `cheater-init`; the archive contains `/bin/csh-cheater`,
`/usr/bin/cheaterfetch`, `/etc/*` and the directory hierarchy. The root `/dev`
node is created by mockfs as the devfs mountpoint and is skipped by the packer.

The 64 MB HFS+ image with the same staged tree (`build/rootfs.img`) is still
built by `make rootfs` for the future HFS+ root path; it is not what the
current ESP boots.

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
  ramdisk was loaded. It also relocates the EFI memory map, splits the
  descriptors overlapping the ramdisk so its pages are `EfiReservedMemoryType`
  (XNU's physical allocator must not reuse them), and fixes the descriptor
  coalescing index so adjacent same-type ranges actually merge. The pinned
  upstream commit had the ramdisk pieces commented out and its append helper
  appended only a space instead of `" rd=md0"`.
- `0002-xnu-loader-relink-when-objects-change.patch` makes the linked
  `BOOTX64.EFI` depend on the actual loader objects, so edits to `xnu-loader`
  are not silently ignored when only the source changes.

## QEMU invocation

`make run` uses the installed QEMU and EDK2 firmware:

```sh
qemu-system-x86_64 \
  -machine q35 -m 2048 -smp 1 -cpu Haswell \
  -drive if=pflash,format=raw,readonly=on,file=$QEMU/share/qemu/edk2-x86_64-code.fd \
  -drive if=pflash,format=raw,file=build/image/OVMF_VARS.fd \
  -drive format=raw,file=build/image/esp.img \
  -display none -serial stdio
```

A writable copy of the firmware variable store is kept per image so that the
host firmware state is never mutated. `make debug` adds `-s -S` and leaves the
CPU stopped until a GDB client connects.

QEMU defaults to `-smp 1` because `CheaterPlatformExpert` is a UP-only
bring-up driver (`ml_set_max_cpus(1)`); override with `QEMU_SMP=<n>` only
after secondary-CPU startup exists. The default CPU is `Haswell`; override
with `QEMU_CPU`.

## Expected milestones

| Milestone | Evidence in `build/logs/qemu-boot26.out` |
|---|---|
| Loader starts | Loader serial banner and kernel size |
| Mach-O accepted | Segment table and entry point in the serial log |
| Kernel entry | XNU early boot messages / panic |
| Platform expert | `CheaterPlatformExpert: max_cpus=1 (UP bring-up)` and I/O Kit registry |
| Root mount | `Added memory device md0/rmd0 ...`, `BSD root: md0, major 1, minor 0` |
| PID 1 | `load_init_program: attempting to load /sbin/launchd`, `cheater-init: PID 1` |
| Shell | `Cheater Shell 0.1.0` banner and `cheater:/$` prompt; `uname`, `ls`, `cat`, `cheaterfetch` produce real output |
| Framebuffer/input | `cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32`, `cheaterinput: /dev/input0 PS/2 ready` |
| Velocity desktop | `velocityd: Velocity desktop ready (1280x800 XRGB, /dev/fb0 + /dev/input0)`; `build/logs/gui-*.png` screenshots; full GUI smoke 21/21 checks pass |

Each row is true only because the corresponding serial output was captured in
`docs/TEST_RESULTS.md`. The real XNU kernel boots under QEMU/OVMF into the
Cheater shell on a multi-file CheaterFS archive.

## Boot arguments

After root mount, `cheater-init` starts `/usr/bin/velocityd` (which uses
`/dev/fb0` and `/dev/input0`) in the background and then starts the serial
`csh-cheater` shell. The desktop's startup evidence is:

```
cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32 at ...
cheaterinput: /dev/input0 PS/2 ready
cheater-init: PID 1
cheater-init: starting /usr/bin/velocityd (Velocity desktop)
cheater-init: starting /bin/csh-cheater
velocityd: Velocity desktop ready (1280x800 XRGB, /dev/fb0 + /dev/input0)
```

The automated GUI smoke test (`python3 scripts/gui-smoke.py`) boots the same
`build/image/esp.img` with a temporary copy of `OVMF_VARS.fd` in `/tmp` and a
monitor socket (`/tmp/cheater-velocity-mon.sock`) to send PS/2 keyboard/mouse
events and request `screendump` PPM captures. It saves PNGs in
`build/logs/gui-*.png` and serial output to `build/logs/qemu-gui-serial.log`.
No host disk or host EFI variable store is modified.

`\EFI\BOOT\boot-args.txt` supplies `-v debug=0x8 keepsyms=1 serial=3`; when a
ramdisk is found the loader appends `rd=md0` unless an `rd=` argument is
already present. The loader also creates `/chosen/boot-args` and the rest of
the XNU device tree from the EFI environment. Do not copy macOS boot arguments
blindly; XNU 8020 accepts many but not all.

The kernel registers the ramdisk device with the permanent physmap
(`patch 0017`): a UEFI-loaded ramdisk can sit above the low memory covered by
`ml_static_ptovirt()`, so `IOFindBSDRoot()` computes the kernel virtual
address as `ramdParms[0] + physmap_base`.

## Platform kexts

A complete x86_64 XNU system eventually needs:

- an ACPI platform expert (`PDACPIPlatform` / `IOACPIFamily` from PureDarwin);
- interrupt, timer and console support;
- a root device path for the ramdisk or disk.

For the first boot these are replaced by the small built-in
`CheaterPlatformExpert` (patch 0007) and the loader-provided memory-disk
device. PDACPIPlatform and IOACPIFamily are still not integrated because they
cannot be built with the Command Line Tools alone.

## Security notes

- OVMF is used without Secure Boot in the first development image.
- No host disk is passed through.
- Networking is disabled in the base `run` target.
- A writable OVMF variable store is generated inside `build/image/`.
- The serial shell is unauthenticated root; it is a development console.

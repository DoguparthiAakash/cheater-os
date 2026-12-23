# Architecture

Cheater OS is a monolithic XNU-based system with a small, independently built
userspace. It is not a Linux distribution and it does not wrap macOS.

```
                 ┌────────────────────────────────────────────┐
                 │                Applications                │
                 │  csh-cheater, cheaterfetch, Velocity UI    │
                 └──────────────────────┬─────────────────────┘
                                        │ Mach-O, raw BSD syscalls
                 ┌──────────────────────┴─────────────────────┐
                 │            Cheater userspace               │
                 │  cheater-init · velocityd · cgfx · shell   │
                 │  libcheater · SDK                          │
                 └──────────────────────┬─────────────────────┘
                                        │ BSD syscall interface
                 ┌──────────────────────┴─────────────────────┐
                 │                 XNU kernel                 │
                 │  Mach IPC · BSD · I/O Kit · platform expert│
                 │  built-in /dev/fb0 + /dev/input0 (0019)    │
                 └──────────────────────┬─────────────────────┘
                                        │ UEFI handoff
                 ┌──────────────────────┴─────────────────────┐
                 │       xnu-loader (UEFI, GNU-EFI)           │
                 └──────────────────────┬─────────────────────┘
                                        │
                 ┌──────────────────────┴─────────────────────┐
                 │             UEFI firmware / OVMF           │
                 └────────────────────────────────────────────┘
```

## Kernel

The kernel is Apple's open-source XNU, pinned to `xnu-8020.140.41`. Its three
subsystems are preserved:

- **Mach** — tasks, threads, virtual memory, ports and IPC.
- **BSD** — processes, file descriptors, VFS, networking, signals and the
  syscall table used by Cheater userspace.
- **I/O Kit** — driver matching, families and the platform expert.

Cheater modifications are confined to version-controlled patches under
`kernel/patches/`. Upstream source is not treated as editable; patches explain
why each change exists. The current root filesystem is a read-only CheaterFS
archive (magic `CHFS0001`, 512-byte header, fixed 256-byte entries, 512-byte
aligned file extents) parsed by extended mockfs at mountroot; `build/mockfs.img`
is packed by `scripts/mkcheaterfs.py` and copied to the ESP as `ramdisk.img`.
The HFS+ image at `build/rootfs.img` is built but not mounted yet.

## Userspace

The first-generation userspace is deliberately freestanding:

- `libraries/libcheater` — types, raw syscall wrappers, string/memory helpers
  and `crt0.S`.
- `userspace/init` — `cheater-init`, the first process. It starts
  `/usr/bin/velocityd` in the background and supervises `csh-cheater` on the
  serial console.
- `userspace/shell` — `csh-cheater`, the Cheater Shell.
- `userspace/cheaterfetch` — system information.
- `userspace/capp` — `capp`, the runtime inspector/launcher for Cheater
  application bundles (`.capp`); `userspace/apps/hello` is the bundled sample.
- `graphics/renderer/cgfx` + `graphics/fonts` — CPU-only 2D renderer, the
  generated OFL Inter glyph atlas for the default UI font, and the 8x16 bitmap
  font used for terminal/mono text.
- `desktop/velocity` — `velocityd`, a single-process compositor providing a
  PureDarwin-adapted interface: translucent menu bar, floating dock,
  right-aligned desktop icons, software cursor, procedural PureDarwin
  wallpapers and Welcome, Terminal, Files, Settings and About windows.
  Applications currently share this process; there is no client protocol or
  shared-memory surface yet.

Programs are static Mach-O x86_64 executables linked with `ld -static -e
_start`. They do not use dyld, libSystem or Apple frameworks. This keeps the
first boot surface small and makes the ABI auditable.

One Darwin ABI detail matters to the syscall layer: XNU's `unix_syscall64`
writes a second return value into `rdx` after every BSD syscall (normally 0).
`libcheater`'s inline `cheater_syscall6` therefore loads the third argument
into `rdx` inside the `syscall` sequence and declares `rdx` clobbered; otherwise
a live value could be zeroed by an earlier syscall (observed as a NULL
dereference after `ioctl` during desktop bring-up). The `fork` return
convention is handled separately: the child is indicated by `rdx=1`.

XNU's `bsd_init` looks for `/sbin/launchd`. The staging tree makes that a
symlink to `cheater-init`, and the CheaterFS packer dereferences it into a
regular-file copy because mockfs has no symlink node type. It is not a
reimplementation of launchd; it performs the PID 1 duties this system needs
today (console setup, fork/exec of the shell, wait and restart). A real service
manager is a later milestone.

## Boot flow

1. UEFI firmware (OVMF/QEMU or VirtualBox EFI) enumerates the FAT ESP and
   runs `EFI/BOOT/BOOTX64.EFI`. In the disk-image path that ESP is
   `build/image/esp.img`; in the ISO path the El Torito boot catalog uses an
   EFI platform (`0xEF`) bootable no-emulation entry that exposes the embedded
   28 MB FAT16 image as the ESP.
2. The loader reads `EFI/BOOT/kernel`, `EFI/BOOT/boot-args.txt` and
   `ramdisk.img` from that ESP (or its own volume's root in the ISO case).
3. It parses the Mach-O, reserves the kernel region, copies segments, builds
   a contiguous EFI memory map in which the ramdisk pages are reserved and
   coalesced, loads the ramdisk into recorded physical pages, builds `boot_args`
   and the device tree (including `/chosen/memory-map` `RAMDisk` and `rd=md0`),
   exits boot services and jumps to XNU.
4. XNU initializes Mach, BSD and I/O Kit (with the built-in
   `CheaterPlatformExpert`), registers the ramdisk as `md0` through the kernel
   physmap, and mounts it with mockfs.
5. Extended mockfs reads the CheaterFS archive from `md0`, builds the in-memory
   file/directory tree plus the `/dev` devfs mountpoint; devfs is mounted over
   `/dev` and `cheater_gfx_init()` (patch 0019) publishes `/dev/fb0` and
   `/dev/input0`. XNU's `load_init_program` loads `/sbin/launchd` (a copy of
   `cheater-init`).
6. `cheater-init` opens `/dev/console`, prints the banner, forks and execs
   `/usr/bin/velocityd` (which opens `/dev/fb0` + `/dev/input0`, loads the CRI
   assets from `/usr/share/velocity/` and paints the desktop), then forks and
   supervises `/bin/csh-cheater` on the serial console, restarting it if it
   exits.

This flow is verified end to end in `build/logs/qemu-boot26.out` and in the
GUI run `build/logs/qemu-gui-serial.log` plus `build/logs/gui-*.png`, and via
the optical path in `build/logs/qemu-iso-serial.log` +
`build/logs/iso-smoke-desktop.png`. The repository does not claim a step
passed because the code exists; VirtualBox execution of the ISO is still
unverified because VirtualBox is not installed on the build host.

## Build layering

```
sources.lock ──► scripts/fetch.py ──► upstream/*
                                      │
scripts/prepare-sdk.sh ───────────────┤ shadow SDK + iig
scripts/build-libfirehose.sh ─────────┤ libfirehose_kernel.a
kernel/patches/*.patch ───────────────┤ XNU build
                                      ▼
                              build/kernel/kernel.release
scripts/build-userspace.sh ──► build/userspace/bin/* (crt/runtime)
scripts/build-graphics.sh ───► build/graphics/{cgfx.o,iso_font.o}
scripts/build-desktop.sh ────► build/userspace/bin/velocityd + build/assets/*.cri
scripts/build-rootfs.sh ─────► build/rootfs/ + build/mockfs.img (CheaterFS)
                               + build/rootfs.img (HFS+ future)
scripts/build-bootloader.sh ─► build/bootloader/BOOTX64.EFI
scripts/build-image.sh ──────► build/image/esp.img
scripts/build-iso.sh + mkiso.py ─► build/image/cheater-os.iso (EFI-only)
```

The shadow SDK exists because XNU's makefiles hard-code a helper
(`availability.pl`) and private header directories that the public Command
Line Tools SDK lacks. The project copies the SDK into `build/sdk-real` and adds
independent replacements there. The host SDK is never modified.

## Design rules

1. Upstream code stays upstream; changes are patches.
2. Every pinned revision is in `sources.lock`.
3. No proprietary Apple binaries, artwork or SDK content.
4. No silent installs and no writes to host disks.
5. Documentation distinguishes *implemented*, *built*, *tested* and *planned*.

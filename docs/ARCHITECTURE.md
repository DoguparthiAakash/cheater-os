# Architecture

Cheater OS is a monolithic XNU-based system with a small, independently built
userspace. It is not a Linux distribution and it does not wrap macOS.

```
                 ┌────────────────────────────────────────────┐
                 │                Applications                │
                 │  csh-cheater, cheaterfetch, Velocity apps  │
                 └──────────────────────┬─────────────────────┘
                                        │ Mach-O, raw BSD syscalls
                 ┌──────────────────────┴─────────────────────┐
                 │            Cheater userspace               │
                 │  cheater-init · libcheater · SDK           │
                 └──────────────────────┬─────────────────────┘
                                        │ BSD syscall interface
                 ┌──────────────────────┴─────────────────────┐
                 │                 XNU kernel                 │
                 │  Mach IPC · BSD · I/O Kit · platform expert│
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
- `userspace/init` — `cheater-init`, the first process.
- `userspace/shell` — `csh-cheater`, the Cheater Shell.
- `userspace/cheaterfetch` — system information.

Programs are static Mach-O x86_64 executables linked with `ld -static -e
_start`. They do not use dyld, libSystem or Apple frameworks. This keeps the
first boot surface small and makes the ABI auditable.

XNU's `bsd_init` looks for `/sbin/launchd`. The staging tree makes that a
symlink to `cheater-init`, and the CheaterFS packer dereferences it into a
regular-file copy because mockfs has no symlink node type. It is not a
reimplementation of launchd; it performs the PID 1 duties this system needs
today (console setup, fork/exec of the shell, wait and restart). A real service
manager is a later milestone.

## Boot flow

1. OVMF enumerates the FAT ESP and runs `EFI/BOOT/BOOTX64.EFI`.
2. The loader reads `EFI/BOOT/kernel` and `ramdisk.img` from the ESP.
3. It parses the Mach-O, reserves the kernel region, copies segments, builds
   a contiguous EFI memory map in which the ramdisk pages are reserved and
   coalesced, loads the ramdisk into recorded physical pages, builds `boot_args`
   and the device tree (including `/chosen/memory-map` `RAMDisk` and `rd=md0`),
   exits boot services and jumps to XNU.
4. XNU initializes Mach, BSD and I/O Kit (with the built-in
   `CheaterPlatformExpert`), registers the ramdisk as `md0` through the kernel
   physmap, and mounts it with mockfs.
5. Extended mockfs reads the CheaterFS archive from `md0`, builds the in-memory
   file/directory tree plus the `/dev` devfs mountpoint, and XNU's
   `load_init_program` loads `/sbin/launchd` (a copy of `cheater-init`).
6. `cheater-init` opens `/dev/console`, prints the banner, forks and execs
   `/bin/csh-cheater` loaded from the same archive, and restarts it if it
   exits.

This flow is verified end to end in `build/logs/qemu-boot26.out`. The
repository does not claim a step passed because the code exists.

## Build layering

```
sources.lock ──► scripts/fetch.py ──► upstream/*
                                      │
scripts/prepare-sdk.sh ───────────────┤ shadow SDK + iig
scripts/build-libfirehose.sh ─────────┤ libfirehose_kernel.a
kernel/patches/*.patch ───────────────┤ XNU build
                                      ▼
                              build/kernel/kernel.release
scripts/build-userspace.sh ──► build/userspace/bin/*
scripts/build-rootfs.sh ─────► build/rootfs/ + build/mockfs.img (CheaterFS)
                               + build/rootfs.img (HFS+ future)
scripts/build-bootloader.sh ─► build/bootloader/BOOTX64.EFI
scripts/build-image.sh ──────► build/image/esp.img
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

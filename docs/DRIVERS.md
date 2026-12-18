# Drivers

## Current state

The real XNU kernel boots in QEMU/OVMF through I/O Kit, `bsd_init`, root mount
and into the Cheater shell (`build/logs/qemu-boot26.out`). No kexts are loaded:
the image is a standalone `MH_EXECUTE` kernel with built-in bring-up support:

- `CheaterPlatformExpert` (patch 0007) is a minimal `IODTPlatformExpert`
  subclass. It satisfies I/O Kit's platform matching, publishes the loader's
  top-level device-tree nubs, and calls `ml_set_max_cpus(1)`; it is UP-only and
  does not implement ACPI, timers or PCI.
- The memory-disk device `md0` exposes the ramdisk loaded by the UEFI boot
  loader. Patch 0017 registers it with the permanent physmap; patch 0014
  guards missing `IOMedia`/`IOBlockStorageDriver` kext meta classes in
  `IOService`.
- The serial 16550 console works for kernel output and userspace
  stdin/stdout (`/dev/console`). The root filesystem is the read-only mockfs
  CheaterFS archive (patch 0018), with devfs mounted over `/dev`.
- There is no AHCI/virtio block driver, HFS+ driver, framebuffer driver,
  keyboard/mouse driver beyond serial input, or network driver in use.

## Platform sources

| Component | Source | Purpose |
|---|---|---|
| `PDACPIPlatform` | PureDarwin | ACPI platform expert for generic x86_64 |
| `IOACPIFamily` | PureDarwin | ACPI family used by the platform expert |

Both are pinned in `sources.lock` and fetched under `upstream/`. They are not
yet built into the kernel image or loaded as kexts because they cannot be built
with the Command Line Tools alone. The built-in `CheaterPlatformExpert` is the
current bring-up substitute; a real ACPI platform expert is the next major
driver milestone.

## Driver model

Cheater drivers use I/O Kit, not a new framework. The intended layout is:

```
drivers/
├── board/           platform and board support
├── storage/         block and filesystem transport
├── input/           keyboard, pointer, serial input
├── display/         framebuffer and mode setting
└── network/         later; not required for first boot
```

Each driver will be a kext or a kernel-linked driver with:

- an `IOClass` and matching dictionaries;
- a documented hardware contract;
- a test in `tests/` or a QEMU device configuration;
- a license header compatible with the rest of the project.

## Virtual hardware

The QEMU target makes driver work reproducible. Planned devices:

- `q35` chipset with AHCI or virtio-blk;
- serial 16550 for console;
- PS/2 or virtio keyboard;
- Bochs/QXL-compatible framebuffer for early graphics;
- e1000 or virtio-net only after the first boot.

## What not to do

- Do not claim a driver works because it compiles.
- Do not copy Apple's proprietary kexts.
- Do not replace I/O Kit with a custom in-kernel framework.
- Do not load unsigned third-party kexts by default; document any development
  exception.

## Milestones

1. [x] Boot XNU with serial output only.
2. [~] Bring-up platform expert reaches root mount (built-in
   `CheaterPlatformExpert`; real ACPI kexts pending).
3. [~] Interrupt/timer path sufficient for a scheduler tick (XNU's built-in
   bring-up path; UP-only, no ACPI AP startup).
4. [~] Memory-disk device for the ramdisk root (`md0` over mockfs CheaterFS;
   no disk/HFS+ driver yet).
5. [x] Serial console input and the first interactive shell.
6. [ ] Framebuffer and input for Velocity.
7. [ ] Networking and storage beyond the boot device.

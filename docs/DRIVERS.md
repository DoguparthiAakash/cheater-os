# Drivers

## Current state

The real XNU kernel boots through VM, scheduler and I/O Kit initialisation in
QEMU/OVMF. I/O Kit matching then panics because no `IOPlatformExpert` subclass
is present; the kernel's own `IOPanicPlatform` matches instead. No
Cheater-specific driver or platform kext is loaded yet.

## Platform sources

| Component | Source | Purpose |
|---|---|---|
| `PDACPIPlatform` | PureDarwin | ACPI platform expert for generic x86_64 |
| `IOACPIFamily` | PureDarwin | ACPI family used by the platform expert |

Both are pinned in `sources.lock` and fetched under `upstream/`. They are not
yet built into the kernel image or loaded as kexts. Connecting the platform
expert is the current boot blocker.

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

1. Boot XNU with serial output only.
2. Add the ACPI platform expert and reach a root mount.
3. Add an interrupt/timer path sufficient for a scheduler tick.
4. Add a block device for the root image.
5. Add serial console input and the first interactive shell.
6. Add framebuffer and input for Velocity.
7. Add networking and storage beyond the boot device.

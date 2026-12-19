# Drivers

## Current state

The real XNU kernel boots in QEMU/OVMF through I/O Kit, `bsd_init`, root mount
and into Cheater userspace (`build/logs/qemu-boot26.out` and
`build/logs/qemu-gui-serial.log`). No kexts are loaded: the image is a
standalone `MH_EXECUTE` kernel with built-in support:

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
- **Display and input (patch 0019)** are provided by the built-in
  `bsd/dev/cheater/cheater_gfx.c`. `bsd_init` calls `cheater_gfx_init()` right
  after `devfs_kernel_mount("/dev")`, which registers two character devices:
  - `/dev/fb0` — linear 32-bit XRGB framebuffer taken from the loader's `vinfo`
    (1280x800, stride 5120 bytes, 4,096,000 bytes on QEMU/OVMF);
  - `/dev/input0` — polled PS/2 keyboard and mouse events from the i8042
    controller.

There is no AHCI/virtio block driver, HFS+ driver or network driver in use.
The framebuffer and input devices are built-in C code, not kexts, so they do
not depend on the kext-loading stack (which is still absent).

## `/dev/fb0` (patch 0019)

Kernel file: `upstream/xnu-8020/bsd/dev/cheater/cheater_gfx.c` (added by
`kernel/patches/0019-xnu-8020-cheater-fb-and-ps2-devices.patch`).

- `read(2)` copies from the linear framebuffer to userspace in 64 KB chunks,
  reporting the real 4 MB frame and clamping at the end.
- `write(2)` treats the framebuffer as a ring: the starting offset is taken
  modulo the frame size and data is copied in chunks of at most 256 KB, so a
  compositor writing one full frame per call always starts at offset 0.
- `ioctl(2)`:
  - `CHEATER_FB_GET_INFO` (`'F'`, 1, `struct cheater_fb_info`,
    in/out) returns width, height, stride, bpp, format (`1` =
    `CHEATER_FB_FORMAT_XRGB8888`), total size and two reserved zeros;
  - `CHEATER_FB_CLEAR` (`'F'`, 2, `u32`, in) writes an opaque 32-bit pixel
    colour over the frame.
- The userspace ABI lives in `libraries/libcheater/include/cheater/fb.h` and
  must stay in sync with the driver. `velocityd` requires 32-bit XRGB, geometry
  no larger than 1280x800, a stride of at least width*4, and a frame that fits
  its static buffer.

## `/dev/input0` (patch 0019)

The i8042 controller is programmed for polling: keyboard and aux clocks are
enabled, keyboard and aux IRQs are disabled, keyboard scancodes are translated
to set 1, and both devices are enabled with `0xF4`. There is no interrupt
handler. Each `read(2)` polls up to 128 bytes from the output port:

- Keyboard bytes become `{type=1 (CHEATER_INPUT_KEY), code=scancode, dx=0,
  dy=0}` (raw set-1 bytes including `0xE0` prefixes; releases have bit 7 set).
- Mouse bytes are assembled into standard three-byte PS/2 packets:
  - byte 0: Y/X overflow, Y/X sign, always-1 bit, middle/right/left buttons;
  - byte 1: X movement (two's complement, 9 bits with sign in byte 0);
  - byte 2: Y movement (positive is up).
  - Packets with either overflow bit (`flags & 0xC0`) set are recorded with
    `dx=0, dy=0` (the motion is dropped); otherwise an event
    `{type=2 (CHEATER_INPUT_MOUSE), code=button mask, dx, dy}` is queued.

Events are queued in a 64-entry circular kernel buffer (`PS2_EVENT_QUEUE`).
`read(2)` returns one 16-byte `struct cheater_input_event`; it polls again once
after a one-tick `tsleep` before returning 0 when nothing is available. The
userspace ABI is `libraries/libcheater/include/cheater/input.h`.

### PS/2 limits observed in QEMU

PS/2 relative deltas are 9-bit signed values and QEMU's PS/2 model splits or
scales large monitor `mouse_move` commands. The emulated device also has a
small byte queue: if the guest does not poll while `velocityd` is busy
repainting, packets are dropped or overflow flags are set. The demo desktop
still works because:

- `velocityd` drains every queued event before repainting, collapsing a burst
  into one frame;
- the full-frame render was optimized to tens of milliseconds (see
  `docs/GRAPHICS.md`);
- the smoke test moves the pointer in steps of at most 48 px, waits for the
  cursor to appear at the expected pixel read back from the framebuffer, and
  resends the remaining delta if a step was lost.

This is a bring-up input path, not a general-purpose HID stack. There is no
keyboard repeat rate configuration, no mouse wheel, no absolute pointer or
tablet support, and no multi-touch.

## Platform sources (still pending)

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

The current framebuffer/input code is a built-in early driver under the XNU
source tree (`bsd/dev/cheater/`), shipped only as a version-controlled patch.
Future kexts will live under a Cheater source directory and follow I/O Kit
class/matching rules. Each driver needs:

- an `IOClass`/matching contract (or a documented built-in exception);
- a documented hardware/ABI contract;
- a reproducible QEMU test in `scripts/` or `tests/`;
- a license header compatible with the rest of the project.

## Virtual hardware

The QEMU target makes driver work reproducible. Current and planned devices:

- `q35` chipset, 2 GB RAM, `-smp 1`, `-cpu Haswell`;
- OVMF/EDK2 firmware, std VGA GOP linear framebuffer exposed as `/dev/fb0`;
- PS/2 keyboard and mouse on the i8042 controller exposed as `/dev/input0`;
- serial 16550 for console and the shell fallback;
- AHCI or virtio-blk and a real HFS+ stack later;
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
6. [x] Framebuffer and input for Velocity (`/dev/fb0`, `/dev/input0`, patch
   0019; polled PS/2, built-in not kext).
7. [ ] Networking and storage beyond the boot device.

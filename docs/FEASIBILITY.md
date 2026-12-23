# Feasibility

This document records what is actually possible with public sources and this
host, and what is not. It is deliberately blunt: a claim belongs here only
after a command produced evidence.

## Host

| Item | Value |
|---|---|
| Machine | Intel x86_64, 4 logical cores, 12 GB RAM |
| OS | macOS 15.8.3 (Darwin 24.6.0) |
| Toolchain | Apple clang 17.0.0, Command Line Tools 16.4 |
| SDK used for XNU | `/Library/Developer/CommandLineTools/SDKs/MacOSX15.5.sdk` (shadow copy) |
| Project disk | APFS, roughly 67 GB free at start |
| QEMU | 11.1.4 with EDK2 x86_64 firmware (`edk2-x86_64-code.fd`) |

The working directory originally offered (`/Volumes/Hard Drive 1/datas`) is an
NTFS volume mounted read-only. The project therefore lives at
`~/cheater-os`; no attempt is made to write to the NTFS volume.

## Kernel base selection

### XNU 11215 (modern) — blocked

The newest public XNU source tree compiles most subsystems but stops at:

```
fatal error: 'TrustCache/API.h' file not found
```

That header and the TXM/PPL interfaces around it are part of Apple's private
Kernel Development Kit, not the public open-source drop. Supplying a fake
header would not produce a correct kernel. XNU 11215 is therefore recorded as
*evaluated and rejected*, with the exact blocker in `docs/TEST_RESULTS.md`.

### XNU 8020.140.41 — selected and built

`xnu-8020.140.41` (commit `27b03b360a988dfd3dfdf34262bb0042026747cc`) is the
newest public XNU release that predates the private TrustCache/TXM dependency
while still supporting x86_64 UEFI machines. It builds with this host after
these narrowly scoped compatibility changes:

1. Drop a clang flag that modern clang removed.
2. Fix two type/return issues that clang 17 diagnoses as errors.
3. Drop two stale IOKit symbol-set export entries whose symbols are not
   emitted by clang 17 (`OSAction_IOUserClient_KernelCompletion` and the
   default `IODataQueueDispatchSource` constructors).

A fourth issue is not a source bug: XNU links `-lfirehose_kernel`, but the
library is supplied by Apple's build system/KDK and is not in the XNU tarball.
The implementation is open source in Apple's libdispatch. Cheater OS builds
`libfirehose_kernel.a` from pinned libdispatch source (Apache-2.0) and installs
the matching private header into the shadow SDK. This is real upstream code,
not a stub.

Result: `build/kernel/kernel.release` is a 16 MB Mach-O 64-bit x86_64
executable. See `docs/TEST_RESULTS.md` for the command and log.

## Boot feasibility

Booting XNU on generic x86_64 UEFI is possible but the hard part is not the
kernel binary. XNU's `pstart` expects:

- a Mach-O kernel loaded at its expected physical/virtual layout;
- a populated `boot_args` structure and device tree;
- platform expert and ACPI support;
- a root filesystem or ramdisk, and an init program.

PureDarwin's `xnu-loader` already implements the UEFI handoff for XNU on
x86_64, including Mach-O parsing, segment loading, `boot_args`, and the
32-bit trampoline. This project pins that loader rather than inventing a new
boot ABI. The GNU-EFI loader and ESP image have been built, and real boots
under QEMU/OVMF have reached userspace.

Getting there required a documented chain of bring-up patches: a built-in
`CheaterPlatformExpert` (0007), early PRNG fallback (0008), optional pthread
kext (0009), commpage publication ordering (0010), TCP Fast Open crypto guard
(0011), enabling mockfs (0012), storage meta-class guards (0014), built-in
SHA-256 fallback (0015), physmap registration of the ramdisk (0017), and a
CheaterFS-aware mockfs root (0018), plus loader ramdisk support and memory-map
reservation in loader patch 0001. Boot 26 (`build/logs/qemu-boot26.out`) proves
the result: XNU mounts `md0` as the root, loads `/sbin/launchd`
(`cheater-init`), forks `/bin/csh-cheater`, and runs commands from a multi-file
CheaterFS archive. The remaining boot limitations (no kexts, UP-only platform
expert, read-only mockfs root, no HFS+) are recorded in
`docs/KNOWN_ISSUES.md`.

## Userspace feasibility

Static Mach-O binaries can call XNU BSD syscalls directly without libSystem or
dyld. This was verified on the host with a hand-written `_start` and
`0x2000000 | SYS_write`. The first Cheater userspace uses exactly this
mechanism:

- `cheater-init` (PID 1 substitute, installed as `/sbin/launchd` as well),
- `csh-cheater` (the Cheater Shell),
- `cheaterfetch`.

They are compiled by `make userspace`, smoke-tested on the host, and have now
been run under the Cheater kernel: boot 26 shows `cheater-init` as PID 1
forking `csh-cheater`, with `uname`, `ls`, `cat /etc/cheater-release`,
`cheaterfetch`, `echo`, `pwd` and `help` producing correct output from the
CheaterFS archive.

One ABI detail learned during bring-up: XNU's raw `fork` syscall returns the
child PID in `rax` to both processes and signals the child via `rdx=1` (as
`thread_set_child()` sets it), not the POSIX `0` result. `libcheater`'s
`cheater_fork()` wrapper converts this using the carry flag and `rdx`.

## Graphics and desktop feasibility

Apple's WindowServer, CoreAnimation and Metal are not open source and are not
used. Cheater OS provides its own software-rendered graphics stack (cgfx) and
compositor (Velocity) in userspace. This was treated as independent of the
kernel boot milestone and does not require proprietary frameworks; it is now
implemented and verified in QEMU. A built-in kernel driver (patch 0019)
exposes the UEFI GOP linear framebuffer as `/dev/fb0` and polled i8042 PS/2
keyboard/mouse events as `/dev/input0`; `velocityd` renders a 1280x800 desktop
with a top bar, dock, desktop icons, cursor, window management and five
in-process apps. `python3 scripts/gui-smoke.py` drives real keyboard/mouse
input and verifies 21 framebuffer screenshots in QEMU/OVMF. Performance under
QEMU TCG is about 42-69 ms render + 9-16 ms presentation per warm full frame
(roughly 12-20 fps during input repaints), not 60 fps; there is no GPU backend,
damage tracking, double buffering or separate-client protocol yet.

## Security model

The initial boot is a development configuration. It does not claim SIP,
FileVault, notarization, secure boot trust chains or Apple T2/SEP support.
Those require platform firmware and private interfaces that are out of scope
for the first releases. The project documents its actual security posture in
`docs/SECURITY.md` rather than inheriting Apple marketing claims.

## Bottom line

- A real XNU 8020 kernel is built and boots in QEMU/OVMF.
- Real static Mach-O userspace is built, host-tested, and runs under Cheater.
- The kernel mounts a read-only CheaterFS archive through mockfs, starts
  `cheater-init` as PID 1, and runs the `csh-cheater` shell with real file
  access (`build/logs/qemu-boot26.out`).
- A real ACPI platform expert, loadable kexts (corecrypto, pthread, storage,
  HFS+) and SMP remain future work and are honestly listed as such.
- Graphics and desktop are implemented in userspace: kernel `/dev/fb0` and
  `/dev/input0`, cgfx software renderer, and the Velocity compositor with a
  PureDarwin-adapted interface and procedural wallpapers; the QEMU GUI smoke
  test passes 25 screenshots and 45 checks (`build/logs/gui-*.png`).
- Host tests pass (`make test`), including CRI assets, patch 0019, the
  CheaterFS archive-format test, desktop archive contents and host preview.

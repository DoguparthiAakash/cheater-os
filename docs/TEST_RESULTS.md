# Test Results

Environment: macOS 15.8.3 x86_64, Apple clang 17.0.0, QEMU 11.1.4.
All results below were produced on the project host. Commands are reproducible
from a fresh checkout unless noted.

## 2026-12-11 — XNU 11215 feasibility

Command (in a separate investigation tree):

```sh
make ARCH_CONFIGS=X86_64 KERNEL_CONFIGS=RELEASE ...
```

Result: **FAILED**, expected. First blocker:

```
fatal error: 'TrustCache/API.h' file not found
```

Conclusion: the public source drop requires private KDK/TXM interfaces. XNU
11215 is not used.

## 2026-12-11 — XNU 8020 build

Toolchain preparation:

```sh
make toolchain
```

This prepared `build/sdk-real`, built `build/toolchain/bin/iig`, and built
`build/sdk-real/usr/local/lib/kernel/libfirehose_kernel.a` from libdispatch.

Kernel build:

```sh
cd upstream/xnu-8020
make ARCH_CONFIGS=X86_64 KERNEL_CONFIGS=RELEASE \
     SDKROOT=$PWD/../../build/sdk-real \
     RC_DARWIN_KERNEL_VERSION=20.6.0 \
     BUILD_LTO=0 BUILD_WERROR=0 PYTHON=/usr/bin/python3 -j4
```

Result: **PASS**, exit 0. Log: `build/logs/xnu8020-build-7.log`.

```
built kernel at .../BUILD/obj/RELEASE_X86_64//kernel
  SUPPORTED_KPI x86_64
  SYMSET BSDKernel (x86_64)
  SYMSET IOKit (x86_64)
  SYMSET Libkern (x86_64)
  SYMSET Mach (x86_64)
  SYMSET Private (x86_64)
EXIT=0
```

Binary verification:

```sh
file build/kernel/kernel.release
# Mach-O 64-bit executable x86_64

otool -hv build/kernel/kernel.release
# MH_MAGIC_64 X86_64 ALL EXECUTE 21 5088 NOUNDEFS PIE
```

Size: 16 MB stripped, 21 MB unstripped. This is a real XNU kernel, not a mock.

## 2026-12-11 — libfirehose_kernel

```sh
nm -g build/sdk-real/usr/local/lib/kernel/libfirehose_kernel.a | grep firehose
```

Defined symbols (Mach-O leading underscore shown):

```
___firehose_buffer_create
___firehose_buffer_tracepoint_flush
___firehose_buffer_tracepoint_reserve
___firehose_kernel_configuration_valid
___firehose_merge_updates
```

The archive links successfully into the kernel.

## 2026-12-11 — Userspace build

```sh
make userspace
```

Result: **PASS** for all three programs.

```
build/userspace/bin/cheater-init: Mach-O 64-bit executable x86_64
build/userspace/bin/csh-cheater:  Mach-O 64-bit executable x86_64
build/userspace/bin/cheaterfetch: Mach-O 64-bit executable x86_64
```

## 2026-12-11 — Shell host smoke test

```sh
printf 'help\necho hi from cheater\nuname\nexit\n' \
  | build/userspace/bin/csh-cheater
```

Observed:

```
Cheater Shell 0.1.0 - type 'help' for commands
cheater:/$ help
... built-in list ...
cheater:/$ echo hi from cheater
hi from cheater
cheater:/$ uname
Cheater OS 0.1.0 cheater x86_64 XNU 8020.140.41
cheater:/$ exit
```

Exit status 0.

Directory and file tests:

```sh
printf 'ls /etc\ncat /etc/hosts\nexit\n' | build/userspace/bin/csh-cheater
```

Observed: directory entries from `getdirentries64` and the contents of
`/etc/hosts`. This validates the raw syscall ABI on a compatible host.

```sh
build/userspace/bin/cheaterfetch
```

Observed: Cheater banner, kernel identity, x86_64, UEFI, Mach-O, PID, UID/GID.
The release field is empty on the host because `/etc/cheater-release` is only
present in the Cheater root image.

## 2026-12-11 — Root filesystem image

```sh
make rootfs
```

Result: **PASS**.

```
build/rootfs.img: Macintosh HFS Extended version 4 ...
block size: 4096, number of blocks: 16384
```

64 MB raw HFS+ image containing `cheater-init`, `csh-cheater`,
`cheaterfetch`, `/sbin/launchd` symlink and `/etc` files.

## 2026-12-12 — GNU-EFI and xnu-loader

The host has no native EFI toolchain. The following were installed with the
user's approval: Homebrew `cmake`, `llvm`, `lld` and `binutils`.

```sh
make bootloader
```

Build details:

- GNU-EFI `517d2a9` compiled as ELF with clang 23 targeting
  `x86_64-unknown-elf`, using `llvm-ar`/`llvm-ranlib`.
- `xnu-loader` `8295cd8` configured with CMake and linked with `ld.lld`.
- Homebrew `objcopy` has PE support but interprets `--target=efi-app-x86_64`
  as both input and output format. A small wrapper fixes the input format to
  `elf64-x86-64`, so the final conversion uses
  `objcopy -I elf64-x86-64 -O efi-app-x86_64`.
- Two freestanding headers (`string.h`, `stdlib.h`) under
  `toolchain/freestanding/` supply declarations the loader includes but never
  calls; no hosted libc is linked.
- clang 23 removed `-maccumulate-outgoing-args`, and lld does not accept GNU
  ld's `--no-warn-rwx-segments`; both are filtered by build wrappers.

Result: **PASS**.

```
build/bootloader/BOOTX64.EFI: PE32+ executable (EFI application) x86-64
size: 126 KB
```

## 2026-12-12 — EFI system partition image

```sh
make image
```

Contents:

```
EFI/BOOT/BOOTX64.EFI   126 KB
EFI/BOOT/kernel        16 MB
EFI/BOOT/boot-args.txt 51 bytes
ramdisk.img            64 MB
```

The ESP is a 128 MB raw FAT16 image (`build/image/esp.img`). A writable OVMF
variable store is copied to `build/image/OVMF_VARS.fd` so the host firmware
state is never modified.

Result: **PASS** for image assembly.

## 2026-12-12 — First QEMU/OVMF kernel boot

```sh
make image
bash scripts/run-qemu.sh
```

The loader printed `[EBS] jumping to kernel` and the kernel produced serial
output. The first attempts did not survive early startup:

1. With QEMU CPU `Skylake-Client` the kernel triple-faulted before
   `kprintf` was initialised, because XNU's TSC setup divides by CPUID leaf
   `0x15`'s divisor, which QEMU/TCG reports as zero. The VM now defaults to
   `-cpu Haswell`, and patch 0004 supplies a bus ratio when
   `MSR_PLATFORM_INFO` is unavailable.
2. The next boot reached `kprintf`, `pmap_startup`, `vm_page_bootstrap` and
   then panicked in `kalloc_type_view_parse()` because a standalone
   `MH_EXECUTE` kernel is reported as `KCFormatDynamic`. Patch 0005 handles
   that format through the coalesced-section path.
3. The following boot panicked at `zone 0xffffff8000cbe900 isn't in the
   zone_array`. LLDB showed this was the 20-entry `kt_zones_for_size` stack
   array being overrun by a per-size zone count greater than 20, followed by
   `zone_index()` reading the smashed count. Patch 0006 caps the count and
   clamps the total kalloc-type budget.

Current result: **the kernel boots through VM setup, scheduler, IPC, ulock
and I/O Kit initialisation** and then stops at the platform expert:

```
Darwin Kernel Version 21.6.0: Sat Dec 12 21:24:35 IST 2026;
aakash:xnu-8020[xnu-8020.140.41-dirty]/BUILD/obj/RELEASE_X86_64
[BANK subsystem is initialized]
ulock_initialize>thread_max=2560, ull_hash_buckets=1024
panic(cpu 0 caller 0xffffff8000a37b2d): Unable to find driver for this
platform: "ACPI". @IOPlatformExpert.cpp:2314
```

Full log: `build/logs/qemu-boot4.log`. The panic is the expected one when no
`IOPlatformExpert` subclass matches `IOPlatformExpertDevice`: the kernel's
placeholder `IOPanicPlatform` matches instead. No kexts are present
(`loaded kexts: (none)`), so `PDACPIPlatform` and `IOACPIFamily` are still not
integrated.

## 2026-12-12 — Boot status summary (historical)

| Milestone | State at this point |
|---|---|
| Loader loads kernel and jumps to XNU | **PASS** |
| XNU early startup and serial logging | **PASS** |
| VM, zone allocator, scheduler, IPC init | **PASS** |
| I/O Kit registry and matching | **PASS** |
| Platform expert / ACPI driver | **BLOCKED** — panic at `IOPlatformExpert.cpp:2314` |
| `bsd_init` / `/sbin/launchd` | Not reached |
| Userspace under Cheater | Not reached |
| Graphics, Velocity, networking | Not implemented |

No claim of a successful Cheater OS boot to userspace was made at that time.
The kernel is real XNU and the serial log above is from QEMU/OVMF, not a mock.

## 2026-12-14 — Platform expert and BSD bring-up (patches 0007–0012)

The built-in `CheaterPlatformExpert` (patch 0007) was added and the kernel was
progressively booted in QEMU. Each panic was diagnosed and fixed with a
numbered patch:

| Boot log | Observation | Fix |
|---|---|---|
| `qemu-boot*` (early) | `Unable to find driver for this platform: "ACPI"` | patch 0007: built-in `IOService` personality + `CheaterPlatformExpert` |
| next | NULL `prng_funcs` in `read_random()` from `IOPMrootDomain` UUID | patch 0008: early HMAC-SHA256 DRBG fallback |
| next | `pthread kernel extension not loaded` in `pthread_init()` | patch 0009: optional pthread kext |
| next | nested page fault in `commpage_update_mach_approximate_time` | patch 0010: publish commpage pointers after populate |
| next | NULL `g_crypto_funcs` trap in `tcp_tfo_init()` | patch 0011: TFO requires crypto kext |
| next | `md0` unknown filesystem | patch 0012: enable `mockfs` in `MASTER.x86_64` |

With 0007–0012 applied, XNU reached `bsd_init`, initialized the BSD subsystem
and began looking for the root device. Further boots (16–21) exposed storage
meta-class assertions (patch 0014), SHA-256 table dereference (0015), and the
mockfs/ramdisk path below.

## 2026-12-15/16 — Ramdisk root mount, PID 1, and boot 21

`make bootloader` and `make image` were run after updating loader patch 0001 to
enable `load_ramdisk()`, publish `/chosen/memory-map` `RAMDisk`, append
`rd=md0`, reserve the ramdisk range in the relocated EFI memory map as
`EfiReservedMemoryType`, and fix descriptor coalescing (`emit_mmap_descriptor`,
split around the ramdisk, merge with a working write index).

Progression recorded in `build/logs/qemu-boot16.out` … `qemu-boot21.out`:

- **boot 16/17**: `BSD root: md0, major 1, minor 0`, then kernel page faults in
  the mockfs/strategy path.
- **boot 18**: reached `load_init_program: attempting to load /sbin/launchd`,
  then panicked in `mockfs_fsnode_vnode` creating fictitious pages
  (`rvalue = 5`).
- **boot 19**: page fault while loading `/sbin/launchd`.
- **boot 20**: `load_init_program: failed loading /sbin/launchd: errno 8` and
  panic `Process 1 exec of /sbin/launchd failed, errno 8 @kern_exec.c:6521`.
  Boot 20 registered `md0` with `mdevadd(..., ml_static_ptovirt(...))`; the
  ramdisk physical address was above the low mapping and got reused/corrupted.
- **boot 21**: with patch 0017 (physmap-based ramdisk registration) and loader
  patch 0001 (ramdisk pages reserved in EFI memory map), XNU printed:

```
Added memory device md0/rmd0 (01000000/11000000) at FFFFFEA1FDEBF000 for 0000000000003000
BSD root: md0, major 1, minor 0
load_init_program: attempting to load /sbin/launchd

  Cheater OS 0.1.0 (xnu-8020.140.41)
  Engineered for Speed.

cheater-init: PID 1
cheater-init: starting /bin/csh-cheater
cheater-init: shell exited, restarting
```

Boot 21 proved real XNU + mockfs + `cheater-init` userspace entry. At that
point mockfs was a single-file mock (the whole ramdisk was exposed as
`/sbin/launchd`), so `/bin/csh-cheater` did not exist and init looped until
`proc: table is full`.

## 2026-12-17 — CheaterFS multi-file root and interactive shell

### CheaterFS archive

`scripts/mkcheaterfs.py` was added and wired into `scripts/build-rootfs.sh`.
`make rootfs` now produces `build/mockfs.img`, a read-only CheaterFS archive
of the staged tree (symlinks dereferenced, root `/dev` skipped):

```
$ python3 scripts/mkcheaterfs.py build/rootfs build/mockfs.img
CheaterFS archive: .../build/mockfs.img (50176 bytes, 8 files, 10 dirs)
```

Kernel patch `0018-xnu-8020-mockfs-cheaterfs-archive-root.patch` rewrites
`bsd/miscfs/mockfs/{mockfs_fsnode.h,mockfs_fsnode.c,mockfs_vfsops.c,mockfs_vnops.c}`
to parse the archive with `VNOP_READ` at mountroot, build the named node tree,
and implement `.`/`..`/child lookup, POSIX `getattr`, `readdir`, and archive
extent `blockmap`/`pagein`. `make kernel` built cleanly (log:
`build/logs/kernel-build-console7.log`):

```
Kernel: /Users/aakash/cheater-os/build/kernel/kernel.release
build/kernel/kernel.release: Mach-O 64-bit executable x86_64
```

### Boots 22–24 — archive parsed, fork semantics fixed

- **boot 22** (`qemu-boot22.out`): first multi-file CheaterFS root boot.
  `Added memory device md0/rmd0 ... for 000000000000D000`,
  `BSD root: md0`, `/sbin/launchd` loaded from the archive. However
  `cheater_fork()` was wrong: XNU's raw `fork` syscall returns the child PID in
  `rax` to both parent and child and sets `rdx=1` in the child (as XNU's
  `thread_set_child()` does). Without checking `rdx`, the child took the
  parent path, causing repeated wait/restart loops until `proc: table is full`
  and a fallback shell.
- **boot 23**: boot killed before reaching userspace; no conclusion.
- **boot 24** (`qemu-boot24.out`): with diagnostic prints, showed
  `waiting for child` / `wait4 failed` loops, then fallback exec after
  `proc: table is full`.

`libraries/libcheater/include/cheater/syscall.h`'s `cheater_fork()` was
rewritten to execute `syscall` with `rdx` as an in/out register, inspect the
carry flag for errno, and return `0` when `rdx != 0` (child) or the PID in the
parent. `userspace/init/init.c` was restored to the normal fork/exec/wait
loop.

### Boot 25 — interactive shell commands succeed

Piped commands were sent to QEMU serial stdio after boot:

```
uname
ls /
ls /bin
cat /etc/cheater-release
cheaterfetch
exit
```

`build/logs/qemu-boot25.out` shows:

- `Cheater Shell 0.1.0 - type 'help' for commands` and `cheater:/$`
- `uname` -> `Cheater OS 0.1.0 cheater x86_64 XNU 8020.140.41`
- `ls /` lists `bin/ dev/ etc/ proc/ root/ sbin/ system/ tmp/ usr/ var/`
- `ls /bin` lists `csh-cheater`
- `cat /etc/cheater-release` prints `CHEATER_NAME`, `CHEATER_VERSION`,
  `CHEATER_KERNEL="XNU 8020.140.41"`, etc.
- `cheaterfetch` prints the banner, kernel, arch, boot, exec, PID/UID/GID and
  release file contents
- `exit` causes `cheater-init: shell exited, restarting` and the shell starts
  again.

Input characters appeared doubled because both the tty line discipline and
`csh-cheater` were echoing. The shell's local echo was removed
(`userspace/shell/shell.c` now relies on the tty echo, like a normal Unix
line editor).

### Boot 26 — clean verified session

After `make userspace && make rootfs && make image`, the full session was
repeated with `uname`, `ls /`, `ls /bin`, `ls /usr/bin`,
`cat /etc/cheater-release`, `cat /etc/motd`, `cheaterfetch`, `echo hello world`,
`pwd`, `help`, and `exit`. `build/logs/qemu-boot26.out` shows the expected
output for every command, including:

```
cheater:/$ uname
Cheater OS 0.1.0 cheater x86_64 XNU 8020.140.41
cheater:/$ echo hello world
hello world
cheater:/$ pwd
/
cheater:/$ cheaterfetch
...
  Cheater OS 0.1.0
  ...
  Kernel XNU 8020.140.41 (Mach + BSD + I/O Kit)
  ...
  Release: CHEATER_NAME="Cheater OS" ...
cheater:/$ exit
cheater-init: shell exited, restarting
Cheater Shell 0.1.0 - type 'help' for commands
```

Note: when many commands are piped ahead of time, tty input echo still
interleaves with command output in the captured log (the tty echoes queued
characters while earlier command output is being written). Every command
produced the correct result; interactive typing after the prompt does not
interleave. This is documented in `docs/KNOWN_ISSUES.md`.

### Host tests

`scripts/test.sh` was fixed to avoid a `grep -q` SIGPIPE race under
`pipefail` in the `cheaterfetch` check, and a self-contained CheaterFS archive
test was added (header magic/version, 512-byte alignment, symlink
dereferencing, `/dev` exclusion). `make test` passed
(`build/logs/test9.log`):

```
-- binary format --
[pass] cheater-init is Mach-O x86_64
[pass] csh-cheater is Mach-O x86_64
[pass] cheaterfetch is Mach-O x86_64

-- shell built-ins --
[pass] echo
[pass] uname

-- shell file access --
[pass] cat /etc/hosts

-- cheaterfetch --
[pass] cheaterfetch banner

-- CheaterFS archive packer --
[pass] CheaterFS archive format

All host tests passed.
```

## Boot status summary (2026-12-17)

| Milestone | State | Evidence |
|---|---|---|
| Loader loads kernel and jumps to XNU | **PASS** | `build/logs/qemu-boot26.out` |
| XNU early startup and serial logging | **PASS** | same |
| VM, zone allocator, scheduler, IPC init | **PASS** | same |
| I/O Kit registry and matching | **PASS** | same |
| Platform expert (bring-up, UP-only) | **PASS** | `CheaterPlatformExpert: max_cpus=1 (UP bring-up)` |
| `bsd_init` and root mount | **PASS** | `BSD root: md0, major 1, minor 0` |
| CheaterFS archive parsed by mockfs | **PASS** | multi-file `ls`, `cat`, `cheaterfetch` |
| PID 1 `cheater-init` | **PASS** | `cheater-init: PID 1` |
| `csh-cheater` prompt and commands | **PASS** | prompt, `uname`, `ls`, `cat`, `cheaterfetch`, `echo`, `pwd`, `help`, `exit` |
| HFS+ root, real kexts, SMP, ACPI | Not implemented | `docs/KNOWN_ISSUES.md` |
| Graphics + Velocity desktop | **PASS** | `build/logs/gui-*.png`, `build/logs/qemu-gui-serial.log` (see 2026-12-19 sections) |
| Networking | Not implemented | `docs/KNOWN_ISSUES.md` |

The boot evidence is from QEMU/OVMF running the real built XNU kernel with a
real static Mach-O userspace on a CheaterFS archive, not a mock or simulation.

## 2026-12-19 — Framebuffer, Cheater Graphics and Velocity desktop

Environment unchanged: macOS 15.8.3 x86_64, Apple clang 17.0.0, QEMU 11.1.4,
OVMF/EDK2, `-m 2048 -smp 1 -cpu Haswell`. The real `xnu-8020.140.41` kernel now
includes kernel patch 0019 (built-in `/dev/fb0` + `/dev/input0`) and boots the
user-built Velocity compositor in userspace before the serial shell.

### Build

```sh
make kernel      # XNU 8020.140.41 + patches 0001-0019 -> build/kernel/kernel.release
make userspace   # crt0 + runtime + cheater-init, csh-cheater, cheaterfetch
make graphics    # build/graphics/cgfx.o, iso_font.o
make desktop     # scripts/mkassets.py + 6 Velocity modules -> velocityd (79 KB)
make rootfs      # stage /usr/bin/velocityd + /usr/share/velocity/*.cri
make bootloader
make image       # build/image/esp.img (128 MB FAT16; mockfs.img as ramdisk.img)
```

Serial markers captured in `build/logs/qemu-gui-serial.log`:

```
BSD root: md0, major 1, minor 0
cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32 at 0x<ptr> (phys 0x80000000)
cheaterinput: /dev/input0 PS/2 ready
cheater-init: PID 1
cheater-init: starting /usr/bin/velocityd (Velocity desktop)
cheater-init: starting /bin/csh-cheater
cheater:/$ velocityd: Velocity desktop ready (1280x800 XRGB, /dev/fb0 + /dev/input0)
```

### Host tests

```sh
make test
```

Result: **PASS** (exit 0). Checks: `cheater-init`, `csh-cheater`,
`cheaterfetch` and `velocityd` are Mach-O x86_64 executables; CRI assets have
valid headers, sizes and expected wallpaper/logo dimensions;
`kernel/patches/0019-...` is applied (`cheater_gfx.c` present); shell
built-ins `echo`/`uname`, `cat /etc/hosts`, `cheaterfetch` banner; CheaterFS
archive format; the packed root archive contains `velocityd` and all CRI
assets; the optional host preview `tools/velocity-preview/render.sh` renders
its layout scenarios.

### End-to-end QEMU GUI smoke test

```sh
python3 scripts/gui-smoke.py
```

Result: **PASS** — `GUI smoke test passed: 21 screenshots in build/logs/`,
with boot + desktop ready in **31.2 s** under TCG. Full output is saved in
`build/logs/gui-smoke.log`; screenshots are `build/logs/gui-01-startup.png`
through `build/logs/gui-21-terminal-exit.png`. The test boots
`build/image/esp.img` with a private `/tmp` copy of `OVMF_VARS.fd` and a QEMU
monitor Unix socket, sends real PS/2 keyboard/mouse events, requests
`screendump`s and checks pixels/region hashes plus the serial log.

Verified checks (41 `[ok]` lines):

1. Startup: focused Terminal title bar at (800,101); wallpaper presented to
   `/dev/fb0`.
2. Terminal: `help` repaints the window region; then `ls /`,
   `cat /etc/cheater-release`, `cheaterfetch`, `date`,
   `echo hello velocity` and an unknown command all execute against real
   syscalls/CheaterFS and update the screen.
3. Dock: hovering Files draws its tooltip; clicking Files opens the window
   with the real root directory entries.
4. Files: clicking sidebar `System` lists `/etc` and updates the item count;
   selecting `cheater-release` shows its real byte size in the status bar.
5. Window manager: dragging the Files title bar from (350,170) to (630,320)
   moves the window; the old title bar location is vacated.
6. Yellow button minimizes Terminal; the Terminal dock icon restores and
   focuses it.
7. Green button maximizes Terminal across the screen above the dock; pressing
   it again restores the original bounds and focus.
8. Settings (from dock): opens centred; Dim wallpaper darkens the desktop
   region (average brightness 26.1 -> 18.8); 24-hour clock toggle reformats
   the top-bar clock; Desktop icons toggle removes the shortcuts, leaves the
   top-bar branding identical, and re-enables the shortcuts pixel-exactly.
9. Desktop `Cheater OS` icon opens the focused About window; red button
   closes it; Welcome's `About Cheater OS` button opens it again; dock About
   hover draws a tooltip and clicking opens About.
10. Terminal `clear` then `exit` closes the Terminal window and returns focus
    to the About window.
11. Serial log contains no `Kernel panic`, `panic(cpu`, exception-delivery
    failure, or `velocityd` error.

### Observed rendering/input behaviour

- During bring-up, rendering the full 1280x800 frame in the unoptimized cgfx
  took roughly 0.7-1.2 s under TCG, during which PS/2 input overflowed or was
  lost. After optimizing cgfx (exact `div255` blend, row-span rounded fills,
  single-pass ring drop shadows, 64-bit wallpaper copy) and draining all
  queued input events before one repaint, instrumented warm frames measured
  about 42-69 ms render + 9-16 ms present; the first frame remains about
  0.56 s while TCG warms up. The desktop is responsive but roughly 12-20 fps
  during input-driven repaints, below the 60 fps target.
- Because the polled i8042 path can drop bytes on overflow and QEMU splits
  large relative moves, `scripts/gui-smoke.py` uses closed-loop pointer
  movement (steps of at most 48 px, confirming the `0xFAF8F4` cursor pixel at
  the expected position and re-sending any remainder). A 630 px move takes
  roughly 2.2 s under TCG.
- A Darwin syscall ABI issue was found and fixed in userspace during desktop
  bring-up: XNU's `unix_syscall64` writes `rdx` on return, so `libcheater`'s
  inline `cheater_syscall6` now loads the third argument into `rdx` inside
  the assembly and clobbers `rdx` instead of holding a live pointer there.

### Limitations confirmed by this run

- Single-process compositor; no client protocol, damage rectangles or double
  buffering; CRI1 assets are uncompressed; only 8x16 bitmap text; Settings
  are per-boot; Files is read-only; the terminal is an in-process command
  interpreter, not `csh-cheater`.
- No HFS+ root, corecrypto/pthread/ACPI/storage kexts, SMP or networking.
- `/dev/fb0` and `/dev/input0` are mode 0666 bring-up devices. See
  `docs/KNOWN_ISSUES.md` items 24-29.

## 2026-12-20 — Bootable UEFI ISO (VirtualBox/QEMU) and QEMU optical boot

### ISO build

```sh
make iso
```

Result: **PASS** (exit 0). Log: `build/logs/iso-build.log` (host build
output). `make iso` rebuilt the staged ESP payload and produced:

```
ISO built and verified: build/image/cheater-os.iso
  size:        50966528 bytes (24886 x 2048)
  boot catalog LBA 30, EFI image LBA 10550 (57344 x 512 bytes, FAT label 'CHEATER')
build/image/cheater-os.iso: ISO 9660 CD-ROM filesystem data 'CHEATER_OS' (bootable)
```

The El Torito EFI System Partition is `build/image/iso-esp.img`, a 28 MB
FAT16 image created with `hdiutil create -fs MS-DOS -layout NONE` containing
`EFI/BOOT/BOOTX64.EFI`, `EFI/BOOT/kernel`, `EFI/BOOT/boot-args.txt` and
`ramdisk.img`. `scripts/mkiso.py` wrote the ISO 9660 primary tree, Joliet
tree, path tables, Boot Record Volume Descriptor, boot catalog and embedded
FAT image. Catalog layout after switching to the UEFI-spec EFI-only form:
validation entry header `0x01`, platform `0xEF`, sum-to-zero checksum and
`0x55AA`; initial/default entry bootable `0x88`, no emulation, sector count
`57344` (512-byte sectors) and LoadRBA `10550`. `scripts/mkiso.py --verify`
re-checks the descriptors, checksum, platform and FAT bootsector. The ISO is
EFI-only; no legacy PC-BIOS entry exists.

Why this builder: the host has no `xorriso`, `mkisofs`, `genisoimage` or
`mtools`, and `hdiutil makehybrid` rejected El Torito options on this system
(`Invalid El Torito options. Ignoring...`) without writing a Boot Record.
`hdiutil makehybrid` was not used.

### QEMU/OVMF optical boot + desktop screendump

```sh
python3 scripts/iso-smoke.py
```

Result: **PASS** — real XNU booted from `build/image/cheater-os.iso` attached
as QEMU's `-cdrom` (not from `esp.img`), with `-machine q35 -m 2048 -smp 1
-cpu Haswell -net none -no-reboot` and a pristine copy of
`/usr/local/share/qemu/edk2-i386-vars.fd` in `/tmp/cheater-iso-vars.fd`.
Boot + Velocity desktop ready in **29.7 s** under TCG.

```
Booting build/image/cheater-os.iso from optical drive...
  [ok] ISO booted to Velocity desktop in 29.7s
  [ok] serial marker: BSD root: md0
  [ok] serial marker: cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32
  [ok] serial marker: cheaterinput: /dev/input0 PS/2 ready
  [ok] serial marker: cheater-init: starting /usr/bin/velocityd
  [ok] serial marker: velocityd: Velocity desktop ready (1280x800 XRGB
  [ok] serial marker: cheater-init: starting /bin/csh-cheater
  [ok] serial: no kernel panic / velocityd error
  [ok] framebuffer 1280x800 screendump -> build/logs/iso-smoke-desktop.png
ISO smoke test passed.
```

The command was then rerun through the Makefile target:

```sh
make iso-smoke
```

Result: **PASS**, ISO rebuilt and booted to Velocity desktop in **30.7 s**,
same markers and screendump checks. Output: `build/logs/iso-smoke.log`.
Serial log: `build/logs/qemu-iso-serial.log`; QEMU stderr:
`build/logs/qemu-iso-stderr.log`. The captured framebuffer (1280x800, 32-bit
XRGB) shows the leaping-cheater wallpaper, Welcome window and focused
Terminal window with startup text, top bar and dock, identical in layout to
the validated ESP screenshot; checks confirm the focused titlebar pixel
`(800,101) == (37,42,54)`, a non-black wallpaper pixel and a non-blank frame.

One debugging detail worth recording: the first optical attempt with a stale
variable store fell through to PXE. A fresh OVMF variable-store copy then
booted the ISO to the desktop; `scripts/iso-smoke.py` therefore always copies
`edk2-i386-vars.fd` fresh rather than reusing `build/image/OVMF_VARS.fd`.

### Host tests including ISO verification

```sh
make test
```

Result: **PASS** (exit 0). Same checks as the 2026-12-19 host run, plus
`[pass] build/image/cheater-os.iso (ISO 9660 + El Torito EFI catalog)` via
`scripts/mkiso.py --verify`. Log: `build/logs/test10.log`.

### VirtualBox status

**Not run — VirtualBox is not installed on this host.** `VBoxManage` and
`VirtualBox` are absent, so no VirtualBox boot result or screenshot is
claimed. The EFI-only ISO and the VirtualBox EFI setup (`--firmware efi`,
2048 MB RAM, 1 CPU, optical drive attached, Optical first in boot order) are
documented in `docs/BOOT.md`; the QEMU/OVMF run above is the available
verification of the El Torito image. VirtualBox's own GOP mode and firmware
behaviour remain unverified until tested on a host with VirtualBox.

## 2026-12-23 — PureDarwin-adapted Velocity desktop, procedural wallpapers, re-verified ISO

Environment unchanged (macOS 15.8.3 x86_64, Apple clang 17, QEMU 11.1.4).
This run replaces Velocity's original dark chrome with the PureDarwin-adapted
interface (D-024 to D-027): 26 px translucent menu bar, floating 239x63 dock,
right-aligned desktop icon column, 34 px unified title bars, pure-C
procedural wallpapers (Sunset/Lagoon/Dusk/Graphite), Finder-style Files and a
three-pane Settings window. Assets are now 17 CRI1 files (3 Cheater logos +
14 icons rasterised from the vendored PureDarwin/Trenta SVGs, ~0.33 MB total);
`wallpaper.cri` is retired. See `docs/DESKTOP.md` for layout and geometry.

### Desktop build

```sh
bash scripts/build-desktop.sh
```

Result: **PASS**, zero compiler warnings or errors. `velocityd` is a 98,416
byte static Mach-O x86_64 executable; `scripts/mkassets.py` generated all 17
CRIs using `build/tools/svg2png` (AppKit) and `sips`.

### Host tests

```sh
make test
```

Result: **PASS** (exit 0; `build/logs/test-final.log`, 14 `[pass]` lines).
Checks now cover the exact 17-asset set and dimensions, alpha presence in the
three logos, non-empty alpha coverage for all 14 icons, absence of
`wallpaper.cri` both in `build/assets/` and in the packed root archive, the
archive containing `/usr/bin/velocityd` and all 17 CRIs, and the host preview
rendering all 12 scenarios (`start`, `terminal`, `files`, `settings`,
`settings_appearance`, `settings_wallpaper`, `about`, `welcome`, `start_dock`,
`wallpaper_lagoon`, `wallpaper_dusk`, `wallpaper_graphite`) with pixel and
distinctness checks (four wallpapers distinct; focused Terminal title bar
`(900,365)` = `(47,49,52)`; close light `(602,365)` = `(255,95,87)`; Sunset
corner `(300,700)` = `(240,181,131)`; Lagoon swatch ring `(548,275)` =
`(242,107,29)`; Files sidebar `(270,640)` = `(232,230,230)`; Files close
`(282,95)` = `(255,95,87)`).

### End-to-end QEMU GUI smoke test

```sh
python3 scripts/gui-smoke.py
```

Result: **PASS** — `GUI smoke test passed: 25 screenshots in build/logs/`
(exit 0, boot + desktop ready in **35.4 s** under TCG). Full output:
`build/logs/gui-smoke.log` (45 `[ok]` lines); screenshots
`build/logs/gui-01-startup.png` through `gui-21-terminal-exit.png` (25 files);
serial log `build/logs/qemu-gui-serial.log`. The test boots
`build/image/esp.img` with a fresh copy of OVMF variables and drives real PS/2
keyboard/mouse via the QEMU monitor.

Verified checks (45 `[ok]` lines):

1. Startup: focused Terminal title bar `(900,365)` = `(47,49,52)`, close light
   `(602,365)` = `(255,95,87)`, inactive Welcome lights `(66,105)` =
   `(201,198,194)`, Sunset wallpaper `(300,700)` = `(240,181,131)`, and the
   translucent menu bar at `(640,10)` = `(241,215,200)`.
2. Terminal: `help` repaints `(592,392)-(1240,690)`; then `ls /`,
   `cat /etc/cheater-release`, `cheaterfetch`, `date`,
   `echo hello velocity` and `boguscmd` all execute against real
   syscalls/CheaterFS and change the window contents.
3. Dock: hovering Files at `(553,762)` draws its tooltip; clicking opens the
   focused Files window at `(260,78,760,600)` with close light `(282,95)` and
   Finder-style sidebar (`(270,640)` = `(232,230,230)`); the grid shows the
   real CheaterFS root (10 directories).
4. Files: clicking sidebar System `(348,181)` lists `/etc` and updates both
   grid and status bar; selecting `cheater-release` at `(619,226)` shows its
   real byte size; the toolbar back chevron `(466,138)` returns to the root
   listing pixel-identically in the grid/status regions.
5. Window manager: dragging the Files title bar from `(650,95)` to
   `(850,205)` moves the window to `(460,188)` (close light `(482,205)`) and
   vacates the old spot.
6. Yellow button `(626,365)` minimizes Terminal; the dock icon `(607,762)`
   restores and focuses it.
7. Green button `(650,365)` maximizes Terminal to `(8,30,1264,695)` (close
   light `(30,47)`, title bar `(900,45)` and `(1240,45)` = `(47,49,53)`);
   pressing green again restores the original bounds and focus.
8. Welcome's `About Cheater OS` button `(336,459)` opens the focused About
   window at `(360,168,560,420)` (close light `(382,185)`); its red button
   closes it.
9. Settings dock icon `(661,762)` opens the focused Settings window at
   `(260,88,760,580)` (close light `(282,105)`, background `(980,640)` =
   `(244,241,238)`). Dim picture row 0 `(600,464)` lowers the wallpaper
   region average from **168.8 to 121.1**; 24-hour toggle row 2 `(600,556)`
   changes the menu-bar clock region; Desktop icons toggle row 1 `(600,510)`
   removes the right-hand icon column, leaves the menu-bar branding hash
   unchanged, and restores the icons pixel-exactly when toggled back.
10. Home tile `Desktop` `(548,371)` opens the Desktop & Wallpaper pane;
    selecting the Lagoon swatch `(548,310)` puts the orange ring at
    `(548,275)` = `(242,107,29)` and repaints the desktop wallpaper; the
    back chevron `(356,141)` returns to the home banner.
11. Desktop `Cheater OS` icon `(1240,288)` opens About (`(382,185)` red) and
    its close button closes it. Hovering dock About `(726,762)` draws the
    tooltip and clicking opens About (`(382,185)` red).
12. Dock Terminal `(607,762)`, then `clear`, then `exit` closes Terminal;
    focus returns to the About window (`(382,185)` red; Terminal title pixel
    no longer dark). Serial log has no `Kernel panic`, `panic(cpu`,
    exception-delivery failure, or `velocityd` error.

A first run of the updated smoke test stopped at check 8 because its
assertion still sampled the About close light at the pre-final `(382,175)`;
About's actual default bounds are `(360,168,560,420)` so the light is at
`(382,185)`. The script was corrected and the full 45-check run above passed.

### ISO rebuild and optical-boot smoke test

```sh
make rootfs image iso
python3 scripts/iso-smoke.py
```

Result: **PASS** (both commands exit 0). With the 4 MB `wallpaper.cri`
removed, the ISO shrank from 50,966,528 bytes to **46,989,312 bytes**
(22,944 x 2048-byte blocks). The El Torito validation entry sits at LBA 30
(platform `0xEF`, checksum valid), the initial/default entry is bootable
no-emulation with sector count 57,344 (28 MB FAT16 image, label `CHEATER`) at
**LoadRBA 8608**; `scripts/mkiso.py --verify` passed.

```
Booting build/image/cheater-os.iso from optical drive...
  [ok] ISO booted to Velocity desktop in 34.7s
  [ok] serial marker: BSD root: md0
  [ok] serial marker: cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32
  [ok] serial marker: cheaterinput: /dev/input0 PS/2 ready
  [ok] serial marker: cheater-init: starting /usr/bin/velocityd
  [ok] serial marker: velocityd: Velocity desktop ready (1280x800 XRGB
  [ok] serial marker: cheater-init: starting /bin/csh-cheater
  [ok] serial: no kernel panic / velocityd error
  [ok] framebuffer 1280x800 screendump -> build/logs/iso-smoke-desktop.png
ISO smoke test passed.
```

Logs: `build/logs/iso-smoke.log`, `build/logs/qemu-iso-serial.log`,
`build/logs/iso-smoke-desktop.png`. The ISO screendump shows the new
PureDarwin-adapted desktop (menu bar, Welcome window, focused Terminal below
the icon column, three desktop icons, floating dock) from the optical medium.

### VirtualBox status

**Unchanged: not run — VirtualBox is not installed on this host.** All boot
evidence above is QEMU/OVMF (`esp.img` and the EFI-only ISO). The documented
VirtualBox EFI setup remains unverified; see `docs/KNOWN_ISSUES.md` #36 and
`docs/BOOT.md`.


## 2026-12-23 — Release bundle packaging (upload blocked by missing GitHub token)

```sh
python3 scripts/package-release.py --force
(cd dist && shasum -a 256 -c SHA256SUMS.txt)
python3 scripts/github-release.py --dry-run
```

Result: **PASS** for local packaging and checksum verification;
**BLOCKED** for GitHub upload because no token/credentials exist on the host.

`dist/` contains 11 files, 75,662,256 bytes total:

| File | Bytes |
|---|---:|
| `cheater-os-0.1.0-x86_64.iso` | 46,989,312 |
| `cheater-os-0.1.0-x86_64-kernel` | 16,896,200 |
| `cheater-os-0.1.0-x86_64-esp.img.zip` | 5,589,686 |
| `cheater-os-0.1.0-x86_64-iso-esp.img.zip` | 5,471,046 |
| `cheater-os-0.1.0-x86_64-rootfs.img.zip` | 168,355 |
| `cheater-os-0.1.0-x86_64-mockfs.img` | 527,872 |
| `LICENSE` | 11,358 |
| `THIRD_PARTY_NOTICES` | 3,657 |
| `RELEASE_NOTES.md` | 3,430 |
| `SHA256SUMS.txt` | 848 |
| `release-manifest.json` | 492 |

`shasum -a 256 -c SHA256SUMS.txt` reported `OK` for every checksummed file.
In the recorded run the release manifest recorded tag `v0.1.0` and source
commit `8d2f6bfba4a72287f91a7428a3759814c7af94bf`; repackaging after a commit
updates that field to the then-current HEAD. `scripts/github-release.py
--dry-run` printed the planned tag/repo/11 uploads and exited 0. `make test`
also passed after the release tooling and docs were added
(`build/logs/test-release.log`).

Upload attempt: `python3 scripts/github-release.py` exits 2 with
`error: no GitHub token...` because `GH_TOKEN`/`GITHUB_TOKEN` are unset and
`gh` is not installed. `GIT_TERMINAL_PROMPT=0 git push origin master` still
fails with `fatal: could not read Username for 'https://github.com': terminal
prompts disabled`; `git credential-osxkeychain get` returns no entry and
`security find-internet-password -s github.com` finds no keychain item.
`GET /repos/DoguparthiAakash/cheater-os/releases` returns an empty list, so
no release exists on GitHub yet. No upload was attempted without credentials.

## 2026-12-23 — Inter default UI font and Cheater `.capp` bundles

Implemented the OFL Inter default UI atlas (`scripts/font2atlas.m`,
`graphics/fonts/font_atlas.h`, `build/graphics/velocity_font.c`) and the
Cheater `.capp` manifest/bundle tooling (`scripts/mkcapp.py`,
`userspace/capp/capp.c`, sample `Hello.capp`). Details are in `docs/CAPP.md`,
`docs/GRAPHICS.md` and D-030. These changes were committed in `6184c78`.

Commands and results:

```sh
make test
make rootfs image iso
python3 scripts/iso-smoke.py
python3 scripts/gui-smoke.py
```

- `make test`: **PASS**, all 16 `[pass]` groups (`build/logs/test-inter-capp.log`).
- `make rootfs image iso`: **PASS**; ISO was 47,071,232 bytes
  (22,984 x 2048-byte sectors) at that build.
- `python3 scripts/iso-smoke.py`: **PASS**, ISO booted to the Velocity desktop
  in **33.7 s**; serial markers and the 1280x800 screendump passed
  (`build/logs/iso-smoke-inter-capp.log`).
- `python3 scripts/gui-smoke.py`: **PASS**, 25 screenshots and 45 `[ok]`
  checks; boot + desktop ready in **34.8 s**
  (`build/logs/gui-smoke-inter-capp.log`).

## 2026-12-24 — Lucide open-source icon pack and window controls (D-031)

Replaced Velocity's active PureDarwin/Trenta icon set with the ISC-licensed
**Lucide** icon pack, pinned to release `1.96.0` at commit
`92e9f3192b35c5ef10375626234e68bf29afde52` (`assets/lucide/icons/`,
`LICENSE`, `ICON-CREDITS`). Official Apple icons were not used because they
are proprietary and not redistributable.

- 14 Lucide SVGs supply 20 CRI1 assets: 3 Cheater logos + 14 UI icons + 3
  window controls (`x`, `minus`, `plus` at 12x12). Total CRI size is
  351,584 bytes.
- `scripts/mkassets.py` composes full-colour rounded gradient tiles with a
  white Lucide glyph for the 48 px Dock and 64 px desktop/Files icons; menu
  bar, Files sidebar, Settings (30 px) and window-control icons remain
  transparent glyph masks tinted by Velocity. `scripts/svg2png.m` was updated
  to describe the Lucide source.
- `render.c` draws 12x12 Lucide glyphs inside the traffic-light circles:
  dark red/amber/green on focused windows and subtle inactive tints
  (`#9B9895` on light windows, `#2A2C2F` on dark); Files sidebar glyphs are
  tinted gray and Settings tiles orange.
- Tests now check the 14 Lucide SVG sources and ISC licence, the 20-asset CRI
  set, the 20 rootfs assets, preview traffic-light centre glyph pixels, and
  verify the window controls on the real QEMU framebuffer. Pixel probes sample
  circle fill 5 px left of centre so they do not collide with the glyph.
- `tools/velocity-preview/render.sh`, `desktop/velocity/main.c`,
  `tools/velocity-preview/main.c` and `scripts/build-rootfs.sh` load/stage the
  three new window-control CRIs.

Commands and results:

```sh
make desktop
make test
make rootfs image iso
python3 scripts/iso-smoke.py
python3 scripts/gui-smoke.py
```

- `make desktop`: **PASS**; 20 CRI assets generated
  (`build/logs/desktop-lucide.log`).
- `make test`: **PASS**, all 16 `[pass]` groups, including Lucide sources,
  ISC licence, 20-CRI asset set, rootfs contents and host preview glyph checks
  (`build/logs/test-lucide.log`).
- `make rootfs image iso`: **PASS**; `build/mockfs.img` is 614,400 bytes
  (33 files, 17 dirs) and `build/image/cheater-os.iso` is **47,075,328 bytes
  (22,986 x 2048)**.
- `python3 scripts/iso-smoke.py`: **PASS**, ISO booted to the Velocity desktop
  in **53.7 s** (slower host run; earlier 33.7-34.7 s); all serial markers and
  the 1280x800 screendump passed (`build/logs/iso-smoke-lucide.log`,
  `build/logs/iso-smoke-desktop.png`).
- `python3 scripts/gui-smoke.py`: **PASS**, 25 screenshots and 45 `[ok]`
  checks; boot + desktop ready in **36.5 s**
  (`build/logs/gui-smoke-lucide.log`).
- Host previews (`build/preview/start.png`, `files.png`, `settings.png`) and
  QEMU captures (`build/logs/iso-smoke-desktop.png`,
  `build/logs/gui-05-files-root.png`, `build/logs/gui-13-settings.png`) were
  inspected visually: Lucide tile icons, tinted sidebar/Settings glyphs and
  close/minimize/zoom glyphs render correctly.
- Python compile checks and `git diff --check` passed. VirtualBox remains
  uninstalled/unperformed.

### Release bundle refresh (2026-12-24)

```sh
python3 scripts/package-release.py --force
(cd dist && shasum -a 256 -c SHA256SUMS.txt)
python3 scripts/github-release.py --dry-run
```

Result: **PASS** for packaging, checksums and dry run; **BLOCKED** for upload
(no `GH_TOKEN`/`GITHUB_TOKEN` on the host). The refreshed `dist/` has 11
files totalling **75,876,876 bytes**; the ISO is 47,075,328 bytes and
`mockfs.img` is 614,400 bytes. `shasum -a 256 -c SHA256SUMS.txt` reported `OK`
for every checksummed file. The dry run printed the 11 planned uploads for tag
`v0.1.0` and noted that nothing was uploaded. The regenerated
`THIRD_PARTY_NOTICES` includes the full Lucide ISC/MIT licence text and the
release notes describe the 20 CRI assets, OFL Inter font and Lucide icons.
Upload still requires a token with `Contents: Read and write`.

## SF font / Apple app image request — not implemented (blocked / refused; superseded by D-030/D-031)

*Superseded: the default UI font is now the OFL Inter atlas and the active UI
icons plus window controls are ISC-licensed Lucide (D-030, D-031). Apple SF
and official Apple icon/app artwork remain excluded.*

- **San Francisco default font:** not added. `/System/Library/Fonts/SFNS.ttf`
  (8.3 MB) is a proprietary Apple font; copying it or rendering its glyphs
  into the public ISO/release would breach Apple's licence and the project's
  no-proprietary-Apple-content rule. The desktop remains on the bundled 8x16
  bitmap font; the bundled OFL fonts are `assets/fonts/Inter.ttf` and
  `assets/fonts/JetBrainsMono.ttf`.
- **Official Apple app image download/use:** not implemented. The OS has no
  network driver, writable root, dyld/libSystem, ObjC/AppKit frameworks,
  HFS+/APFS or DMG support, so Apple app bundles cannot run; downloading
  official Apple apps would also violate Apple's licensing. No code was
  changed for this request.

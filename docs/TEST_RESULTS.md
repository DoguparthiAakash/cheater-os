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
| Graphics, Velocity, networking | Not implemented | design only |

The boot evidence is from QEMU/OVMF running the real built XNU kernel with a
real static Mach-O userspace on a CheaterFS archive, not a mock or simulation.

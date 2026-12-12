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

## 2026-12-12 — Boot status summary

| Milestone | State |
|---|---|
| Loader loads kernel and jumps to XNU | **PASS** |
| XNU early startup and serial logging | **PASS** |
| VM, zone allocator, scheduler, IPC init | **PASS** |
| I/O Kit registry and matching | **PASS** |
| Platform expert / ACPI driver | **BLOCKED** — panic at `IOPlatformExpert.cpp:2314` |
| `bsd_init` / `/sbin/launchd` | Not reached |
| Userspace under Cheater | Not reached |
| Graphics, Velocity, networking | Not implemented |

No claim of a successful Cheater OS boot to userspace is made. The kernel is
real XNU and the serial log above is from QEMU/OVMF, not a mock.

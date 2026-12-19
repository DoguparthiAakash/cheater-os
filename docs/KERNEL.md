# Kernel

## Base

| Field | Value |
|---|---|
| Project | Apple XNU |
| Version | `xnu-8020.140.41` |
| Commit | `27b03b360a988dfd3dfdf34262bb0042026747cc` |
| License | APSL-2.0 |
| Architecture | x86_64 |
| Configuration | RELEASE |
| Output | `build/kernel/kernel.release` |

XNU is a hybrid kernel:

- **Mach** provides tasks, threads, address spaces, ports and IPC.
- **BSD** provides processes, VFS, file descriptors, networking and the syscall
  table used by Cheater userspace.
- **I/O Kit** provides driver matching, families and the platform expert.

Cheater OS preserves all three. It does not replace XNU with a mock, a Linux
kernel or a userspace emulator.

## Build inputs

The kernel build needs more than the XNU tarball:

- `iig` (IOKit interface generator) — built from PureDarwin `iig-tools`;
- `mig`/`migcom` from the Command Line Tools;
- `libfirehose_kernel.a` — built from Apple libdispatch source;
- `os/firehose_buffer_private.h` — installed from the same libdispatch source
  and preprocessed for `KERNEL=1` and `OS_FIREHOSE_SPI=1`;
- an SDK shadow copy with `availability.pl`.

These are pulled and built by `make toolchain`. The host SDK is not modified.

## Cheater patches

### 0001 — obsolete clang flag

XNU 8020 passes:

```
-enable-trivial-auto-var-init-zero-knowing-it-will-be-removed-from-clang
```

clang 17 rejects it. The patch removes the flag; the modern
`-ftrivial-auto-var-init=zero` behavior is already present in `CFLAGS_GEN`.

### 0002 — clang 17 type compatibility

- `uio_stackbuf_t` used an over-aligned `char` array that clang 17 rejects.
- `IOBufferMemoryDescriptor` returned `NULL` from a `bool` function.

Both are corrected without changing behavior.

### 0003 — symbol-set compatibility

XNU's export lists contain entries that clang 17 does not emit:

- `IODataQueueDispatchSource::IODataQueueDispatchSource()` (default ctor);
- `OSAction_IOUserClient_KernelCompletion` metadata and vtable.

`kextsymboltool` treats a missing export as a fatal error. The patch removes
only those entries. It does not disable export checking globally; every other
symbol is still verified against the kernel.

### 0004 — QEMU TSC fallback

`tsc_init()` runs before the first startup function, so the serial console is
not yet available when it executes. On QEMU/TCG the generic Intel path reads
`MSR_PLATFORM_INFO`, which TCG does not implement; the bus ratio is therefore
zero and `busFCvtt2n / tscGranularity` raises `#DE`. The panic path cannot print
at this stage, so the guest resets with no kernel output.

The patch substitutes a bus ratio derived from QEMU's 1 GHz TSC only when the
firmware/MSR value is zero. Native hardware continues to use the MSR value
unchanged. It also lets `run-qemu.sh` default to the Haswell CPU model: XNU's
Skylake+ path uses CPUID leaf 0x15, whose divisor QEMU/TCG leaves at zero and
which this patch does not cover.

## Firehose

`libkern/os/log.c`, `bsd/kern/subr_log.c` and `libkern/c++/OSKext.cpp` include
`<os/firehose_buffer_private.h>` and call `__firehose_*` functions. The header
and the `libfirehose_kernel.a` implementation are not in the XNU tarball; they
are part of Apple's libdispatch (Apache-2.0). Cheater OS builds them from
pinned source:

- libdispatch `libdispatch-1271.120.2`
  (`6d29adec75a4cf1d03d826fffa57e2364504d35c`);
- libplatform `libplatform-220.100.1`
  (`1989985f6372528981ce27ef0152c42b1ca71d2c`) for `os/internal/atomic.h`.

The kernel links `-lfirehose_kernel` from
`build/sdk-real/usr/local/lib/kernel/`. This is a real implementation of the
kernel logging buffer, not a stub.

## Verifying the binary

```sh
file build/kernel/kernel.release
# Mach-O 64-bit executable x86_64

otool -hv build/kernel/kernel.release
# MH_MAGIC_64 X86_64 EXECUTE NOUNDEFS PIE
```

The build also produces `kernel.unstripped` and a dSYM under
`upstream/xnu-8020/BUILD/obj/RELEASE_X86_64/`.

## Not yet done

- Platform kexts (ACPI, interrupt controller, timers) are not integrated; the
  built-in `CheaterPlatformExpert` is a UP-only bring-up driver.
- No kexts are loaded (corecrypto, pthread, storage, HFS+ are future work).
- LTO is disabled for the first build.
- No custom Cheater kernel APIs have been added beyond the bring-up patches,
  the mockfs/CheaterFS root and the built-in framebuffer/input device
  (patch 0019); the goal remains a real XNU kernel.
- SMP/AP startup is not implemented.

## Keeping the tree honest

`make configure` is idempotent and patches are version-controlled. Any new
compatibility fix must be a new numbered patch with a comment explaining the
diagnostic. Upstream files should not be edited directly in a way that cannot
be reproduced from `sources.lock` plus `kernel/patches/`.

### 0005 — standalone-kernel kalloc type views

XNU 8020 on x86 reports a plain `MH_EXECUTE` kernel as `KCFormatDynamic`.
`kalloc_type_view_parse()` only handles static, fileset and KCGEN formats, so a
standalone kernel panics at `kalloc.c:1144` before BSD starts. Because every
built-in kext is linked into the same image, its `__kalloc_type` sections are
coalesced exactly like the static case. The patch accepts `KCFormatDynamic`
through the static parser. Fileset kernels are unaffected.

Result:

```
panic(cpu 0 caller 0xffffff8000abb372): kalloc_type_view_parse:
couldn't parse kalloc_type_view structs for kc_format = 2 @kalloc.c:1144
```

### 0006 — zone table budget clamp

With 0005 applied the kernel progresses further and panics in
`kalloc_type_create_zone_for_size()`:

```
panic(cpu 0 caller 0xffffff8000ac2f35): zone 0xffffff8000cbe900 isn't in
the zone_array @zalloc.c:771
```

Debugging this with LLDB showed `zone 0xffffff8000cbe900` is exactly
`zone_array + 650 * sizeof(struct zone)`, and the zone being created was named
`kalloc.type515.80`. A per-size loop should never reach index 515: only 81
zones existed when the policy ran, and the declared array holds 20.

Root cause: `kt_zones_for_size` is a 20-element stack array in
`kalloc_type_create_zones_fixed()`, guarded only by a DEBUG `assert(n_zones <=
20)`. The standalone kernel has more unique kalloc signatures for some size
classes than a fileset kernel, so `kalloc_type_apply_policy()` returns more
than 20 for those sizes. Release builds have no assert, so the loop wrote past
the array and smashed its own stack, including the zone count, then created
zones with garbage indices until `zone_index()` panicked.

The patch caps the per-size count at 20, which is the limit the array and the
original assertion were designed for. It also clamps the total kalloc-type
budget to the room left in the fixed 650-entry `MAX_ZONES` table, because a
release build has no guard there either; with the current kernel the clamp is
inactive (81 zones are live when the policy runs) but protects future
configurations.

### 0007 — Cheater platform expert (bring-up)

The first kernel that reaches I/O Kit panics in the kernel's own
`IOPanicPlatform` driver:

```
panic(cpu 0 caller 0xffffff8000a37b2d): Unable to find driver for this
platform: "ACPI". @IOPlatformExpert.cpp:2314
```

Matching here is against the I/O Kit root nub, an `IOPlatformExpertDevice`
created by `InitIOKit()` from the bootloader's device tree and named `ACPI`.
The kernel ships only a low-priority `IOPanicPlatform` personality for that
nub, so no real platform expert is instantiated.

The patch adds `iokit/Kernel/CheaterPlatformExpert.cpp`, a small
`IODTPlatformExpert` subclass compiled into the kernel, plus a personality in
`iokit/KernelConfigTables.cpp`:

```
IOClass         = CheaterPlatformExpert
IOProviderClass = IOPlatformExpertDevice
IONameMatch     = ACPI
IOProbeScore    = 10000:32
```

`IOProbeScore` must be written as `<value>:<bits>`; the kernel's OpenStep
parser has no bare-number object, so `10000` is a syntax error and
`gIOKernelConfigTables` is discarded.

It publishes the device tree's top-level nubs through
`IOPlatformExpert::configure()` and deliberately does not call
`IODTPlatformExpert::configure()`: that path asserts on a `/options` NVRAM
node the current loader does not create. It is a bring-up driver, not the
final ACPI implementation; PureDarwin's `PDACPIPlatform`/`IOACPIFamily` remain
the intended replacement.

### 0008 — early PRNG fallback

With the platform expert instantiating, I/O Kit reached `IOPMrootDomain::start`,
which publishes the boot session UUID. `uuid_generate()` calls `read_random()`,
and `read_random()` dereferenced a NULL entry in `prng_funcs`:

```
Kernel trap at 0x0000000000000000, type 14=page fault
  ... IOPMrootDomain::start ... uuid_generate ... read_random
```

The kernel PRNG (`cckprng`) is registered by the corecrypto kext through
`register_and_init_prng()`. A standalone kernel loads no kexts, so nothing ever
registers it. The kernel already contains a self-contained
NIST HMAC-SHA256 DRBG for `early_random()` (`osfmk/corecrypto/*`), seeded from
the bootloader's `/chosen` `random-seed` property plus RDRAND/RDSEED when the
CPU exposes them.

The patch factors that DRBG into `erandom_init()`/`erandom_generate()` and, while
`prng_ready` is false, serializes it with a spin lock and serves
`read_random()`/`read_erandom()` from it; `write_random()` reseeds it. Once a
real provider registers, the existing kernel-PRNG path is used unchanged.

This is a bring-up measure. The intended final source of kernel randomness is
Apple's corecrypto `cckprng`; until it is built and loaded, Cheater OS depends on
the early DRBG and the bootloader seed.

### 0009 — optional pthread kext

`bsd_init()` calls `pthread_init()`. In upstream XNU that function panics when
`pthread_functions` is NULL, which is the case until the
`com.apple.kec.pthread` kext calls `pthread_kext_register()`. A standalone
Cheater kernel loads no kexts, so the panic fired every boot:

```
panic(cpu 0 caller ...): pthread kernel extension not loaded
(function table is NULL). @pthread_shims.c:323
```

The patch makes `pthread_init()` return with a diagnostic instead of panicking,
and makes the per-process `pth_proc_hashinit()`/`pth_proc_hashdelete()` shims
no-ops while no table is registered. The pthread-related BSD syscalls still
dereference the table and remain unavailable. They are not used by
`cheater-init` or the shell, which are single-threaded and issue raw BSD
syscalls; building the pthread kext is on the roadmap.

### 0010 — publish the commpage after populating it

`vm_commpage_init()` (called by the startup thread) allocates, wires and
populates the 32/64-bit commpages, then starts the scheduler-facing update
path. `thread_invoke()` runs `commpage_update_mach_approximate_time()` from
timer interrupt context, writing through `commPagePtr32/64`.

The pointer used to be published at the start of `commpage_populate_one()`,
before the page contents were written. The first `bcopy()` into the fresh,
demand-faulted page took a kernel page fault; while `vm_fault` was resolving
it, a timer interrupt ran `thread_invoke()` and wrote the approximate time to
the same not-yet-resolved page. The nested fault inside the trap handler
panicked:

```
Kernel trap ... RIP: commpage_update_mach_approximate_time
  ... vm_fault ... bcopy ... commpage_populate ... vm_commpage_init
```

The patch publishes `commPagePtr32/64` only after the page has been fully
populated, so timer-context updates see NULL until the page is resident.

### 0011 — TCP Fast Open needs the corecrypto kext

With bsd_init under way, `domaininit()` initialised the TCP protocol and
`tcp_init()` called `tcp_tfo_init()`, which derives a key with `read_frandom()`
and expands it with `aes_encrypt_key128()`. The `aes_*` wrappers in
`libkern/crypto/corecrypto_aes.c` travel through `g_crypto_funcs`, a table that
is installed by the corecrypto kext through `crypto_register()`; with no kext
loaded it is NULL:

```
Kernel trap at 0xffffff80009cff9d (_aes_encrypt_key128 + 0xd)
Fault CR2: 0x78 ... tcp_init ... domaininit ... bsd_init
```

The patch leaves the TFO cookie context zeroed and returns an all-zero cookie
while `g_crypto_funcs` is NULL, and rejects the `fastopenkey` sysctl with
`ENODEV`. A real AES implementation should replace this once corecrypto is
built into the kernel or loaded as a kext.

### 0012 — enable mockfs root

`mockfs` exists in the XNU source tree but is not part of any x86_64
configuration by default. The patch adds `mockfs` to `FILESYS_BASE` in
`config/MASTER.x86_64`, which puts it into `FILESYS_RELEASE`. Without this the
root device (`md0`) has no filesystem to mount and `vfs_mountroot()` panics.

### 0013 — folded into 0018

An earlier patch made mockfs compile in the standalone kernel's
`kalloc_type` configuration. The CheaterFS-aware mockfs rewrite in patch 0018
now uses `kalloc_type(struct mockfs_fsnode, ...)` directly, so 0013 is no
longer a separate patch. The number is intentionally not reused.

### 0014 — guard missing storage kext classes

During `bsd_init`, `IOService::publishHiddenMedia()` and
`IOService::setRootMedia()` asserted that the `IOMedia` and
`IOBlockStorageDriver` meta classes existed. Both are kext classes that are not
linked into the monolithically linked bring-up kernel, so the assertions fired
before userspace started. The patch returns early (or sets the root to NULL)
when the meta class is absent. It is a bring-up guard: once the storage stack
is built as kexts or linked in, the real paths apply again.

### 0015 — SHA-256 built-in fallback

`SHA256_Init`, `SHA256_Update` and `SHA256_Final` in
`libkern/crypto/corecrypto_sha2.c` unconditionally used the function table
registered by the corecrypto kext (`g_crypto_funcs`). The standalone kernel
links the built-in `ccsha256_di()` implementation for early random support but
the wrappers still dereferenced the NULL table. The patch uses
`g_crypto_funcs` when present and otherwise calls the built-in
`ccsha256_di()`/`ccdigest_*` functions directly. This is what allows the early
DRBG path (0008) to hash during boot.

### 0016 — folded into 0018

An earlier patch disabled mockfs's direct pager mapping path, which faulted
when the page was not backed by a contiguous kernel mapping. Patch 0018
rewrites `mockfs_blockmap`/`mockfs_pagein` over archive extents and fixes the
past-EOF `run` calculation, so 0016 is no longer a separate patch. The number
is intentionally not reused.

### 0017 — register the ramdisk through the physmap

`IOFindBSDRoot()` registered the `RAMDisk` memory range with:

```
mdevadd(-1, ml_static_ptovirt(ramdParms[0]) >> 12, ..., 0)
```

A ramdisk loaded by the UEFI loader can reside above the low memory that
`ml_static_ptovirt()` covers. With the QEMU default 2 GB RAM, the ramdisk was
placed near the top of RAM, so `mdevadd` registered a bad kernel address and
reading the root device failed. The patch computes
`ramdisk_kva = ramdParms[0] + physmap_base`, verifies it is below
`physmap_max`, and registers that address with `mdevadd`. The kernel
physmap covers all RAM, so the memory-disk strategy reads the ramdisk
correctly. Paired with loader patch 0001, which reserves the ramdisk pages in
the EFI memory map, this is what lets XNU mount `md0` as the root.

### 0018 — CheaterFS-aware mockfs root

This patch replaces the upstream toy mockfs implementation with the read-only
in-memory tree used for the Cheater root filesystem. It is the largest patch
and absorbs the earlier mockfs compatibility changes (0013 and 0016).

Files rewritten under `bsd/miscfs/mockfs/`:

- `mockfs_fsnode.h` / `mockfs_fsnode.c`
  - `struct mockfs_fsnode` gains `name`, sibling/child links (`next`,
    `children`, `parent`), POSIX `mode`, archive `offset`, `size` and
    `fileid`, and a `MOCKFS_DIR` type alongside `MOCKFS_FILE`,
    `MOCKFS_ROOT`, `MOCKFS_DEV`.
  - Named lookup (`mockfs_fsnode_child_by_name`), duplicate-name checks in
    adopt, recursive destroy, orphan unlink, and vnode creation for files and
    directories.
- `mockfs_vfsops.c`
  - At `mountroot`, creates the root and built-in `/dev` nodes (the future
    devfs mountpoint), then reads the CheaterFS archive header and entry table
    from the `rvp` block device with `VNOP_READ` and `uio_create(...,
    UIO_SYSSPACE, UIO_READ)`.
  - Validates `CHFS0001`, version 1, entry bounds and 512-byte-aligned file
    extents; builds the directory hierarchy and file nodes with fileids and
    modes; tears the tree down safely on mount failure.
- `mockfs_vnops.c`
  - `mockfs_lookup` resolves `.`, `..` and named children (read-only; write
    lookups return `EROFS`);
  - `mockfs_getattr` reports real `S_IFDIR|0755` / `S_IFREG|0755` modes (or
    the archive mode), uid/gid 0, fileid and sizes;
  - `mockfs_readdir` emits 4-byte-aligned `struct dirent` records for `.`,
    `..` and children (converted by XNU's `vnode_readdir64()` for user
    `getdirentries64`), using the uio byte offset as the resume cookie;
  - `mockfs_blockmap` maps `(fsnode->offset + foffset) / blksize` into the
    backing device and returns `fsnode->size - foffset` as `run`, never past
    EOF;
  - `mockfs_read` calls `cluster_read` with the real file size;
    `mockfs_pagein` calls `cluster_pagein`; `nop_open`, `nop_close` and
    `nop_access` handle the standard vnode operations.

The archive format is defined in `mockfs_vfsops.c` and produced by
`scripts/mkcheaterfs.py`:

```
offset 0     512-byte header
  magic[8] = "CHFS0001", u32 version=1, u32 entry_count,
  u64 total_size, rest reserved
offset 512   256-byte entries (entry_count of them)
  char path[192]          absolute path, NUL terminated
  u64 offset              file data offset in archive (512-byte aligned)
  u64 size                file data size
  u32 mode                POSIX mode including S_IFMT
  u32 type                1 = regular file, 2 = directory
  rest reserved
data         file contents, each extent 512-byte aligned
```

The packer dereferences symlinks (so `/sbin/launchd` becomes a regular-file
copy of `cheater-init`) and skips the top-level `/dev` directory because devfs
mounts over the built-in mockfs `/dev` node during `bsd_init`.

### 0019 — Cheater framebuffer and PS/2 input devices

`bsd_init()` calls `cheater_gfx_init()` after `devfs_kernel_mount("/dev")`.
The patch adds `bsd/dev/cheater/cheater_gfx.c` (and lists it in
`bsd/conf/files`) and declares/calls the init hook from `bsd/kern/bsd_init.c`.
It registers two built-in character devices with `cdevsw_add`:

- `/dev/fb0`: a linear 32-bit XRGB framebuffer using the loader-provided
  `vinfo` base/size/stride (`1280x800`, stride 5120, 4 MB on QEMU/OVMF).
  `read` copies out the frame; `write` treats the file offset as a ring
  modulo frame size and copies in up to 256 KB chunks; `ioctl` implements
  `CHEATER_FB_GET_INFO` (geometry/format/size) and `CHEATER_FB_CLEAR` (fill
  one colour). `velocityd` uses this device for every frame.
- `/dev/input0`: a polled i8042 PS/2 controller. Keyboard scancodes are
  translated to set 1; mouse 3-byte packets are decoded with sign bits and
  overflow bits (`flags & 0xC0` drop the motion). Both are pushed as 16-byte
  `struct cheater_input_event` records into a 64-entry circular queue. `read`
  polls the controller (up to 128 bytes), returns one event, and sleeps one
  tick with one extra poll before returning 0 when idle.

This is a built-in bring-up driver, not a kext and not a full HID/storage
stack. Its ABI is mirrored in `libraries/libcheater/include/cheater/fb.h` and
`input.h`. See `docs/DRIVERS.md` for the device contract and observed PS/2
packet-loss limits, and `docs/DESKTOP.md` for the consumers.

One XNU syscall detail discovered while bringing up the desktop is worth
recording: `unix_syscall64` in `bsd/dev/i386/systemcalls.c` writes `rdx` on
return (the second return value; usually 0, and `1` in a child after raw
`fork`). No kernel patch was needed; `libcheater`'s inline syscall wrapper was
fixed to move its third argument into `rdx` inside the asm and mark `rdx`
clobbered (`docs/USERSPACE.md`, `docs/DECISIONS.md` D-019).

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

- Platform kexts (ACPI, interrupt controller, timers) are not integrated.
- The kernel has not yet been booted in QEMU.
- LTO is disabled for the first build.
- No custom Cheater kernel APIs have been added; the first goal is an
  unmodified XNU boot.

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

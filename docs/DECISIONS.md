# Decisions

This is an architecture decision record. New decisions are appended; old ones
are not silently rewritten.

## D-001 — Use XNU, not Linux or a mock

**Decision:** The kernel is Apple's open-source XNU (Mach + BSD + I/O Kit).

**Why:** The project brief requires a real XNU-based OS. A Linux kernel or a
userspace simulation would be a different product.

**Consequence:** The boot path, drivers and userspace ABI are Darwin-specific.
Linux drivers and systemd cannot be reused.

## D-002 — Select XNU 8020.140.41

**Decision:** Pin `xnu-8020.140.41`.

**Why:** It is the newest public XNU that builds without the private KDK
`TrustCache/API.h` and TXM/PPL interfaces. XNU 11215 was evaluated and rejected
with a recorded error.

**Consequence:** The kernel is Big Sur-era. Newer public XNU features are not
available until the private dependency is solved legitimately.

## D-003 — Shadow SDK instead of modifying the host SDK

**Decision:** Copy the Command Line Tools SDK to `build/sdk-real` and add
`availability.pl`, private header directories and `libfirehose_kernel.a`
there.

**Why:** XNU's makefiles hard-code paths the public SDK lacks. Modifying the
host SDK would be invasive and unreproducible.

**Consequence:** `make toolchain` must run before `make kernel`. The shadow SDK
is generated, not committed.

## D-004 — Build `libfirehose_kernel.a` from libdispatch

**Decision:** Do not stub the firehose functions. Build the real kernel-side
implementation from Apple libdispatch source.

**Why:** The header and implementation are open source (Apache-2.0); only the
packaging is missing from the XNU tarball. A stub would degrade kernel logging
and misrepresent the system.

**Consequence:** libdispatch and libplatform become pinned build dependencies.

## D-005 — Static Mach-O first userspace

**Decision:** The first `cheater-init`, shell and utilities are static Mach-O
binaries using raw BSD syscalls, no libSystem and no dyld.

**Why:** It is the smallest honest path to a running userspace and makes the
ABI auditable. It also avoids a full libc/dyld port before the first boot.

**Consequence:** No `malloc`, `printf` or shared libraries yet. A real libc is
a later milestone.

## D-006 — `cheater-init` occupies `/sbin/launchd`

**Decision:** Install `cheater-init` as `/sbin/cheater-init` and symlink
`/sbin/launchd` to it.

**Why:** XNU's `bsd_init` hard-codes `/sbin/launchd`. Writing a launchd clone is
out of scope for the first boot.

**Consequence:** The first PID 1 is not launchd-compatible. Services and
launchd plists are not supported yet.

## D-007 — UEFI only for the first target

**Decision:** Boot via UEFI on QEMU/OVMF. Do not add BIOS or a custom
bootloader protocol.

**Why:** UEFI is the modern target and the pinned xnu-loader implements the
XNU handoff. QEMU makes it reproducible.

**Consequence:** Legacy BIOS and 32-bit UEFI are out of scope.

## D-008 — Software graphics, independent compositor

**Decision:** Build Cheater Graphics and Velocity from scratch; do not use
Apple's WindowServer, Metal or CoreAnimation.

**Why:** Those frameworks are proprietary and unavailable. A software renderer
is feasible and keeps the system independent.

**Consequence:** Graphics performance and application compatibility are our
responsibility. No macOS GUI applications will run.

## D-009 — No global installs without permission

**Decision:** Build scripts do not install host software. The one approved
exception is the bootloader toolchain (CMake, LLVM, binutils), explicitly
authorized for this phase.

**Why:** The user asked not to modify the host without permission.

**Consequence:** `make doctor` reports missing tools; `make bootloader` fails
with instructions instead of installing them.

## D-010 — Documentation separates built from planned

**Decision:** `PROGRESS`, `TEST_RESULTS` and `KNOWN_ISSUES` are the source of
truth. Design documents may describe future state but must say so.

**Why:** Fabricated boot or API claims would undermine the project.

**Consequence:** A feature is not "done" because code exists; it needs a
reproducible test result.

## D-011 — Haswell CPU model for the first QEMU target

**Decision:** `scripts/run-qemu.sh` defaults to `-cpu Haswell` and kernel patch
0004 provides a bus-ratio fallback when QEMU/TCG does not implement
`MSR_PLATFORM_INFO`.

**Why:** XNU's Skylake-class TSC code divides by CPUID leaf `0x15`'s divisor,
which QEMU/TCG reports as zero, causing a triple fault before serial output.
The Haswell path plus a checked fallback makes early boot observable without
pretending the host CPU is something it is not.

**Consequence:** The default QEMU CPU is Haswell. Other models can be selected
with `QEMU_CPU`, but QEMU CPU-model differences remain a possible source of
bring-up bugs.

## D-012 — Minimal patches for a standalone kernel

**Decision:** Keep small, documented patches that let a plain (non-fileset)
XNU kernel boot: clang compatibility (0001–0003), the QEMU TSC fallback (0004),
the `KCFormatDynamic` kalloc parser path (0005), and the kalloc zone-count
bounds (0006).

**Why:** The first target image is a single `MH_EXECUTE` kernel loaded by
xnu-loader, not Apple's fileset kernelcache. Upstream assumes the fileset path
in a few release-only code paths.

**Consequence:** Every patch is in `kernel/patches/` and listed in
`docs/KERNEL.md` and `docs/BUILD.md`. They must be re-audited when XNU is
updated.

## D-013 — CheaterFS archive as the mockfs bring-up root

**Decision:** The ESP `ramdisk.img` is a read-only CheaterFS archive
(`CHFS0001`, 512-byte header, fixed 256-byte entries, 512-byte aligned file
extents) packed by `scripts/mkcheaterfs.py` from the staged root. XNU's
extended mockfs (patch 0018) parses it at mountroot into an in-memory tree
with real POSIX modes, named directories, `readdir` and archive-extent
`blockmap`/`pagein`.

**Why:** XNU 8020's tree has mockfs but no HFS+ kext in the standalone kernel,
and no kexts can be built/loaded yet. A single-file mockfs could only expose
one executable as `/sbin/launchd`; that reached PID 1 (boot 21) but could not
supply `/bin/csh-cheater`, `/etc` or directories. A simple, versioned archive
lets the real kernel mount a multi-file read-only root now, while keeping the
HFS+ image and a future real storage stack as separate milestones.

**Consequence:** The root is read-only and in memory. Symlinks are not
supported in the archive; the packer dereferences them (so `/sbin/launchd` is
a copy of `cheater-init`). The top-level `/dev` is skipped by the packer and
provided by devfs. The format is private to this bring-up and can be replaced
when HFS+ support lands. Earlier mockfs patches 0013 and 0016 were absorbed
into patch 0018 and their numbers are not reused.

## D-014 — UP-only QEMU default during bring-up

**Decision:** `scripts/run-qemu.sh` defaults to `-smp 1` and `-cpu Haswell`.

**Why:** `CheaterPlatformExpert` is a bring-up `IODTPlatformExpert` subclass
that does not implement ACPI/MADT secondary-CPU startup; it calls
`ml_set_max_cpus(1)`. With `-smp > 1`, `ml_wait_max_cpus()` would wait forever.
Haswell avoids XNU's Skylake CPUID 0x15 TSC divisor path that QEMU/TCG reports
as zero; patch 0004 supplies a checked bus-ratio fallback on the Haswell path.

**Consequence:** QEMU boots are single-CPU until a real ACPI platform expert
starts APs. `QEMU_SMP` and `QEMU_CPU` remain overridable for experiments.

## D-015 — Documented bring-up fallbacks for absent kexts

**Decision:** Use small, explicitly documented patches while the kernel has no
loadable kexts: early DRBG fallback (0008), optional pthread kext (0009),
commpage publish ordering (0010), TCP Fast Open crypto guard (0011), storage
meta-class guards (0014), built-in SHA-256 fallback (0015), physmap ramdisk
registration (0017), and the built-in platform expert (0007).

**Why:** A standalone monolithic `MH_EXECUTE` kernel links no kexts, so
corecrypto, pthread and storage classes are absent. XNU otherwise panics or
dereferences NULL tables before userspace. Each fallback was added only after a
real boot failure with a captured panic or fault.

**Consequence:** These patches are bring-up measures, not the final design.
They must be retired as corecrypto, pthread, storage and ACPI kexts become
buildable and loadable, and each is documented in `docs/KERNEL.md` and
`docs/KNOWN_ISSUES.md`.

## D-016 — Convert XNU's raw fork return convention in libcheater

**Decision:** `libcheater`'s `cheater_fork()` issues the raw `fork` syscall
with `rdx` as an in/out register and returns `0` when `rdx != 0` (child), the
child PID in the parent, or a negative errno on carry.

**Why:** XNU's raw `fork` syscall returns the child PID in `rax` to both
processes and sets `rdx=1` in the child (`thread_set_child()`); POSIX libc
wrappers hide this. Boot 22–24 showed that a wrapper returning raw `rax` made
the child take the parent path, producing restart loops and `proc: table is
full`. Boot 25/26 confirmed the conversion works for `cheater-init` and the
shell.

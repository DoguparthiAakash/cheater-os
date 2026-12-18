# Cheater OS

**Engineered for Speed.**

Cheater OS is an independent, open-source operating system built on Apple's
open-source XNU hybrid kernel (Mach + BSD + I/O Kit). It is not a Linux
distribution, a macOS modification, a Hackintosh configuration, a web desktop
or an OS simulation.

| | |
|---|---|
| System identifier | `cheater` |
| Version | 0.1.0 (development) |
| Kernel | XNU `xnu-8020.140.41` (x86_64) |
| Boot | UEFI (OVMF/QEMU first) |
| Executable format | Mach-O |
| License | Apache-2.0 for original code; upstream licenses preserved |

## Status (verified, not aspirational)

This repository is under active bootstrap. The status table below is updated
only after a command has actually been run. See `docs/PROGRESS.md`,
`docs/TEST_RESULTS.md` and `docs/KNOWN_ISSUES.md` for logs and blockers.

| Area | State |
|---|---|
| Host dependency checker | Implemented and run |
| Pinned upstream source lock | Implemented |
| XNU 11215 (modern) build | **Blocked** — needs private KDK `TrustCache/API.h` / TXM |
| XNU 8020 (Big Sur) kernel build | **Built** — `build/kernel/kernel.release`, Mach-O x86_64, 16 MB |
| Branding assets | Implemented; canonical leaping-jaguar logo installed |
| iig compatibility tool | Built from PureDarwin iig-tools |
| `libfirehose_kernel.a` | Built from Apple libdispatch source |
| Userspace / PID 1 / shell | Built as static Mach-O; running under Cheater in QEMU (boot 26) |
| UEFI bootloader | **Built** — `build/bootloader/BOOTX64.EFI` (PE32+ EFI) |
| EFI system image | **Built** — `build/image/esp.img` (128 MB FAT16) |
| QEMU boot | **PASS** — real XNU mounts a multi-file CheaterFS ramdisk via mockfs, runs `cheater-init` (PID 1) and `csh-cheater`; `uname`, `ls`, `cat /etc/cheater-release`, `cheaterfetch`, `echo`, `pwd`, `help`, `exit` verified |
| Host tests | **PASS** — `make test` (binaries, shell built-ins, `cheaterfetch`, CheaterFS archive format) |

See `build/logs/qemu-boot26.out` and `docs/TEST_RESULTS.md` for the verified
serial session. The root is currently a read-only CheaterFS archive parsed by
extended mockfs; HFS+, real kexts (corecrypto/pthread/ACPI/storage), SMP and
graphics are not implemented yet and are tracked in `docs/KNOWN_ISSUES.md`.
Nothing in this repository claims a feature works unless a log in
`docs/TEST_RESULTS.md` says so.

## Why XNU 8020?

XNU 11215 builds through most subsystems but requires Apple's private KDK
header `TrustCache/API.h` and TXM/PPL interfaces that are not part of the
public SDK. XNU 8020.140.41 is the newest public release that predates that
private dependency while still supporting modern x86_64 hardware. The
investigation and the exact error are recorded in `docs/FEASIBILITY.md`.

## Repository layout

```
assets/       original branding, wallpapers, fonts, sounds
boot/         Cheater boot configuration and integration
kernel/       XNU integration, version-controlled patches, configs
drivers/      Cheater I/O Kit drivers and board support
toolchain/    SDK compatibility shims and build helpers
libraries/    libcheater, libc/libsystem integration
userspace/    cheater-init, csh-cheater, utilities, services
filesystem/   rootfs staging and image builder
graphics/     Cheater Graphics software renderer
desktop/      Velocity Desktop
applications/ native applications (later phases)
scripts/      build, fetch, QEMU and test automation
upstream/     pinned upstream checkouts (not committed)
docs/         architecture, feasibility, progress and test records
```

Upstream sources live under `upstream/` and are never edited directly except
through patches stored in `kernel/patches/` (or the equivalent directory for
that component). See `THIRD_PARTY_NOTICES`.

## Quick start

```sh
make doctor       # inspect host, SDKs, tools and disk space
make fetch        # clone only the pinned sources that are needed
make toolchain    # build iig and prepare the compatibility SDK
make kernel       # build the XNU kernel (incremental)
make userspace    # build static Mach-O init, shell and cheaterfetch
make rootfs       # stage the root and pack the CheaterFS archive
make bootloader   # build the GNU-EFI xnu-loader
make image        # assemble the UEFI ESP image
make run          # boot under QEMU/OVMF (or: make debug)
make test         # run host-side checks that actually exist
```

QEMU boot defaults to `-smp 1` and `-cpu Haswell` because the built-in
platform expert is a UP-only bring-up driver and QEMU/TCG leaves the Skylake
TSC divisor at zero. `make doctor` reports exactly what is installed and never
installs anything.

## Licensing

Original Cheater OS components are licensed under Apache-2.0 (see `LICENSE`).
XNU and other Apple open-source components retain their upstream licenses
(APSL-2.0 and BSD variants). No proprietary Apple binaries, artwork, leaked
source or installation media are included or downloaded by this project.

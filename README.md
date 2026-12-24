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
| Desktop interface | **Adapted from PureDarwin** (`58a6c909`) inside the static single-process cgfx compositor; 20 CRI assets (3 logos + 14 **Lucide** UI icons + 3 Lucide window-control glyphs), 4 procedural wallpapers, menu bar, floating dock, Files, Settings, About, Welcome; default UI font is an anti-aliased 16/32 px atlas generated from the bundled OFL **Inter** (8x16 bitmap for terminal/mono text) |
| iig compatibility tool | Built from PureDarwin iig-tools |
| `libfirehose_kernel.a` | Built from Apple libdispatch source |
| Userspace / PID 1 / shell | Built as static Mach-O; running under Cheater in QEMU (boot 26; GUI smoke boot). Shell supports launching Cheater `.capp` bundles |
| Cheater `.capp` app bundles | Spec + host packer/validator (`scripts/mkcapp.py`), static `/usr/bin/capp` utility and sample `/Applications/Hello.capp` staged in the rootfs; runs from `csh-cheater`/`capp run` (console apps; no GUI client protocol yet). See `docs/CAPP.md` |
| UEFI bootloader | **Built** — `build/bootloader/BOOTX64.EFI` (PE32+ EFI) |
| EFI system image | **Built** — `build/image/esp.img` (128 MB FAT16) |
| Bootable UEFI ISO | **Built** — `build/image/cheater-os.iso` (47,075,328 bytes, ISO 9660 + Joliet, El Torito EFI entry from a 28 MB FAT16 ESP image; EFI-only) |
| ISO QEMU/OVMF boot | **PASS** — `make iso-smoke`: ISO booted from the optical drive to the PureDarwin-adapted Velocity desktop in 53.7 s (latest run; 33.7–34.7 s in earlier runs); all serial markers and a 1280x800 screendump (`build/logs/iso-smoke-desktop.png`) verified. VirtualBox is not installed on this host, so a VirtualBox run is unperformed |
| QEMU boot | **PASS** — real XNU mounts a multi-file CheaterFS ramdisk via mockfs, runs `cheater-init` (PID 1), `velocityd` and `csh-cheater`; `uname`, `ls`, `cat /etc/cheater-release`, `cheaterfetch`, `echo`, `pwd`, `help`, `exit` verified |
| Display + input driver | **Built in kernel** (patch 0019) — `/dev/fb0` 1280x800 32-bit XRGB framebuffer and `/dev/input0` polled PS/2 keyboard/mouse |
| Cheater Graphics + Velocity | **PASS in QEMU** — `velocityd` compositor adapting PureDarwin's interface: translucent menu bar, floating dock, right-aligned desktop icons, procedural Sunset/Lagoon/Dusk/Graphite wallpapers, Welcome/Terminal/Files/Settings/About windows, dragging, minimize/maximize, live toggles and wallpaper picker |
| QEMU GUI smoke test | **PASS** — `python3 scripts/gui-smoke.py`, 25 screenshots and 45 checks in `build/logs/gui-*.png`, serial log `build/logs/qemu-gui-serial.log` |
| Host tests | **PASS** — `make test` (Mach-O binaries, CRI assets, patch 0019, shell built-ins, `cheaterfetch`, `.capp` validation/launch, CheaterFS archive, desktop archive contents, host preview, ISO catalog verification) |
| Release bundle | **Staged, upload blocked** — `make release` produces checksum-verified `dist/` assets; `make release-upload` needs `GH_TOKEN`/`GITHUB_TOKEN` (none on this host, so nothing published yet) |

To package the current build for a GitHub Release, run `make release`; with a
token that has `Contents: Read and write`, `GH_TOKEN=... make release-upload`
pushes `master` if needed and creates/uploads the release assets.

SF font, official Apple apps and Apple icon artwork are deliberately **not**
bundled or supported: Apple's San Francisco font, app bundles and icons are
proprietary, and the OS has no dyld/AppKit/HFS+ or network stack. The default
font instead uses the already vendored OFL Inter, the UI icons and
window-control glyphs use the ISC-licensed **Lucide** open-source icon pack
(with its upstream MIT notice for Feather-derived icons; `assets/lucide/`), and Cheater `.capp` bundles package freestanding static
Mach-O programs (`docs/CAPP.md`, `docs/DECISIONS.md` D-029/D-030/D-031).

See `build/logs/qemu-boot26.out`, `build/logs/qemu-gui-serial.log`,
`build/logs/gui-*.png`, `build/logs/qemu-iso-serial.log`,
`build/logs/iso-smoke-desktop.png` and `docs/TEST_RESULTS.md` for the
verified sessions.
The root is currently a read-only CheaterFS archive parsed by extended mockfs;
HFS+, real kexts (corecrypto/pthread/ACPI/storage) and SMP are not implemented
yet. The desktop is a first-generation single-process compositor with
full-frame software rendering, no client protocol and polled PS/2 input;
current limitations are tracked in `docs/KNOWN_ISSUES.md`. Nothing in this
repository claims a feature works unless a log in `docs/TEST_RESULTS.md` says
so.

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
make graphics     # build cgfx renderer, Inter glyph atlas and 8x16 mono font
make desktop      # build velocityd and generate CRI assets
make apps         # build capp utility and sample Hello.capp bundle
make rootfs       # stage the root and pack the CheaterFS archive
make bootloader   # build the GNU-EFI xnu-loader
make image        # assemble the UEFI ESP image
make iso          # build build/image/cheater-os.iso (UEFI-only, VirtualBox/QEMU)
make iso-smoke    # boot the ISO in QEMU/OVMF and screenshot the desktop
make run          # boot under QEMU/OVMF (or: make debug)
make test         # run host-side checks that actually exist
python3 scripts/gui-smoke.py  # boot QEMU, drive PS/2 input, verify pixels
```

`make image` depends on `userspace`, `desktop` (which builds `graphics`) and
`bootloader`, so the desktop is included in the ESP automatically. `make iso`
reuses that payload, packs a 28 MB FAT16 ESP image for El Torito and writes
`build/image/cheater-os.iso` with `scripts/mkiso.py` (ISO 9660 + Joliet with a
platform `0xEF` El Torito boot catalog). The ISO is **EFI-only**; legacy
PC-BIOS boot is not supported. VirtualBox setup (EFI firmware, 2048 MB RAM,
1 CPU, ISO attached to the optical drive) and `VBoxManage` commands are in
`docs/BOOT.md`. VirtualBox was not installed on the build host, so the
recorded boot evidence is QEMU/OVMF (`make iso-smoke`); the same ISO is
intended for VirtualBox's EFI firmware. Both smoke tests use a private copy
of the OVMF variable store and a QEMU monitor socket; they never touch host
disks or host EFI state.

QEMU boot defaults to `-smp 1` and `-cpu Haswell` because the built-in
platform expert is a UP-only bring-up driver and QEMU/TCG leaves the Skylake
TSC divisor at zero. `make doctor` reports exactly what is installed and never
installs anything.

## Licensing

Original Cheater OS components are licensed under Apache-2.0 (see `LICENSE`).
XNU and other Apple open-source components retain their upstream licenses
(APSL-2.0 and BSD variants). No proprietary Apple binaries, artwork, leaked
source or installation media are included or downloaded by this project.

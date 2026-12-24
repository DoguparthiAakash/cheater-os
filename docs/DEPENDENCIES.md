# Dependencies

All upstream revisions are pinned in `sources.lock`. `make fetch` clones only
the components marked `used: true` by default.

## Active build dependencies

| Component | Revision | License | Role |
|---|---|---|---|
| XNU | `xnu-8020.140.41` (`27b03b3`) | APSL-2.0 | The kernel |
| PureDarwin iig-tools | `28010c6` | BSD-3-Clause | IOKit interface generator |
| libdispatch | `libdispatch-1271.120.2` (`6d29ade`) | Apache-2.0 | `libfirehose_kernel.a` source |
| libplatform | `libplatform-220.100.1` (`1989985`) | Apache-2.0 | `os/internal/atomic.h` |
| PureDarwin xnu-loader | `8295cd8` | BSD-3-Clause | UEFI XNU loader |
| GNU-EFI | `517d2a9` | BSD-3-Clause | UEFI application kit |

Build-host tools:

## Build-host tools

No additional package dependencies were introduced for the CheaterFS root,
desktop or ISO: the archive packer (`scripts/mkcheaterfs.py`), the CRI asset
generator (`scripts/mkassets.py`) and the ISO writer (`scripts/mkiso.py`) use
only the Python 3 standard library; `hdiutil` (built into macOS) creates the
FAT16 ESP images. No `xorriso`, `mkisofs`, `genisoimage` or `mtools` package
is needed. The desktop asset step compiles `scripts/svg2png.m` (bundled with
the repo) into `build/tools/svg2png` using the host Command Line Tools clang
and the macOS **AppKit** framework to rasterise the fourteen UI icons and
three window-control icons from the vendored ISC-licensed Lucide SVG pack;
`sips` (macOS) crops and resizes the Cheater logo
mask. `scripts/test.sh` runs the host preview with the Inter atlas and the bundled
8x16 mono bitmap font and does not need numpy/PIL. `scripts/font2atlas.m` is
compiled against host Foundation/CoreText/CoreGraphics (Command Line Tools
frameworks) to bake the atlas at build time; these frameworks are not shipped
in the OS. The kernel parser (patch 0018) and framebuffer/input driver (patch
0019) are built into XNU; cgfx and Velocity build with the existing Command
Line Tools `clang`/`ld` and no external libraries. `scripts/gui-smoke.py` and
`scripts/iso-smoke.py` use Python 3 stdlib sockets/subprocess and the installed
QEMU monitor; `sips` is used only by the optional host preview and to convert
screendump PPMs to PNG. The host QEMU target uses `-smp 1` and `-cpu Haswell`
by default (see `docs/DECISIONS.md` D-014).

| Tool | Source | Notes |
|---|---|---|
| clang / ld / mig | Xcode Command Line Tools | Apple clang 17 |
| Python 3 | macOS | Build scripts |
| QEMU | Homebrew, 11.1.4 | Emulator |
| OVMF/EDK2 | QEMU installation | `edk2-x86_64-code.fd` / `edk2-i386-vars.fd` (fresh copy for ISO tests) |
| hdiutil | macOS | FAT16 ESP image creation (`make image`, `make iso`) |
| AppKit + sips | macOS Command Line Tools | Build-time SVG-to-PNG rasterisation (`scripts/svg2png.m` via `scripts/mkassets.py`) and logo cropping; not shipped in the OS |
| CMake | Homebrew | Loader build |
| LLVM (`ld.lld`, `objcopy`) | Homebrew | ELF link and PE conversion |

## Evaluated but not active

| Component | Revision | Reason |
|---|---|---|
| XNU modern | `xnu-11215.81.4` | Requires private KDK `TrustCache/API.h` / TXM |
| PureDarwin XNU fork | `6cebc53` | Based on newer XNU; same private-header issue |
| Libc | `Libc-825.40.1` | Target for a later libc integration |
| Libsystem | `Libsystem-88.3.9` | Target for a later dynamic userspace |
| dyld | `dyld-852.2` | Not needed for static first userspace |
| launchd | `launchd-842.92.1` | Replaced by `cheater-init` for the first boot |
| OpenCorePkg | `1.0.4` | Not used; not an Apple boot loader |
| PDACPIPlatform | `6d18444` | Fetched, not built; cannot build with Command Line Tools alone; real ACPI platform expert is planned |
| IOACPIFamily | `edf23bd` | Fetched, not built; ACPI family planned with PDACPIPlatform |

Inactive components are retained in the lock so their provenance is explicit
and a later phase can enable them without guessing revisions.

## Licensing summary

- **APSL-2.0**: XNU and Apple kernel components.
- **Apache-2.0**: libdispatch, libplatform and original Cheater OS code.
- **BSD-3-Clause**: iig-tools, xnu-loader, GNU-EFI.
- **OFL-1.1**: Inter is the default desktop UI font — `scripts/font2atlas.m`
  rasterises ASCII glyphs from `assets/fonts/Inter.ttf` into the generated
  glyph atlas at build time (OFL permits embedding; notice retained in the
  generated file and `THIRD_PARTY_NOTICES`). JetBrains Mono remains a bundled
  asset not yet used by cgfx.
- **MPL-2.0 OR BSD-2-Clause**: PureDarwin desktop reference
  (`assets/puredarwin/PUREDARWIN_LICENSE.txt`, `PUREDARWIN-NOTICE`,
  `gradients.js`); Cheater's C adaptation is in `desktop/velocity/`.
- **ISC / MIT**: Lucide Icons 1.96.0 (commit
  `92e9f3192b35c5ef10375626234e68bf29afde52`), used for Velocity's active UI
  icon set and window-control glyphs (`assets/lucide/icons/*.svg`,
  `assets/lucide/LICENSE`, `assets/lucide/ICON-CREDITS`); the ISC licence
  covers Lucide, and the upstream MIT notice covers icons derived from
  Feather (Copyright (c) 2013-present Cole Bemis). The rasterised
  `build/assets/icon-*.cri` files staged into the root image are derived from
  them.
- **CC BY-SA 4.0**: Trenta Icons via PureDarwin
  (`assets/puredarwin/icons/*.svg`, `ICON-CREDITS`, `TRENTA-LICENSE`),
  retained as reference sources with attribution; they are no longer part of
  the active Velocity icon set.

No proprietary Apple binaries, artwork or SDK content is downloaded. The XNU
source is the public `apple-oss-distributions/xnu` release. The KDK is not
used.

## Reproducing the dependency set

```sh
make fetch          # clone pinned, used components
make fetch --all    # also clone evaluated components with real commits
make toolchain      # build iig and libfirehose_kernel
```

`scripts/fetch.py` verifies the checked-out commit against `sources.lock`. It
does not silently update an existing checkout; use `--force` to replace one.

## Updating a dependency

1. Change the tag/commit in `sources.lock`.
2. Fetch it with `make fetch --force --component NAME`.
3. Rebuild and test.
4. Record the reason in `docs/DECISIONS.md`.
5. Update `THIRD_PARTY_NOTICES` if the license changed.

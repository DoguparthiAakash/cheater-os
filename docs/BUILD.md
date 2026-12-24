# Building Cheater OS

## Requirements

- macOS on x86_64 (the current host is macOS 15.8.3).
- Xcode Command Line Tools (`xcode-select --install`).
- Python 3.
- For booting: QEMU and OVMF/EDK2 firmware.
- For the UEFI loader: CMake, GNU-EFI, an ELF linker (`ld.lld`) and
  `objcopy` with EFI support.
- `hdiutil` (built into macOS) to create the FAT16 ESP images; Python 3
  writes the ISO image itself (`scripts/mkiso.py`), so no `xorriso`/`mkisofs`
  package is required.

`make doctor` reports exactly what is present. It never installs anything.

## Quick start

```sh
make doctor
make fetch
make toolchain
make configure
make kernel
make userspace
make graphics
make desktop
make rootfs
make bootloader
make image
make iso          # optional: build/image/cheater-os.iso for VirtualBox/QEMU
make iso-smoke    # optional: boot the ISO in QEMU/OVMF and screenshot
make run          # optional: boot in QEMU/OVMF
```

Artifacts:

| Path | Meaning |
|---|---|
| `build/kernel/kernel.release` | XNU Mach-O kernel |
| `build/userspace/bin/` | `cheater-init`, `csh-cheater`, `cheaterfetch`, `velocityd`, `capp`, sample `hello` |
| `build/apps/Hello.capp/` | Cheater application bundle staged into `/Applications/Hello.capp` |
| `build/graphics/` | `cgfx.o`, generated Inter atlas `velocity_font.c/.o`, `iso_font.o` |
| `build/tools/font2atlas` | Build-host CoreText rasteriser for the OFL Inter atlas |
| `build/assets/` | 20 generated CRI1 assets (3 Cheater logos + 14 Lucide UI icons + 3 Lucide window-control glyphs; no wallpaper CRI) |
| `build/rootfs/` | staged root filesystem (includes `/usr/bin/velocityd`, `/usr/bin/capp`, `/Applications/Hello.capp` and `/usr/share/velocity/*.cri`) |
| `build/mockfs.img` | CheaterFS archive packed from the staged root (mockfs root, copied to the ESP as `ramdisk.img`) |
| `build/rootfs.img` | raw HFS+ root image (built for the future HFS+ path; not booted yet) |
| `build/bootloader/BOOTX64.EFI` | UEFI loader |
| `build/image/esp.img` | FAT ESP image for QEMU (128 MB) |
| `build/image/iso-tree/` | staged ISO 9660 filesystem tree (ESP payload + `README.TXT`) |
| `build/image/iso-esp.img` | 28 MB FAT16 ESP image embedded in the El Torito entry |
| `dist/` | GitHub-release bundle from `make release`: versioned ISO, compressed ESP/rootfs images, mockfs archive, kernel, licences, notes, `SHA256SUMS.txt` and `release-manifest.json` |
| `build/image/cheater-os.iso` | bootable UEFI-only ISO 9660 + Joliet image (about 47 MB) |

## Targets

| Target | Action |
|---|---|
| `doctor` | Inspect host, SDKs, tools and disk space |
| `fetch` | Clone pinned upstream components from `sources.lock` |
| `toolchain` | Shadow SDK, `iig`, `libfirehose_kernel.a` |
| `configure` | Apply `kernel/patches/*.patch` idempotently |
| `kernel` | Build XNU in `upstream/xnu-8020` |
| `bootloader` | Build the GNU-EFI XNU loader |
| `userspace` | Build static Mach-O programs |
| `rootfs` | Stage and format the root filesystem |
| `drivers` | Verify the built-in framebuffer/input driver (kernel patch 0019) |
| `graphics` | Build the Cheater Graphics renderer, generated Inter atlas and 8x16 mono font |
| `desktop` | Build the Velocity desktop binary and CRI assets |
| `apps` | Build the `capp` runtime utility and package `Hello.capp` |
| `image` | Assemble the UEFI ESP image |
| `iso` | Build the bootable UEFI-only ISO (`build/image/cheater-os.iso`) |
| `iso-smoke` | Boot the ISO in QEMU/OVMF, verify serial markers + desktop screendump |
| `run` | Boot the image in QEMU |
| `debug` | Boot with a GDB stub |
| `test` | Host-side tests |
| `release` | Build the ISO if needed and package versioned release assets into `dist/` |
| `release-upload` | Upload `dist/` as a GitHub Release using `GH_TOKEN`/`GITHUB_TOKEN` |
| `clean` | Remove generated artifacts |
| `distclean` | Also remove the shadow SDK and local toolchain |

## The shadow SDK

XNU 8020's makefiles expect:

- `<SDK>/usr/local/libexec/availability.pl`;
- private header directories under the Kernel framework;
- `$(SDK)/usr/local/lib/kernel/libfirehose_kernel.a`;
- `$(SDK)/usr/local/include/kernel/os/firehose_buffer_private.h`.

The public Command Line Tools SDK does not contain these. `make toolchain`
copies the SDK to `build/sdk-real` and adds:

- `toolchain/sdk-support/availability.pl` (independent implementation);
- `build/toolchain/bin/iig` (built from PureDarwin iig-tools);
- `libfirehose_kernel.a` and its header (built from Apple libdispatch).

The real SDK is not modified.

## Kernel build

`make kernel` runs, in `upstream/xnu-8020`:

```sh
make ARCH_CONFIGS=X86_64 KERNEL_CONFIGS=RELEASE \
     SDKROOT=$PWD/build/sdk-real \
     RC_DARWIN_KERNEL_VERSION=20.6.0 \
     BUILD_LTO=0 BUILD_WERROR=0 -j4
```

`BUILD_WERROR=0` is required because clang 17 promotes warnings that XNU 8020
was not written for. It does not hide errors. `BUILD_LTO=0` keeps the first
build reproducible and inspectable; LTO can be revisited later.

The full log is written to `build/logs/xnu-8020-build.log`.

## Patches

`make configure` applies, in order:

1. `0001-xnu-8020-drop-obsolete-clang-flag.patch` — removes a flag that clang
   17 no longer accepts.
2. `0002-xnu-8020-clang17-type-compat.patch` — fixes an over-aligned buffer and
   a `return NULL` in a `bool` function.
3. `0003-xnu-8020-clang17-symbolset-compat.patch` — drops stale export entries
   for symbols clang 17 does not emit.
4. `0004-xnu-8020-qemu-tsc-fallback.patch` — supplies a bus ratio when
   QEMU/TCG does not implement `MSR_PLATFORM_INFO`, preventing an early
   divide-by-zero in `tsc_init()`.
5. `0005-xnu-8020-static-kalloc-type.patch` — lets the kalloc type parser
   handle the `KCFormatDynamic` of a standalone (non-fileset) kernel.
6. `0006-xnu-8020-kalloc-zone-budget.patch` — clamps the kalloc-type zone
   budget to the free space in the fixed `MAX_ZONES` table.
7. `0007-xnu-8020-cheater-platform-expert.patch` — adds a minimal built-in
   `IODTPlatformExpert` so I/O Kit matching instantiates a platform expert
   instead of the panic driver.
8. `0008-xnu-8020-early-prng-fallback.patch` — serves `read_random()` and
   `write_random()` from the built-in NIST HMAC-SHA256 early DRBG until a
   corecrypto provider registers the kernel PRNG (a standalone kernel loads
   no corecrypto kext).
9. `0009-xnu-8020-optional-pthread-kext.patch` — `pthread_init()` no longer
   panics when the `com.apple.kec.pthread` kext is absent; pthread syscalls
   stay unavailable until it is built and loaded.
10. `0010-xnu-8020-publish-commpage-after-populate.patch` — publishes
   `commPagePtr32/64` only after the commpage page is populated, so the
   scheduler's timer-context approximate-time update cannot fault on a page
   that is still being faulted in.
11. `0011-xnu-8020-tcp-tfo-requires-crypto-kext.patch` — skips TCP Fast Open
   cookie key setup and generation while `g_crypto_funcs` is NULL (it is
   registered by the corecrypto kext).
12. `0012-xnu-8020-enable-mockfs-root.patch` — adds `mockfs` to the x86_64
   filesystem configuration so `md0` has a root filesystem.
13. `0014-xnu-8020-iokit-guard-missing-storage-kext-classes.patch` — guards
   `IOMedia` / `IOBlockStorageDriver` meta-class lookups when those kext
   classes are not linked into the standalone kernel.
14. `0015-xnu-8020-sha256-builtin-fallback.patch` — uses the built-in SHA-256
   implementation when the corecrypto kext has not registered `g_crypto_funcs`.
15. `0017-xnu-8020-use-physmap-for-ramdisk.patch` — registers the loader's
   ramdisk with `mdevadd` through the permanent kernel physmap instead of
   `ml_static_ptovirt()`.
16. `0018-xnu-8020-mockfs-cheaterfs-archive-root.patch` — rewrites mockfs
   (`mockfs_fsnode.h`, `mockfs_fsnode.c`, `mockfs_vfsops.c`, `mockfs_vnops.c`)
   to parse a CheaterFS archive (`CHFS0001`) at mountroot and expose a
   read-only named tree with POSIX attributes, `readdir`, and archive-extent
   `blockmap`/`pagein`. This absorbs the earlier patches numbered 0013 and
   0016; those numbers are retired and not reused.

17. `0019-xnu-8020-cheater-fb-and-ps2-devices.patch` — adds the built-in
    `bsd/dev/cheater/cheater_gfx.c` device driver and calls
    `cheater_gfx_init()` from `bsd_init()` after the devfs mount. It publishes
    `/dev/fb0` (linear 32-bit XRGB framebuffer from the loader's `vinfo`, with
    `FB_GET_INFO`/`FB_CLEAR` ioctls and ring-modulo 256 KB writes) and
    `/dev/input0` (polled i8042 PS/2 keyboard/mouse 16-byte events).

The script is idempotent. A fresh `make fetch --force` followed by `make
configure` reproduces the tree.

## Bootloader build

`make bootloader` builds GNU-EFI locally (under `build/toolchain/gnu-efi`) and
then PureDarwin's `xnu-loader` with CMake. It requires `cmake`, `lld` and GNU
`binutils`:

```sh
brew install cmake llvm lld binutils
```

These are the only host packages the build assumes beyond the Command Line
Tools. The script never installs anything itself.

Implementation notes:

- GNU-EFI and the loader are compiled as ELF for `x86_64-unknown-elf` with
  LLVM clang, because Apple clang cannot produce the EFI object format on its
  own.
- Homebrew `objcopy` supports `efi-app-x86_64`, but its `--target` option also
  applies to the input side. `build/toolchain/bin/objcopy-efi` forces
  `-I elf64-x86-64` and rewrites `--target` to `-O`.
- `toolchain/freestanding/{string.h,stdlib.h}` provide declarations for
  headers xnu-loader includes but never calls; no hosted libc is linked.
- Two clang/LLD option changes (`-maccumulate-outgoing-args`,
  `--no-warn-rwx-segments`) are filtered by wrappers so the pinned sources
  build unchanged.

If a tool is missing, the target fails with the exact missing command rather
than pretending to succeed.

Loader changes are kept as patches in `boot/patches/`, applied by
`scripts/build-bootloader.sh`:

- `0001-xnu-loader-enable-local-ramdisk.patch` — enables local `ramdisk.img`
  loading, publishes `/chosen/memory-map` `RAMDisk`, appends `rd=md0`, reserves
  the ramdisk range in the relocated EFI memory map, and fixes descriptor
  coalescing.
- `0002-xnu-loader-relink-when-objects-change.patch` — makes `BOOTX64.EFI`
  depend on the loader objects themselves so source edits trigger a relink.

## Graphics and desktop build

```sh
make graphics   # build/graphics/cgfx.o and iso_font.o
make desktop    # CRI assets + build/userspace/bin/velocityd
```

`scripts/build-graphics.sh` compiles `graphics/renderer/cgfx.c` and
`graphics/fonts/iso_font.c` with clang
(`-target x86_64-apple-macos11 -nostdlib -ffreestanding ... -O2`) into
`build/graphics/`. `scripts/build-desktop.sh` first rebuilds the graphics
objects if any source/header is newer, runs `scripts/mkassets.py` to generate
the 20 `build/assets/*.cri` files (3 logos from the branding PNG via `sips`;
14 Lucide UI icons and 3 Lucide window-control glyphs rasterised from
`assets/lucide/icons/*.svg` by the host AppKit tool `build/tools/svg2png`,
compiled from `scripts/svg2png.m`), compiles the
six Velocity modules and links them with `crt0.o`, `runtime.o`, `cgfx.o` and
`iso_font.o` using `ld -arch x86_64 -platform_version macos 11.0 11.0 -static
-e _start`. The four desktop wallpapers are procedural and have no build
artifact. Asset generation therefore needs macOS with Command Line Tools
(clang/AppKit and `sips`).
`make image` depends on `rootfs`, which depends on `userspace` and `desktop`,
so the desktop and assets are packed into `build/mockfs.img` -> ESP
`ramdisk.img` automatically.

`scripts/gui-smoke.py` is the automated QEMU GUI test (requires `make image`
and QEMU/OVMF plus the QEMU monitor). It boots a private copy of the variable
store, drives PS/2 input via the monitor, verifies pixels from screendumps and
writes `build/logs/gui-*.png` and `build/logs/qemu-gui-serial.log`.

`tools/velocity-preview/render.sh` is an optional host-only preview (not part
of the OS image) that links the desktop modules against a small shim and
renders PPM/PNG states for layout iteration. `make test` runs it and checks its
output.

## Bootable ISO

```sh
make iso          # depends on image; writes build/image/cheater-os.iso
make iso-smoke    # QEMU/OVMF boot from the ISO + framebuffer screendump
```

`scripts/build-iso.sh` copies the staged ESP payload into
`build/image/iso-tree/`, adds a `README.TXT` with VirtualBox setup notes,
creates a 28 MB FAT16 ESP image (`build/image/iso-esp.img`, `hdiutil
create -fs MS-DOS -layout NONE`) holding `EFI/BOOT/BOOTX64.EFI`,
`EFI/BOOT/kernel`, `EFI/BOOT/boot-args.txt` and `ramdisk.img`, then calls
`scripts/mkiso.py`. The size is 28 MB rather than 128 MB because an El Torito
sector count is a 16-bit count of 512-byte sectors (the FAT image must stay
below 32 MiB); it comfortably holds the 16 MB kernel, 4.3 MB CheaterFS
archive, loader and FAT tables.

`scripts/mkiso.py` exists because this host has no `xorriso`, `mkisofs`,
`genisoimage` or `mtools`, and macOS's `hdiutil makehybrid` rejects
El Torito options (`Invalid El Torito options. Ignoring...`) even for a
minimal tree. The script writes:

- ISO 9660 Primary Volume Descriptor, Joliet Supplementary Volume Descriptor,
  path tables, directory records and file data for `iso-tree/` (so the ISO
  filesystem itself carries the same payload, `README.TXT` included);
- a Boot Record Volume Descriptor at sector 17 with
  `EL TORITO SPECIFICATION` and the boot catalog LBA (sector 30);
- a one-sector boot catalog whose validation entry has platform `0xEF`
  (EFI), sum-to-zero 16-bit checksum and `55 AA` key, and whose bootable
  initial/default entry is no-emulation with `SectorCount = image bytes /
  512` and `LoadRBA = iso-esp.img LBA`.

This is the UEFI-spec El Torito layout for an EFI-only boot CD (platform
`0xEF` in the validation entry, initial bootable entry). It is deliberately
**not** dual BIOS+EFI; legacy PC-BIOS is unsupported. `scripts/mkiso.py
--verify build/image/cheater-os.iso` re-checks the descriptors, catalog
checksum, platform ID and embedded FAT bootsector, and `make test` runs that
check when the ISO exists.

`make iso-smoke` (`scripts/iso-smoke.py`) boots the ISO as QEMU's `-cdrom`
with a fresh `/usr/local/share/qemu/edk2-i386-vars.fd` copy (a stale NVRAM
variable store from an ESP-disk boot may keep an old boot order and skip the
DVD), waits for the `velocityd` ready marker, grabs a 1280x800 screendump and
checks the desktop pixels. It writes `build/logs/qemu-iso-serial.log`,
`build/logs/qemu-iso-stderr.log` and `build/logs/iso-smoke-desktop.png`.
The verified QEMU result is recorded in `docs/TEST_RESULTS.md`; VirtualBox
instructions are in `docs/BOOT.md`, and VirtualBox itself was not available on
this host so it has not been run here.

## Cleaning

`make clean` removes kernel, userspace, rootfs, graphics, assets, preview and
image outputs but keeps the shadow SDK and toolchain. `make distclean` also removes those. Upstream
checkouts are kept; delete `upstream/` manually if a completely fresh fetch is
wanted.

## Troubleshooting

- `xcrun: error: unable to lookup item 'PlatformPath'` during the XNU build is
  a benign message from XNU's build scripts, not the failing step. Look at the
  first real `error:` line in the log.
- If a patch does not apply, the tree has local edits. Run
  `git -C upstream/xnu-8020 status` and `git -C upstream/xnu-8020 diff`.
- If `libfirehose_kernel.a` is missing, run `make toolchain`. A clean kernel
  link will fail without it.

## Root filesystem

`make rootfs` stages the userspace, `/usr/bin/velocityd`, the four
`/usr/share/velocity/*.cri` assets and the root layout under `build/rootfs/`
and runs `scripts/mkcheaterfs.py` to pack it into `build/mockfs.img`, a
read-only CheaterFS archive. `make image` copies that archive to the ESP as
`ramdisk.img`. When booting, XNU's extended mockfs (patch 0018) parses the
archive at mountroot; the top-level `/dev` directory is skipped by the packer
because devfs mounts over mockfs's built-in `/dev` node, and symlinks are
dereferenced into regular-file copies (so `/sbin/launchd` is a copy of
`cheater-init`).

`make rootfs` also creates the 64 MB HFS+ image `build/rootfs.img` with
`hdiutil`. That image is kept for the future HFS+ root path and is not what the
current ESP boots.

## Booting

`make run` boots `build/image/esp.img` under QEMU/OVMF with `-smp 1` by
default. `make iso` builds the optical-disc equivalent for VirtualBox or
QEMU (`-cdrom build/image/cheater-os.iso -boot d`, with a fresh OVMF variable
store); see "Bootable ISO" above. XNU starts secondary CPUs from the platform expert's ACPI driver;
`CheaterPlatformExpert` is a bring-up stub and does not bring APs up, so
`ml_wait_max_cpus()` would wait forever with SMP > 1. Set `QEMU_SMP=<n>` to
override once AP startup exists. The default CPU is `Haswell`; `QEMU_CPU`
overrides it. The validated serial boot log is `build/logs/qemu-boot26.out`;
the validated graphical boot is `build/logs/qemu-gui-serial.log` with
screenshots `build/logs/gui-01-startup.png` through
`gui-21-terminal-exit.png`, produced by `python3 scripts/gui-smoke.py`.


## Release packaging and publishing

```sh
make release                      # post-processes build/ outputs into dist/
GH_TOKEN=... make release-upload  # pushes master if needed, creates/updates the release, uploads assets
```

`scripts/package-release.py` copies `build/image/cheater-os.iso`,
`build/mockfs.img` and `build/kernel/kernel.release` into `dist/` under
`cheater-os-<version>-<arch>` names, compresses the raw `esp.img`,
`iso-esp.img` and `rootfs.img` images as `.zip` files, adds `LICENSE`,
`THIRD_PARTY_NOTICES`, `RELEASE_NOTES.md`, `SHA256SUMS.txt` and
`release-manifest.json`, and checks that every source artifact exists and is
non-empty. It writes only inside `dist/` (ignored by git) and never uploads.

`scripts/github-release.py` verifies every checksum, requires a token in
`GH_TOKEN` or `GITHUB_TOKEN` with `Contents: Read and write`, optionally
pushes `HEAD` to `origin/master` with `--push` (fast-forward only), creates or
updates the release for the manifest tag (`v0.1.0` currently), and uploads
every file in `dist/`. `--dry-run` validates the bundle and prints the plan
without a token or network writes. The token is passed to git through an
ephemeral `http.extraHeader` and is never written to `.git/config`, the
bundle or the shell history by the script. Without a token the upload stops
before any network write; `--dry-run` and checksum verification still work
offline.

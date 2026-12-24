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

## D-017 — Built-in framebuffer and PS/2 device (kernel patch 0019)

**Decision:** Publish the UEFI GOP linear framebuffer as `/dev/fb0` and polled
i8042 keyboard/mouse events as `/dev/input0` from built-in kernel C
(`bsd/dev/cheater/cheater_gfx.c`, initialized from `bsd_init()` after devfs
mount) rather than waiting for loadable display/input kexts.

**Why:** The kernel still has no kext-loading stack (no corecrypto, pthread,
ACPI or storage kexts). Without a display and input path the desktop could
not be brought up or tested in QEMU at all. A small char-device driver keeps
Velocity independent of proprietary frameworks and exercises real XNU syscalls
(`read`/`write`/`ioctl`) end to end.

**Consequence:** `/dev/fb0` and `/dev/input0` are bring-up character devices,
not I/O Kit kexts; they do no mode setting, EDID, hotplug or interrupt-driven
input and are created mode 0666. The ABI is mirrored in
`libraries/libcheater/include/cheater/{fb,input}.h`. A real display/input kext
stack remains future work.

## D-018 — cgfx software renderer, 8x16 bitmap font and CRI1 assets

**Decision:** Render the desktop entirely on the CPU with the independent
`graphics/renderer/cgfx` library and the bundled `iso_font` 8x16 glyphs.
Package the branding images as uncompressed `CRI1` files generated at build
time by `scripts/mkassets.py` from `assets/branding/leaping-cheater-jaguar.png`.

**Why:** The desktop must not depend on CoreGraphics, Metal, WindowServer or
any proprietary rasterizer, and the first image must be reproducible from
repository sources with the host toolchain alone. An uncompressed container
keeps loading trivial and auditable while the kernel has no compressed image
or disk stack.

**Consequence:** Assets total about 4.35 MB and are loaded fully into memory.
Text is limited to integer-scaled 8x16 bitmap glyphs with no anti-aliasing;
the Inter/JetBrains Mono assets are not used yet. cgfx blend and fill routines
were optimized after early full-frame repaints took over a second under QEMU
TCG (exact div255 blending, row-span rounded fills, single-pass ring shadows).

## D-019 — Treat `rdx` as clobbered in the libcheater syscall wrapper

**Decision:** `cheater_syscall6` loads the third syscall argument into `rdx`
inside its inline assembly (`movq %5, %%rdx; syscall; setc %b1`) and declares
`rdx` as a clobber, instead of keeping a C operand live in `rdx` across the
instruction. `cheater_fork()` keeps its explicit `rdx` in/out handling for
the Darwin child flag.

**Why:** XNU's `unix_syscall64` writes `regs->rdx` on every BSD syscall return
(normally 0). During desktop bring-up a live pointer held in `rdx` across an
`ioctl` was zeroed by the previous syscall's return and the following access
crashed PID 2 with `EXC_CORPSE_NOTIFY`. The new sequence was verified over
repeated GUI smoke boots covering `open`, `read`, `write`, `ioctl`, `fork` and
`execve`.

**Consequence:** No kernel patch was needed for this ABI detail, but any new
inline syscall wrapper in Cheater userspace must respect both the `rdx` return
write and the child-flag convention.

## D-020 — Single-process Velocity compositor with full-frame repaint

**Decision:** Ship Velocity 0.1 (`velocityd`) as one static Mach-O process
containing the window manager, renderer loop and in-process Welcome, Terminal,
Files, Settings and About modules. Each dirty state drains all queued PS/2
events, repaints the full 1280x800 frame into a static buffer and writes the
whole frame to `/dev/fb0`.

**Why:** A real desktop on XNU needed to exist and be testable before a
client/server compositor protocol could be designed. A single process avoids
an IPC/surface protocol, shared memory and a libc while the userspace is still
minimal, and the full-frame ring write exercises the framebuffer device
directly.

**Consequence:** There is no client protocol, per-app process isolation or
window-server security; terminal `exit` closes an in-process window, not
`csh-cheater`. Full-frame CPU repaint measured about 42-69 ms render + 9-16 ms
present per warm frame under QEMU TCG (roughly 12-20 fps during input
repaints), short of the 60 fps target. Damage rectangles, double buffering,
separate clients and non-TCG performance validation are tracked in
`docs/ROADMAP.md` and `docs/KNOWN_ISSUES.md`.

## D-021 — Closed-loop PS/2 mouse stepping in the GUI smoke test

**Decision:** `scripts/gui-smoke.py` drives the QEMU monitor and moves the
mouse in steps of at most 48 px, waiting for the framebuffer cursor pixel
(`0xFAF8F4` arrow tip) to confirm each step and resending any remaining delta.

**Why:** The polled i8042 path can drop bytes or set overflow flags while the
compositor is busy, and QEMU's PS/2 model splits or scales large relative
moves. Open-loop assumptions about how far a monitor `mouse_move` travels
produced flaky pointer positions. Draining all queued events per frame and
optimizing cgfx made repaints fast enough for closed-loop stepping to be
reliable.

**Consequence:** The GUI test is deterministic in its pointer targeting and
proves input reaches userspace and changes the display, at the cost of roughly
2.2 s for a 630 px move under TCG. It is a test workaround, not a claim that
the PS/2 path is lossless; a real interrupt-driven input stack remains future
work.

## D-022 — In-repo El Torito ISO writer with an EFI-only catalog

**Decision:** Build `build/image/cheater-os.iso` with an in-repository
Python writer (`scripts/mkiso.py`) plus a 28 MB FAT16 ESP image created by
`hdiutil create -fs MS-DOS -layout NONE`, instead of relying on optical
authoring tools that are absent. Use an EFI-only El Torito catalog: validation
entry platform `0xEF`, then a bootable no-emulation initial/default entry whose
16-bit sector count is the FAT image size in 512-byte sectors and whose
`LoadRBA` is the embedded FAT image LBA. Do not add a BIOS entry, hybrid
MBR/GPT or Rock Ridge.

**Why:** This host has no `xorriso`, `mkisofs`, `genisoimage` or `mtools`, and
`hdiutil makehybrid` rejected El Torito options (`Invalid El Torito options.
Ignoring...`) even for a minimal tree. The El Torito sector count cannot
describe an image above 65,535 x 512 bytes (<32 MiB); the payload is ~20.5 MB
(16 MB kernel + 4.3 MB CheaterFS archive + loader), so a separate 28 MB
`iso-esp.img` replaces the 128 MB `esp.img` inside the ISO. Platform `0xEF`
with a bootable initial entry is the UEFI-spec form for an EFI-only medium and
is accepted by EDK2's catalog scan (used by OVMF and VirtualBox's EFI
firmware).

**Consequence:** The ISO booted from QEMU's `-cdrom` to the Velocity desktop
in 29.7-30.7 s under TCG (`make iso-smoke`). Legacy PC-BIOS/BIOS-only optical
boot does not work by design. `scripts/mkiso.py` implements only the ISO 9660
/ Joliet subset this payload needs (primary and Joliet trees, path tables,
directory records, file extents, boot record/catalog); it is not a general
ISO mastering tool. The 128 MB `esp.img` remains for the QEMU disk path.

## D-023 — Fresh NVRAM and a separate ISO smoke test; VirtualBox documented but unverified

**Decision:** `scripts/iso-smoke.py` (`make iso-smoke`) always copies QEMU's
pristine `edk2-i386-vars.fd` to `/tmp/cheater-iso-vars.fd`, boots
`build/image/cheater-os.iso` with `-cdrom ... -boot d -net none`, checks the
serial markers and saves a 1280x800 framebuffer screendump as
`build/logs/iso-smoke-desktop.png`. VirtualBox GUI and `VBoxManage` setup are
documented in `docs/BOOT.md` and the ISO's `README.TXT`, and explicitly
labelled unverified on this host.

**Why:** The first optical attempt reused `build/image/OVMF_VARS.fd`, whose
saved boot order came from earlier ESP-disk boots, and OVMF fell through to
PXE even though the ISO catalog was valid. Starting from a pristine variable
store made the optical boot deterministic. VirtualBox is not installed on the
build host, so claiming a VirtualBox test would violate the project's
evidence rule.

**Consequence:** Every ISO boot test starts with a clean boot order and takes
about 30 s under TCG; logs go to `build/logs/qemu-iso-serial.log`,
`build/logs/iso-smoke.log` and `build/logs/iso-smoke-desktop.png`. A host with
VirtualBox still needs to run the documented EFI VM setup and record the
result; VirtualBox's GOP framebuffer mode is likewise unmeasured.

## D-024 — Adapt PureDarwin's desktop interface inside one static Velocity process

**Decision:** Replace Velocity's original dark top-bar/dock layout with an
adaptation of PureDarwin's desktop interface: translucent 26 px menu bar with
brand logo and app titles on the left and clock/status glyphs on the right,
right-aligned desktop icon grid, floating translucent dock with magnify/lift
hover and tooltips, 34 px unified title bars with radius-6 traffic lights,
Welcome and About cards, a Finder-style Files window, and a Settings window
with wallpaper banner, pane tiles, switches and a wallpaper picker. The
reference is PureDarwin's `src/Userspace/` tree pinned at commit
`58a6c90981a9ace630ec60970a965a95d08080dc` (vendored sources and notices under
`assets/puredarwin/`).

This is a reimplementation, not a port of executable PureDarwin code:
PureDarwin's apps depend on AppKit, CoreFoundation, CoreGraphics, QuartzCore,
WindowServer, Wayland/Mesa and a dynamic libSystem, none of which exist in
this generation of Cheater OS. Velocity remains one static Mach-O process
with its in-process apps and cgfx software renderer.

**Why:** PureDarwin's desktop is the closest open-source reference for the
Darwin desktop idiom, and its layout/geometry constants and colour semantics
are explicit. Reusing the design and constants gives a coherent, familiar
interface without pretending to run frameworks Cheater cannot host.

**Consequence:** The interface follows the PureDarwin layout with documented
Cheater substitutions: orange (`#F26B1D` / `#FF8A3D`) replaces PureDarwin
blue as the accent; the Cheater leaping mark replaces PureDarwin's
Hexley-derived `beak` everywhere (the beak is never used); text uses the
bundled 8x16 bitmap font (scale 1, and scale 2 for titles) with double-strike
bold instead of AppKit system fonts; menu-bar titles, status icons and the
Settings search box are visual only. PureDarwin's desktop files are
`MPL-2.0 OR BSD-2-Clause`; the original C code in `desktop/velocity/` was
written for this adaptation and remains Apache-2.0. See D-025 to D-027.

## D-025 — Procedural wallpapers instead of a 4 MB `wallpaper.cri`

**Decision:** Port PureDarwin's `Dock/DesktopPictures/gradients.js` layers
(Sunset, Lagoon, Dusk, Graphite) into `render.c` as a procedural generator
and remove `wallpaper.cri` from the staged assets. `velocity_state` owns a
cached 1280x800 `wallpaper_buf`; `vel_render` regenerates it only when the
selected preset or framebuffer size changes, otherwise copies the cached rows
to the screen. Four 160x96 thumbnails are generated lazily for the Settings
swatch cards, and the Settings banner cover-samples the cached full picture.
`scripts/mkassets.py` deletes a stale `wallpaper.cri`, `scripts/build-rootfs.sh`
no longer stages it, and `scripts/test.sh` fails if present.

**Why:** PureDarwin's `render.py` requires numpy/PIL and produces 2560x1600
PNGs; porting the CSS gradient math to C keeps the desktop self-contained and
avoids an uncompressed 4 MB asset in the CheaterFS archive. The EFI-only
El Torito catalog also uses a 16-bit sector count (D-022), so the embedded
ESP image must stay at or below 32 MB; removing `wallpaper.cri` keeps the
28 MB ESP image comfortable with room for seven more icons (assets now total
about 0.33 MB, 17 files).

**Consequence:** Wallpapers are computed on first use per preset/resolution
change; `make test` now checks 3 logos + 14 icons and no `wallpaper.cri`, and
verifies the four presets render as distinct host previews. The preview and
GUI smoke tests sample fixed colours (Sunset corner `(300,700)` =
`(240,181,131)`, Lagoon orange ring at `(548,275)`).

## D-026 — Rasterise vendored PureDarwin SVG icons on the build host

**Decision:** Vendor the PureDarwin desktop icon SVGs used by Velocity under
`assets/puredarwin/icons/` with `ICON-CREDITS`, `TRENTA-LICENSE` and the
PureDarwin licence/notice. At build time `scripts/mkassets.py` compiles
`scripts/svg2png.m` into `build/tools/svg2png` (clang + AppKit
`NSImage`/`NSBitmapImageRep`), rasterises each SVG at the pixel size of its
Velocity slot (48 dock, 64 desktop/Files, 30 Settings tiles, 16 menu/sidebar),
decodes the RGBA PNG in pure Python and packs it as a CRI1 image. The 14
generated icon CRIs are:

`icon-files-48`, `icon-terminal-48`, `icon-settings-48`, `icon-terminal-64`,
`icon-folder-64`, `icon-volume-64`, `icon-menu-search-16`,
`icon-menu-volume-16`, `icon-menu-wifi-16`, `icon-folder-16`,
`icon-volume-16`, `icon-pref-display-30`, `icon-pref-locale-30`,
`icon-pref-software-30`.

**Why:** cgfx has no SVG decoder and the target OS has no vector font or
image library. Rasterising at build time keeps the runtime asset loader
simple (raw CRI1 pixels) while preserving the original active icon set.
PureDarwin's icons originate from Trenta Icons by Kevin Doyle and are
CC BY-SA 4.0; the rasterised CRIs are derivative works and must retain that
attribution and share-alike licence.

**Consequence:** Generating desktop assets now requires macOS with Command
Line Tools (clang/AppKit) and `sips`; building the kernel/rootfs on another
host requires those assets to be generated first or supplied. `make test`
checks the 17-asset set, integer dimensions, populated logo alpha and
non-empty alpha coverage for every icon (16 px icons may have no fully opaque
pixel). `THIRD_PARTY_NOTICES` and `assets/puredarwin/` carry the PureDarwin
and Trenta notices.

**Superseded by D-031:** Velocity's active icons and window controls now use
the ISC-licensed Lucide pack. The PureDarwin/Trenta SVGs remain in
`assets/puredarwin/icons/` only as attributed reference sources, and
`make test` now checks the 20-asset set (3 logos + 14 Lucide UI icons + 3
Lucide window controls).

## D-027 — PureDarwin geometry revisions, window placement and target substitutions

**Decision:** Adopt concrete layout values in `velocity.h`/`window.c`:
`VEL_TITLEBAR_H 34`, radius-10 windows, radius-6 traffic lights at local
`(22/46/70, 17)` with full-titlebar hit zones `rx 10..34/34..58/58..82`;
Welcome `(44, 88, 520, 400)`; Terminal `(580, 348, 672, 372)`; Files
`(260, 78, 760, 600)`; Settings `(260, 88, 760, 580)`; About
`(360, 168, 560, 420)`; maximize `(8, 30, 1264, 695)`. Desktop icons use a
right-aligned column-major 100x104 grid (`x=1170` for the first column at
1280x800, stacked at `y=30/134/238`). Terminal is placed below the icon column
so startup icons remain visible; session files remain in `desktop/velocity/`.

**Why:** After rendering host previews of the first draft layout, Terminal at
the old position covered the right-hand desktop icons; moving it below the
icon column (672 px wide gives 80 columns) keeps both visible at 1280x800.
The other bounds follow PureDarwin's centred-window and floating-dock
metrics and match the geometry helpers used by both renderer and hit tests.

**Consequence:** The GUI smoke test, host preview checks, `docs/DESKTOP.md` and
`docs/TEST_RESULTS.md` use these exact coordinates. `main.c` must paint and
present the first full frame *before* printing
`velocityd: Velocity desktop ready (...)`, so a smoke test that waits for the
marker always captures a painted desktop. Files is capped at
`cols * rows = 20` items at the default size and truncates labels with `..`;
Settings has three panes (Home/Appearance/Desktop & Wallpaper), a visual-only
search box and per-boot state. These limits are recorded in
`docs/KNOWN_ISSUES.md`.


## D-028 — Token-gated GitHub Release bundle for ISO and disk images

**Decision:** Add `scripts/package-release.py` (also `make release`) to stage
the built media into `dist/` as versioned release assets: the EFI-only ISO,
zip-compressed `esp.img`, `iso-esp.img` and `rootfs.img`, the raw
`mockfs.img` CheaterFS archive, the XNU `kernel.release`, licences, release
notes, `SHA256SUMS.txt` and `release-manifest.json`. Add
`scripts/github-release.py` (`make release-upload`) to verify checksums and
publish the bundle via the GitHub Releases API using `GH_TOKEN` or
`GITHUB_TOKEN`; it can fast-forward `origin/master` first with `--push`, and
`--dry-run` validates the bundle/plan without a token or network write.

**Why:** The build host has no GitHub credentials (`gh` CLI absent, keychain
has no github.com item, `git push` fails with `could not read Username`), so
a local release bundle is the furthest verifiable step here. Keeping upload
behind an explicit token allows the user to publish without editing sources
or committing generated binaries.

**Consequence:** `dist/` is git-ignored and was generated and verified with
`shasum -a 256 -c SHA256SUMS.txt` (75,662,256 bytes across 11 files in the
current 0.1.0 bundle). The actual GitHub release has **not** been created and
`master` has not been pushed beyond the prior remote HEAD because no token
is available; `scripts/github-release.py --dry-run` passes. Large raw disk
images are shipped as `.zip` files to keep the release compact.

## D-029 — No redistribution of Apple's San Francisco font or official Apple apps

**Decision:** Do not copy `/System/Library/Fonts/SFNS*.ttf`, Apple app
bundles, `.dmg` images or other proprietary Apple software into the
repository, the ISO or a release asset. Keep the bundled 8x16 bitmap font as
the current default. Do not implement an "Apple app image" downloader for
official Apple applications in this generation.

**Why:** Apple's San Francisco fonts are licensed only for Apple-platform
development/design and are not redistributable; publishing SF glyph bitmaps
inside the public Cheater OS ISO would violate that licence and the project's
"no proprietary Apple software/artwork" rule. Official Apple apps are
dynamically linked against macOS frameworks (AppKit, Foundation,
CoreGraphics, QuartzCore and others), require dyld/ObjC/libSystem, HFS+/APFS
and signed code, and Cheater OS currently has none of those; the guest also
has no network driver or writable filesystem. Even if technically possible,
downloading and using Apple's apps outside Apple-licensed hardware/OS terms
would not be permissible. The open-licensed Inter and JetBrains Mono fonts
already vendored under `assets/fonts/` (OFL-1.1) are the legal options if a
vector UI font becomes default later, and any future app-image format must be
a Cheater-native package of static Mach-O programs.

**Consequence:** At the time of this decision the desktop remained on the
8x16 bitmap font and its PureDarwin layout, and there was no App Store/Apple
app download path; D-030 later replaced the UI font with the bundled OFL
Inter atlas (Apple SF remains excluded). Requests to add SF or official Apple
apps require the user to supply licence-compatible alternatives (e.g. Inter
default) or a private, non-redistributed build; they are not part of the
public release bundle.


## D-030 — OFL Inter atlas as default UI font; Cheater `.capp` bundles

**Decision:** Use the already-vendored SIL OFL 1.1 Inter font as the default
Cheater Graphics UI face instead of Apple's San Francisco font. A build-host
Objective-C/CoreText tool (`scripts/font2atlas.m`, compiled by
`scripts/build-graphics.sh` into `build/tools/font2atlas`) rasterises ASCII
32..126 into two anti-aliased 8-bit coverage atlases (16 px and 32 px line
boxes) emitted as `build/graphics/velocity_font.c`. That unit is linked into
`velocityd`; `cgfx_text*` renders proportional Inter glyphs with per-pixel
alpha blending, while `cgfx_mono_text*` keeps the bundled 8x16 bitmap face for
the terminal, cursor grid and non-ASCII fallback. The OFL permits embedding
glyphs; the generated file retains Inter's copyright/licence notice and
`THIRD_PARTY_NOTICES` lists the font. No Apple SF file or SF-derived bitmap is
copied or shipped.

Add a Cheater-native application bundle format, `.capp` (`docs/CAPP.md`),
instead of Apple app images: a directory with `Info.capp` (`CAPPMAGIC=1`,
name, reverse-DNS identifier, version, `Contents/MacOS/<exec>`, optional
CRI1 `Contents/Resources/<icon>.cri` and description) and a freestanding
static x86_64 Mach-O executable. `scripts/mkcapp.py` packs/validates bundles
and rejects dynamic load commands; `userspace/capp` builds `/usr/bin/capp`
(`list`, `info`, `check`, `run`) and the shell resolves `.capp` bundles before
`/bin` or `/usr/bin`. `make apps` builds the sample `Hello.capp`, staged at
`/Applications/Hello.capp` in the rootfs and ISO. `make test` verifies
manifest/layout, template rejection (missing magic, path traversal, dynamic
Mach-O), host execution and rootfs contents.

**Why:** SF and Apple app bundles cannot be redistributed or run without
dyld/AppKit/HFS+/DMG/network, and the user chose the open alternatives (Inter
+ Cheater `.capp`) after the licensing and technical blockers were explained.
Inter was already vendored under OFL-1.1, and baking an atlas at build time
needs no TTF parser in the guest. A static-binary bundle format matches the
current freestanding userspace and gives apps a real manifest, validation and
launch path without claiming macOS compatibility.

**Consequence:** The UI now has anti-aliased proportional text at 16/32 px
(ASCII only, fixed baseline approximations) and the terminal remains 8x16
monospaced. `.capp` apps are console/static only for now; there is no store,
network download, signing/sandbox or third-party GUI window protocol. Apple
`.app`/`.dmg`, SF and official Apple apps remain unsupported and are not
included in the repository, ISO or release assets.

## D-031 — Lucide open-source icon pack for UI icons and window controls

**Decision:** Vendor the open-source Lucide icon pack (ISC licence, with the
upstream MIT notice for Feather-derived icons; release 1.96.0 at commit
`92e9f3192b35c5ef10375626234e68bf29afde52`) under
`assets/lucide/icons/` with its `LICENSE` and `ICON-CREDITS`. Velocity's
active icon set now comes from 14 selected Lucide SVGs: Dock/desktop/Files
tile icons (folder-open, square-terminal, settings, folder, hard-drive) are
composed in `scripts/mkassets.py` as white Lucide glyphs on rounded gradient
tiles; menu-bar, Files sidebar and Settings icons (search, volume-2, wifi,
folder, hard-drive, palette, image, info) remain transparent glyph masks
tinted by Velocity. Add three 12 px Lucide glyph masks (`x`, `minus`, `plus`)
for the window controls and draw them centred inside the traffic-light
circles in `render_window_frame` (focused windows get dark red/amber/green
glyphs; inactive windows get subtle dark/light glyphs matching their
circle). The assets are now 3 logos + 14 UI icons + 3 window controls = 20
CRI1 files; the PureDarwin/Trenta SVGs remain under `assets/puredarwin/icons/`
with their attribution but are no longer used by Velocity.

**Why:** Official Apple icon artwork/icons are proprietary and cannot be
redistributed in a public ISO/release; the project's no-proprietary-Apple-
content rule rules out copying them. Lucide is a permissively licensed
(ISC), actively maintained, vector icon pack that covers every Velocity slot
including window controls, so all symbols can share one consistent stroke
style and be rasterised at build time without adding a runtime SVG decoder.
The previous Trenta/PureDarwin set was CC BY-SA 4.0 and lacked window-control
glyphs (which were only procedural circles).

**Consequence:** `scripts/mkassets.py` now reads `assets/lucide/icons/`; the
`mkassets.py` host-tool build also handles a plain `clang` on PATH (falling
back to `xcrun -find clang`). `scripts/build-rootfs.sh`, `scripts/test.sh`,
`tools/velocity-preview/`, `desktop/velocity/main.c` and
`tools/velocity-preview/main.c` stage/load the 20 CRIs, and the GUI/ISO/preview
tests sample traffic-light fill pixels 5 px left of centre so they do not
collide with the new Lucide close glyph. Lucide attribution is recorded in
`assets/lucide/ICON-CREDITS` and `THIRD_PARTY_NOTICES`; no Apple icon artwork
is included.

# Progress

Last updated: 2026-12-24.

## Verified complete

- Project repository, directory layout and source lock.
- Dependency doctor (`make doctor`).
- Pinned fetch tool and version-controlled patches:
  - XNU patches 0001–0012, 0014–0015 and 0017–0019
    (0013 and 0016 were folded into 0018; numbers are not reused);
  - xnu-loader patches 0001–0002.
- Shadow SDK with independent `availability.pl`.
- `iig` built from PureDarwin iig-tools.
- `libfirehose_kernel.a` built from Apple libdispatch source.
- **Real XNU 8020.140.41 kernel built** as Mach-O x86_64.
- **Static Mach-O userspace built**: `cheater-init`, `csh-cheater`,
  `cheaterfetch`, `velocityd`, `capp` and the sample `hello` app.
- **UEFI loader built** (`BOOTX64.EFI`, PE32+ EFI application) and 128 MB ESP
  image assembled, including a local `ramdisk.img` loaded by xnu-loader.
- **Bootable UEFI-only ISO** (`build/image/cheater-os.iso`, 47,075,328 bytes,
  22,986 x 2048 sectors): ISO 9660 + Joliet tree plus an El Torito platform
  `0xEF` validation entry and bootable no-emulation initial entry pointing at
  a 28 MB FAT16 ESP image (`build/image/iso-esp.img`) that contains
  `EFI/BOOT/BOOTX64.EFI`, `EFI/BOOT/kernel`, `EFI/BOOT/boot-args.txt` and
  `ramdisk.img`. Built by `make iso` (`scripts/build-iso.sh` +
  `scripts/mkiso.py`) because the host lacks `xorriso`/`mkisofs` and
  `hdiutil makehybrid` rejects El Torito options. EFI-only; legacy PC-BIOS
  boot is not supported.
- **QEMU/OVMF boots the real XNU kernel through `bsd_init` into Cheater
  userspace**:
  - built-in `CheaterPlatformExpert` (patch 0007) instantiates I/O Kit's root
    platform expert in place of the panic driver;
  - XNU mounts the ramdisk as `md0` via mockfs and resolves the root device
    from the `/chosen/memory-map` `RAMDisk` property (patches 0017, 0018 and
    loader patch 0001);
  - XNU loads `/sbin/launchd` (`cheater-init`), which forks and execs
    `/usr/bin/velocityd` and `/bin/csh-cheater`; the shell prompt appears on
    the QEMU serial console.
- **Multi-file root filesystem**: `scripts/mkcheaterfs.py` packs the staged
  root directory into a read-only CheaterFS archive (`build/mockfs.img`) that
  extended mockfs (patch 0018) parses at mountroot time. The archive supplies
  `/bin/csh-cheater`, `/usr/bin/cheaterfetch`, `/usr/bin/velocityd`,
  `/usr/share/velocity/*.cri`, `/etc/cheater-release`, `/etc/motd`,
  `/etc/fstab`, `/etc/rc` and the directory tree.
- **Verified in Cheater userspace (boot 26, `build/logs/qemu-boot26.out`)**:
  `uname`, `ls /`, `ls /bin`, `ls /usr/bin`, `cat /etc/cheater-release`,
  `cat /etc/motd`, `cheaterfetch`, `echo`, `pwd`, `help`, and `exit`
  (init restarts the shell). `cheaterfetch` reports PID/UID/GID from the
  Cheater kernel and reads `/etc/cheater-release` from mockfs.
- **Framebuffer and PS/2 input device (patch 0019)**: built-in
  `bsd/dev/cheater/cheater_gfx.c` registers `/dev/fb0` (1280x800 32-bit XRGB
  linear framebuffer from the loader's `vinfo`, `FB_GET_INFO`/`FB_CLEAR`
  ioctls, ring-modulo writes) and `/dev/input0` (polled i8042 keyboard/mouse
  16-byte events). Serial boot log `build/logs/qemu-gui-serial.log` shows
  `cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32` and
  `cheaterinput: /dev/input0 PS/2 ready`.
- **Cheater Graphics (`graphics/renderer/cgfx.{c,h}` + `iso_font.{c,h}`)**:
  independent CPU-only 2D renderer with rounded rectangles, soft shadows,
  gradients, alpha blending, bitmap text and CRI1 images. The default UI text
  now uses an anti-aliased proportional Inter atlas (16 px and 32 px line
  boxes, ASCII 32..126) baked at build time from the vendored OFL
  `assets/fonts/Inter.ttf` by `scripts/font2atlas.m`; the terminal keeps the
  8x16 bitmap face (`cgfx_mono_text*`). Apple's San Francisco font is not
  used or redistributed (D-029, D-030). Optimized during
  desktop bring-up (exact div255 blend, row-span fills, single-pass shadows);
  warm full-frame repaint measured about 42-69 ms render + 9-16 ms present
  under QEMU TCG after a ~0.56 s first frame.
- **Velocity desktop adapted from PureDarwin (`desktop/velocity/`, `velocityd`,
  96 KB static Mach-O)**: PureDarwin's desktop interface (layout, constants,
  gradients and wallpapers from commit `58a6c90981a9ace630ec60970a965a95d08080dc`)
  reimplemented in one static cgfx process (D-024 to D-027, D-031). Translucent 26 px
  menu bar with orange Cheater logo, app title, 24-hour clock and status
  glyphs; floating 239x63 dock with hover lift and tooltips; right-aligned
  desktop icon column; 34 px unified title bars; four procedural PureDarwin
  wallpapers (Sunset, Lagoon, Dusk, Graphite) cached in memory; Welcome,
  Terminal, Finder-style Files, three-pane Settings (Appearance, Desktop &
  Wallpaper picker, About) and About windows. Assets are 20 CRI1 files (3
  logos + 14 Lucide UI icons + 3 Lucide window-control glyphs, rasterised at
  build time from the ISC-licensed Lucide pack by the host AppKit tool
  `scripts/svg2png.m`; D-031), 351,584 bytes total; `wallpaper.cri` is
  retired. Dock/desktop/Files icons are full-colour rounded gradient tiles
  with white Lucide glyphs, and each window traffic light carries a Lucide
  close/minimize/zoom glyph. Terminal executes real syscall-backed commands
  (`help`, `echo`, `pwd`, `ls`, `cat`, `date`, `whoami`, `uname`, `cheaterfetch`, `clear`,
  `open ...`, `about`, `files`, `settings`, `terminal`, `welcome`, `exit`).
  Files reads the live CheaterFS root (real VFS; grid capped at 20 entries).
  Settings toggles dim picture, desktop icons and 12/24-hour clock live and
  selects the four wallpapers; state is per-boot. Menu-bar titles/status icons
  and the Settings search field are visual only.
- **Cheater `.capp` application bundles** (`docs/CAPP.md`, D-030):
  `scripts/mkcapp.py` packs and validates directory bundles (`Info.capp` with
  `CAPPMAGIC=1`, `Contents/MacOS/<static-exec>`, optional CRI1 icon);
  `/usr/bin/capp` provides `list`, `info`, `check` and `run`; `csh-cheater`
  resolves explicit `.capp` paths and `/Applications/NAME.capp` before
  `/bin`/`/usr/bin`. `make apps` builds `capp` and `Hello.capp` from
  `userspace/apps/hello.c`; rootfs and ISO include `/Applications/Hello.capp`.
  `make test` verifies manifest/layout, rejects missing magic, path traversal
  and dynamically linked Mach-O input, and runs the sample via `capp run` and
  the shell. There is no app store, network download, Apple `.app`/`.dmg`
  support or third-party GUI window protocol yet.
- **GUI smoke test passes** (`python3 scripts/gui-smoke.py`): boots the real
  ESP in QEMU/OVMF, drives PS/2 keyboard/mouse through the QEMU monitor and
  verifies 45 pixel/region checks across 25 screenshots (`build/logs/gui-01-*.png`
  .. `gui-21-*.png`) plus the serial log; passed in 36.5 s under TCG in the
  latest (Lucide icon) run. See `docs/TEST_RESULTS.md`.
- **ISO optical boot passes in QEMU/OVMF** (`make iso-smoke` /
  `python3 scripts/iso-smoke.py`): boots `build/image/cheater-os.iso` with
  `-cdrom` and a pristine OVMF variable-store copy to the Velocity desktop in
  53.7 s under TCG in the latest (Lucide icon) run (33.7-34.7 s in earlier
  runs), checks all serial markers and saves the 1280x800 framebuffer capture
  `build/logs/iso-smoke-desktop.png` (serial:
  `build/logs/qemu-iso-serial.log`, output: `build/logs/iso-smoke-lucide.log`).
  VirtualBox is not installed on this host, so the documented VirtualBox
  setup (`--firmware efi`, 2048 MB, 1 CPU, optical ISO) is **unperformed**.
- **Syscall ABI fix**: XNU `unix_syscall64` writes `rdx` on return;
  `libcheater`'s `cheater_syscall6` now loads its third argument into `rdx`
  inside the assembly and declares `rdx` clobbered (previously an earlier
  `ioctl` zeroed a live pointer and crashed the desktop during bring-up).
- **Host tests pass** (`make test`): binary format including `velocityd`, CRI
  asset headers/sizes, patch 0019 applied, shell built-ins, host file access,
  `cheaterfetch`, Cheater `.capp` bundle checks/launch, CheaterFS archive
  format, the 20-asset set (3 logos + 14 Lucide UI icons + 3 Lucide
  window controls, no `wallpaper.cri`), archive contents with Velocity and
  `Hello.capp`,
  the 12 host-side layout/preview scenarios in `tools/velocity-preview/`, and
  (when the ISO exists) `scripts/mkiso.py --verify build/image/cheater-os.iso`.
- Raw HFS+ root image still built (`build/rootfs.img`, 64 MB) for the future
  HFS+ root path; it is not what the current ESP boots.
- Branding: canonical leaping-jaguar logo, wordmark, boot logo, system icon,
  wallpapers, fonts.
- Documentation set updated with desktop/driver/graphics evidence.

## In progress / next

- Replace the bring-up platform expert with a real ACPI platform expert
  (PDACPIPlatform/IOACPIFamily) when it can be built without Xcode.
- Build/load the corecrypto, pthread, storage and HFS+ kexts so the bring-up
  fallbacks (patches 0008, 0011, 0015, 0017) and the mockfs-only root path can
  be retired.
- SMP/AP startup. `CheaterPlatformExpert` is UP-only, so QEMU defaults to
  `-smp 1`.
- Graphics hardening: damage rectangles, double buffering, 60 fps measurement
  on non-TCG hardware, separate application processes and a compositor client
  protocol.
- Minimal libc, standalone core utilities, writable/persistent storage and a
  service manager.

## Blocked

- **GitHub push and release upload**: `git push origin master` fails with
  `could not read Username for 'https://github.com'` on this host. No `gh`
  CLI, SSH keys, keychain item or `GH_TOKEN`/`GITHUB_TOKEN` are available.
  The verified release bundle is staged in `dist/` (see D-028) and
  `python3 scripts/github-release.py --dry-run` passes, but publishing
  requires a token with `Contents: Read and write` (set `GH_TOKEN`).
- **HFS+ root mount**: no HFS kext is built or linked yet; mockfs CheaterFS is
  the working root.
- **PDACPIPlatform / IOACPIFamily**: cannot be built with the Command Line
  Tools alone (require Xcode-only facilities / private headers).
- **pthread security framework**: pthread BSD syscalls need the pthread kext;
  the shell and desktop are single-threaded and do not use them.
- **XNU 11215 (modern)**: private KDK `TrustCache/API.h` / TXM. XNU 8020
  chosen.
- **VirtualBox VM execution**: VirtualBox and `VBoxManage` are not installed on
  the build host. The ISO was executed under QEMU/OVMF instead; VirtualBox
  firmware/GOP behaviour remains unverified here.

## Artifacts

| Artifact | Path | State |
|---|---|---|
| Kernel | `build/kernel/kernel.release` | Built, verified Mach-O, boots to userspace and Velocity in QEMU |
| Userspace | `build/userspace/bin/*` | `cheater-init`, `csh-cheater`, `cheaterfetch`, `velocityd`, `capp`, `hello`; built and tested |
| App bundle | `build/apps/Hello.capp/` | Packed/validated by `scripts/mkcapp.py`; staged as `/Applications/Hello.capp` |
| Graphics | `build/graphics/{cgfx.o,velocity_font.o,iso_font.o}` | Built by `make graphics` (Inter atlas generated from OFL font) |
| CRI assets | `build/assets/*.cri` | Generated by `scripts/mkassets.py` (`make desktop`) |
| CheaterFS root archive | `build/mockfs.img` | Built by `make rootfs`, includes Velocity, `capp` and `/Applications/Hello.capp`, booted as `ramdisk.img` |
| HFS+ root image | `build/rootfs.img` | Built, not yet mountable by this kernel |
| Loader | `build/bootloader/BOOTX64.EFI` | Built, PE32+ EFI |
| ESP image | `build/image/esp.img` | Built, boots to Velocity desktop + Cheater shell under OVMF |
| Bootable UEFI ISO | `build/image/cheater-os.iso` | Built (47,075,328 bytes, EFI-only), boots to Velocity desktop under QEMU/OVMF from `-cdrom`; VirtualBox run not performed |
| El Torito ESP image | `build/image/iso-esp.img` | 28 MB FAT16 embedded in the ISO catalog entry |
| ISO boot session | `build/logs/qemu-iso-serial.log`, `build/logs/iso-smoke-desktop.png` | XNU -> mockfs -> `/dev/fb0` + `/dev/input0` -> `velocityd` desktop from the ISO; `make iso-smoke` passes |
| Serial shell boot log | `build/logs/qemu-boot26.out` | XNU -> mockfs -> PID 1 -> shell session |
| GUI boot session | `build/logs/qemu-gui-serial.log` | XNU -> mockfs -> `/dev/fb0` + `/dev/input0` -> `velocityd` ready |
| GUI screenshots | `build/logs/gui-01-*.png` .. `gui-21-*.png` | 25 real framebuffer captures from the passing smoke test |
| GUI smoke log | `build/logs/gui-smoke-lucide.log` | Script output from the latest passing run (45 checks, 25 screenshots) |
| Host test log | `build/logs/test-lucide.log` | All host tests passed for the Lucide icon build |
| Release bundle | `dist/` (git-ignored) | 11 files, 75,876,876 bytes (refreshed 2026-12-24), checksum-verified by `scripts/package-release.py`; GitHub upload blocked by missing token |
| Earlier milestone logs | `build/logs/qemu-boot*.out` | Boot history including panics and fixes |

## Next actions

1. Provide a GitHub token with `Contents: Read and write` (`GH_TOKEN`) and
   run `make release-upload` to push the latest work and publish the verified
   `dist/` release bundle (`v0.1.0`).
2. On a host with VirtualBox, boot `build/image/cheater-os.iso` in an EFI VM
   (2048 MB, 1 CPU, optical drive first) and record the result and GOP mode
   in `docs/TEST_RESULTS.md`; this host only executed the QEMU/OVMF path.
3. Move toward a real kext set (corecrypto, pthread, ACPI platform expert,
   storage/HFS+) and SMP bring-up.
4. Add damage-based partial redraw, double buffering and a compositor client
   protocol; measure frame rate outside TCG.
5. Add a minimal libc and standalone utilities on top of `libcheater`.
6. Record every result in `docs/TEST_RESULTS.md` and update this file.

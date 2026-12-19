# Progress

Last updated: 2026-12-19.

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
  `cheaterfetch` and `velocityd`.
- **UEFI loader built** (`BOOTX64.EFI`, PE32+ EFI application) and 128 MB ESP
  image assembled, including a local `ramdisk.img` loaded by xnu-loader.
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
  gradients, alpha blending, bitmap text and CRI1 images. Optimized during
  desktop bring-up (exact div255 blend, row-span fills, single-pass shadows);
  warm full-frame repaint measured about 42-69 ms render + 9-16 ms present
  under QEMU TCG after a ~0.56 s first frame.
- **Velocity desktop (`desktop/velocity/`, `velocityd`, 79 KB static Mach-O)**:
  wallpaper, top bar with clock/date, three desktop icons, four-slot dock with
  hover tooltips, software cursor, and Welcome, Terminal, Files, Settings and
  About windows with focus, drag, minimize/restore, maximize/restore and close.
  Terminal executes real syscall-backed commands (`help`, `echo`, `pwd`, `ls`,
  `cat`, `date`, `whoami`, `uname`, `cheaterfetch`, `clear`, `open ...`,
  `about`, `files`, `settings`, `terminal`, `welcome`, `exit`). Files reads
  the live CheaterFS root. Settings toggles dim wallpaper, desktop icons and
  12/24-hour clock live.
- **GUI smoke test passes** (`python3 scripts/gui-smoke.py`): boots the real
  ESP in QEMU/OVMF, drives PS/2 keyboard/mouse through the QEMU monitor and
  verifies framebuffer pixels across 21 screenshots (`build/logs/gui-01-*.png`
  .. `gui-21-*.png`) plus the serial log. See `docs/TEST_RESULTS.md`.
- **Syscall ABI fix**: XNU `unix_syscall64` writes `rdx` on return;
  `libcheater`'s `cheater_syscall6` now loads its third argument into `rdx`
  inside the assembly and declares `rdx` clobbered (previously an earlier
  `ioctl` zeroed a live pointer and crashed the desktop during bring-up).
- **Host tests pass** (`make test`): binary format including `velocityd`, CRI
  asset headers/sizes, patch 0019 applied, shell built-ins, host file access,
  `cheaterfetch`, CheaterFS archive format, archive contents with Velocity,
  and the host-side layout preview in `tools/velocity-preview/`.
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

- **GitHub push**: `git push origin master` fails with
  `could not read Username for 'https://github.com': Device not configured`
  on this host. No `gh` CLI, SSH keys or stored GitHub credentials are
  available. A remote with working credentials is needed to publish.
- **HFS+ root mount**: no HFS kext is built or linked yet; mockfs CheaterFS is
  the working root.
- **PDACPIPlatform / IOACPIFamily**: cannot be built with the Command Line
  Tools alone (require Xcode-only facilities / private headers).
- **pthread security framework**: pthread BSD syscalls need the pthread kext;
  the shell and desktop are single-threaded and do not use them.
- **XNU 11215 (modern)**: private KDK `TrustCache/API.h` / TXM. XNU 8020
  chosen.

## Artifacts

| Artifact | Path | State |
|---|---|---|
| Kernel | `build/kernel/kernel.release` | Built, verified Mach-O, boots to userspace and Velocity in QEMU |
| Userspace | `build/userspace/bin/*` | `cheater-init`, `csh-cheater`, `cheaterfetch`, `velocityd`; built and tested |
| Graphics | `build/graphics/{cgfx.o,iso_font.o}` | Built by `make graphics` |
| CRI assets | `build/assets/*.cri` | Generated by `scripts/mkassets.py` (`make desktop`) |
| CheaterFS root archive | `build/mockfs.img` | Built by `make rootfs`, includes Velocity, booted as `ramdisk.img` |
| HFS+ root image | `build/rootfs.img` | Built, not yet mountable by this kernel |
| Loader | `build/bootloader/BOOTX64.EFI` | Built, PE32+ EFI |
| ESP image | `build/image/esp.img` | Built, boots to Velocity desktop + Cheater shell under OVMF |
| Serial shell boot log | `build/logs/qemu-boot26.out` | XNU -> mockfs -> PID 1 -> shell session |
| GUI boot session | `build/logs/qemu-gui-serial.log` | XNU -> mockfs -> `/dev/fb0` + `/dev/input0` -> `velocityd` ready |
| GUI screenshots | `build/logs/gui-01-*.png` .. `gui-21-*.png` | 21 real framebuffer captures from the passing smoke test |
| GUI smoke log | `build/logs/gui-smoke.log` | Script output from the passing run |
| Host test log | `build/logs/test9.log` | All host tests passed (pre-desktop run; newer run also passed with desktop checks) |
| Earlier milestone logs | `build/logs/qemu-boot*.out` | Boot history including panics and fixes |

## Next actions

1. Make GitHub authentication available and push the latest work (patch 0019,
   libcheater, cgfx, Velocity desktop, tests and docs).
2. Move toward a real kext set (corecrypto, pthread, ACPI platform expert,
   storage/HFS+) and SMP bring-up.
3. Add damage-based partial redraw, double buffering and a compositor client
   protocol; measure frame rate outside TCG.
4. Add a minimal libc and standalone utilities on top of `libcheater`.
5. Record every result in `docs/TEST_RESULTS.md` and update this file.

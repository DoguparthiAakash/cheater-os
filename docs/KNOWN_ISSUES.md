# Known Issues

This file lists real, current limitations. It is not a wish list.

## Build

1. **XNU 11215 cannot be built publicly.** It requires the private KDK header
   `TrustCache/API.h` and TXM/PPL interfaces. XNU 8020 is used instead.
2. **`BUILD_WERROR=0` is required.** clang 17 promotes warnings that XNU 8020
   does not satisfy. All actual errors are still fixed in patches.
3. **The public SDK lacks `availability.pl` and the firehose headers/library.**
   The project uses a shadow SDK and builds `libfirehose_kernel.a` from
   libdispatch source. A clean host without the shadow SDK cannot build XNU.
4. **The XNU build prints a benign `xcrun` error.** XNU's build scripts try to
   look up `PlatformPath`; the message does not stop the build. The first real
   error must be read from the log.
5. **The symbol-set export lists are Apple-build-specific.** Three stale entries
   are removed by patch 0003. Future XNU updates may need similar audits.
6. **PDACPIPlatform and IOACPIFamily are not built.** They were fetched but
   cannot be built with the Command Line Tools alone, and are not linked into
   the kernel. The current platform expert is a small built-in bring-up driver
   (patch 0007), not a complete ACPI implementation.
7. **Patches 0013 and 0016 were folded into 0018.** The numbering has gaps
   because those earlier mockfs patches were absorbed by the CheaterFS-aware
   mockfs rewrite (`0018-xnu-8020-mockfs-cheaterfs-archive-root.patch`).

## Boot

8. **The root filesystem is a read-only mockfs CheaterFS archive.** The root
   device (`md0`) is a CheaterFS archive built by `scripts/mkcheaterfs.py` and
   parsed into an in-memory tree by patch 0018. The HFS+ image
   (`build/rootfs.img`) is built but cannot be mounted because no HFS kext is
   linked or loaded.
9. **No kexts are loaded.** The kernel is a standalone `MH_EXECUTE` image
   with built-in drivers only. This forces several bring-up measures:
   - patch 0008 serves randomness from the built-in early DRBG instead of
     corecrypto's `cckprng`;
   - patch 0009 leaves pthread syscalls unavailable (no pthread kext);
   - patch 0011 skips TCP Fast Open key setup while `g_crypto_funcs` is NULL;
   - patch 0014 guards missing `IOMedia`/`IOBlockStorageDriver` meta classes;
   - patch 0015 uses the built-in SHA-256 when corecrypto is not registered;
   - patch 0017 registers the ramdisk through the permanent physmap.
10. **The platform expert is UP-only.** `CheaterPlatformExpert` calls
    `ml_set_max_cpus(1)` and does not start APs, so QEMU defaults to `-smp 1`.
    `ml_wait_max_cpus()` would block with SMP > 1 until an ACPI/MADT-aware
    platform expert brings secondary CPUs up.
11. **The platform expert is a bring-up shim.** It satisfies I/O Kit matching
    and publishes the loader's top-level device-tree nubs, but it is not the
    final ACPI/PCI/timer implementation.
12. **No real storage or HFS+ driver.** `md0` block I/O reaches the mockfs
    archive through the built-in memory-disk path; there is no AHCI, virtio or
    HFS+ stack.
13. **`/sbin/launchd` is a copy of `cheater-init` in the CheaterFS archive.**
    The packer dereferences the symlink because mockfs has no symlink node
    type. It is not a launchd implementation and does not speak launchd's
    private protocols.
14. **The root image is unencrypted and Secure Boot is disabled.** OVMF is used
    for development only.
15. **Scripted serial input interleaves with output.** When commands are piped
    into QEMU's serial stdio faster than the shell consumes them, the tty line
    discipline echoes later input while earlier output is still being written.
    Each command still executes correctly, and interactive typing (waiting for
    the prompt) is not affected.

## Userspace

16. **No libc.** Programs use `libcheater` and raw syscalls. There is no
    `malloc`, `printf`, locale, threading or environment management layer.
17. **Static binaries only.** There is no dyld and no shared library support.
18. **No job control or signals in the shell.** Ctrl-C handling is local to the
    line editor; pipelines and background jobs are not implemented. The shell
    relies on the tty line discipline for input echo; backspace edits the
    shell's buffer but does not redraw the erased character itself.
19. **`ls` does not show permissions or sizes.** It uses `getdirentries64` and
    `d_type`; a full `stat64` formatter is not written yet.
20. **The shell has no history or tab completion.** It is intentionally small.
21. **The host smoke test is not a kernel test.** Passing on macOS validates the
    syscall wrappers and logic; the QEMU boot log is the kernel/userspace test.
22. **Raw `fork` ABI is Darwin-specific.** XNU's raw fork syscall returns the
    child PID in `rax` to both processes and sets `rdx=1` in the child.
    `libcheater`'s `cheater_fork()` converts this to PID/0; programs bypassing
    that wrapper must do the same.
23. **`/etc/rc` and `/etc/fstab` are placeholders.** `cheater-init` does not
    parse them; `/dev` is populated by devfs, not the archive.

## Graphics and desktop

24. **Velocity is a single-process compositor.** Welcome, Terminal, Files,
    Settings and About are in-process modules inside `velocityd`; there is no
    compositor client protocol, shared-memory surface, window-server security
    or separate application process. Closing the terminal is not running
    `csh-cheater`.
25. **Full-frame CPU repaint; no damage tracking or double buffering.** Every
    dirty state repaints all 1280x800 pixels into a static 4 MB buffer and
    writes the whole frame to `/dev/fb0` with one `write(2)`. Under QEMU TCG
    an instrumented warm frame measured about 42-69 ms render plus 9-16 ms
    present (roughly 12-20 fps during input repaints), and the first frame
    about 0.56 s while TCG warms up. That does not meet the 60 fps design
    target and has not been measured on native hardware or with a GPU.
26. **CRI1 assets are uncompressed and font coverage is limited.** The 20
    CRI1 assets (3 logos + 14 Lucide UI icons + 3 Lucide window controls,
    ~0.35 MB total; wallpapers are procedural and cached in memory) are raw
    pixels loaded entirely in memory. Default UI
    text now uses an anti-aliased atlas baked at build time from the OFL Inter
    font, but only ASCII 32..126 at two fixed pixel sizes (16 and 32 px line
    boxes); there is no runtime TTF rasterizer, kerning shaping or Unicode
    coverage, and non-ASCII/terminal glyphs use the 8x16 bitmap font. Building
    the atlas and icon CRIs needs macOS CoreText/AppKit (`scripts/font2atlas.m`,
    `scripts/svg2png.m`).
27. **Input is polled PS/2 only (patch 0019 built-in driver, not a kext).**
    The i8042 path is single-CPU polling with 3-byte mouse packets and 9-bit
    relative deltas. Packets with overflow flags drop motion; there is no
    wheel, absolute pointer/tablet/touch, keyboard repeat configuration or
    hotplug. QEMU's PS/2 queue can lose bytes while the compositor is
    repainting, so `scripts/gui-smoke.py` moves in steps of at most 48 px,
    waits for the framebuffer cursor pixel to confirm the move, and resends
    any remaining delta. `/dev/fb0` and `/dev/input0` are created mode 0666.
28. **Desktop state is per-boot and the layout is fixed for 1280x800.** The
    Settings toggles (Dim wallpaper, Desktop icons, 24-hour clock) are not
    persisted. The reference layout and static screen buffer assume the QEMU
    1280x800 XRGB framebuffer; other modes are clamped or untested. The
    built-in terminal is a line-oriented command interpreter (not
    `csh-cheater`), and Files is read-only with no rename, copy or delete.
29. **The display/input driver is bring-up kernel C, not an I/O Kit kext.**
    Patch 0019 reads the loader-provided `vinfo` linear framebuffer and polls
    the i8042 controller; it does no mode setting, EDID, hotplug or GPU
    acceleration. A real display/input kext stack remains future work.

## Security

30. **No sandbox, SIP, encryption, notarization or T2 support.** See
    `docs/SECURITY.md`.
31. **The serial shell and desktop run as root with no authentication.** Do
    not expose the QEMU serial console, framebuffer or input devices, or add
    networking to an untrusted environment.
32. **Development kexts, if added, are unsigned.** Do not treat the first image
    as a secure system.

## Repository

33. **GitHub push is blocked on host credentials.** `git push origin master`
    currently fails with
    `fatal: could not read Username for 'https://github.com': Device not configured`.
    No `gh` CLI, SSH key or stored HTTPS credential is available on the host.
34. **Some documents describe target state, not implemented state.** The
    `PROGRESS`, `TEST_RESULTS` and `KNOWN_ISSUES` files are the source of truth.

## ISO and VirtualBox

35. **The bootable ISO is EFI-only.** `build/image/cheater-os.iso` has an El
    Torito validation entry with platform `0xEF` and one bootable
    no-emulation initial entry pointing at the embedded FAT16 ESP image. It
    has no PC-BIOS boot image or hybrid MBR/GPT, so legacy BIOS VMs, BIOS
    boot order and optical-boot code that only understands platform `0x00`
    will not boot it. Secure Boot must remain disabled.
36. **VirtualBox itself was not tested.** VirtualBox and `VBoxManage` are not
    installed on the build host. The ISO was booted and screenshotted under
    QEMU/OVMF (`make iso-smoke`), which shares the EDK2 El Torito concept but
    is not VirtualBox's firmware. The documented `--firmware efi` setup,
    optical attachment and boot order have not been executed. VirtualBox's
    GOP framebuffer mode is also unmeasured; `velocityd` accepts 32-bit XRGB
    modes up to 1280x800, but only 1280x800 under QEMU/OVMF is verified.

## PureDarwin desktop adaptation

37. **Velocity adapts PureDarwin's desktop; it does not run PureDarwin's
    apps.** PureDarwin's `src/Userspace` desktop requires AppKit,
    CoreFoundation, CoreGraphics, QuartzCore, WindowServer, Wayland/Mesa and
    dynamic libs that Cheater OS does not have. Only the layout, constants,
    gradients and selected icons were reimplemented in C inside the static
    `velocityd`. PureDarwin's desktop reference is pinned at
    `58a6c90981a9ace630ec60970a965a95d08080dc`; its licence/notice files are
    in `assets/puredarwin/`. The older Trenta-derived icon SVGs are retained
    there as CC BY-SA 4.0 reference sources but are no longer used by
    Velocity; the active UI icon set and window-control glyphs come from the
    ISC-licensed Lucide icon pack (`assets/lucide/`, D-031). Official Apple
    icon artwork is not used.
38. **Menu bar, status glyphs and Settings search are decorative.** The
    `Velocity`/app titles, search, battery, Wi-Fi and volume glyphs and the
    `Search settings` field draw only; there are no menus, Spotlight search,
    network/battery services or actual volume control. Settings state
    (including the wallpaper preset) is per-boot and not persisted.
39. **Files and Settings have fixed small-screen capacities.** Files shows
    at most `cols * rows` entries (20 at the default 760x600: 5 columns x 4
    rows) with no scrolling, and its sidebar is a fixed list of five
    CheaterFS paths. Labels truncate with `..` when wider than a cell. The
    Settings swatch picker offers four bundled procedural pictures (Sunset,
    Lagoon, Dusk, Graphite); there is no custom wallpaper import.
40. **Layout geometry is tuned for 1280x800.** The tuned defaults (Welcome
    `(44,88,520,400)`, Terminal `(580,348,672,372)` below the desktop-icon
    column, Files `(260,78,760,600)`, Settings `(260,88,760,580)`, About
    `(360,168,560,420)`, dock `239x63` at `(520,731)`, first icon column at
    `x=1170`) assume the QEMU/OVMF 1280x800 framebuffer. Window bounds are
    clamped for other modes, but icon rows, Files capacity and the Terminal
    row count have only been exercised at 1280x800.


## Packaging, fonts and application images (2026-12-23)

41. **GitHub release is staged but not published.** `dist/` holds the
    checksum-verified 0.1.0 release bundle (ISO + compressed disk images,
    kernel, notes, licences). The host has no GitHub token or stored
    credentials, so neither `git push` nor `scripts/github-release.py`
    upload can complete; see D-028 and `docs/BUILD.md`.
42. **San Francisco font is not bundled; Inter is the default UI font.**
    Apple's SF font is proprietary and not redistributable under the project's
    licence rules, so it is not used. The desktop instead links a coverage
    atlas baked from the bundled OFL-1.1 Inter (`assets/fonts/Inter.ttf`,
    ASCII 32..126 at 16/32 px); the terminal keeps the 8x16 bitmap face.
    Text metrics approximate PureDarwin rather than matching SF exactly, and
    text beyond ASCII falls back to the bitmap font (D-029, D-030).
43. **No Apple app image / official Apple app support; `.capp` is Cheater's
    own format.** There is no network driver, writable root, dynamic linker,
    libSystem, ObjC/AppKit frameworks, HFS+/APFS or DMG mounter, so official
    Apple apps cannot be downloaded or executed; Apple's licences also
    prohibit redistribution/use here. Cheater `.capp` bundles (`docs/CAPP.md`)
    hold validated static x86_64 Mach-O programs and currently run from the
    shell as console apps (`/Applications/Hello.capp`). There is no app store,
    downloader, signature/entitlement system or compositor client protocol for
    third-party GUI windows yet (D-029, D-030).

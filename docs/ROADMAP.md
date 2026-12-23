# Roadmap

The roadmap is ordered by dependency, not by enthusiasm. A phase ends only
when its evidence is recorded in `docs/TEST_RESULTS.md`.

## Phase 0 — Bootstrap (complete)

- [x] Repository layout and branding
- [x] Host doctor
- [x] Pinned source lock and fetch tool
- [x] Build real XNU 8020 kernel
- [x] Build static Mach-O userspace and smoke-test the shell on the host
- [x] Build the UEFI loader
- [x] Assemble the ESP image
- [x] Boot XNU in QEMU and capture serial output
- [x] Build a bootable EFI-only ISO (`build/image/cheater-os.iso`) and verify
  optical-drive boot + desktop screendump under QEMU/OVMF (`make iso-smoke`)

## Phase 1 — First boot (complete)

- [x] Loader reaches XNU entry
- [x] XNU prints early boot output
- [x] Platform expert initializes (built-in bring-up `CheaterPlatformExpert`)
- [x] Root image mounts (multi-file CheaterFS archive via extended mockfs)
- [x] `cheater-init` runs as PID 1
- [x] `csh-cheater` prompt appears on serial
- [x] Shell commands run under Cheater (`uname`, `ls`, `cat`, `cheaterfetch`,
  `echo`, `pwd`, `help`, `exit`)

## Phase 2 — Usable single-user system (current)

- [ ] Minimal libc (`malloc`, `printf`, errno, environment)
- [ ] Core utilities: `ls`, `cat`, `cp`, `mv`, `sh`
- [~] devfs mounted over `/dev`; procfs mount policy not implemented
- [ ] Persistent writable data volume (current root is read-only mockfs)
- [ ] Basic user management
- [ ] Real ACPI platform expert and loadable kexts (corecrypto, pthread,
  storage, HFS+) to retire the bring-up patches
- [ ] Validate `build/image/cheater-os.iso` in VirtualBox's EFI firmware
  (setup documented; VirtualBox absent on the build host, so unverified)

## Phase 3 — Graphics (first desktop delivered; hardening ongoing)

- [x] Framebuffer driver for QEMU (`/dev/fb0`, patch 0019, built-in bring-up
  character device with `FB_GET_INFO`/`FB_CLEAR` ioctls)
- [x] Cheater Graphics software renderer (`graphics/renderer/cgfx.c`)
- [x] Velocity compositor with windows (`velocityd`: Welcome, Terminal, Files,
  Settings, About; focus, drag, minimize, maximize, close)
- [~] `velocity-terminal` running `csh-cheater` — the built-in terminal is an
  in-process line command interpreter using real syscalls, not `csh-cheater`
  in a PTY
- [x] PureDarwin-adapted interface: translucent menu bar, floating dock,
  right-aligned desktop icons, live settings toggles and four procedural
  wallpapers (Sunset/Lagoon/Dusk/Graphite)
- [ ] Damage rectangles, double buffering, 60 fps validation on non-TCG
  hardware
- [ ] Separate application processes and compositor client protocol
- [ ] Vector fonts / anti-aliasing, additional drivers (network, storage)

## Phase 4 — Applications and SDK

- [ ] CheaterKit SDK headers, libraries and `cc` wrapper
- [ ] Files, text editor, image viewer
- [ ] Package format and installer
- [ ] Documentation for third-party developers

## Phase 5 — Hardware and security

- [ ] ACPI platform expert on real hardware
- [ ] Storage and input drivers
- [ ] Signed boot policy
- [ ] Kext signing policy
- [ ] Encrypted data volume

## Non-goals

- Running macOS applications or using Apple frameworks.
- Being a Linux distribution.
- A web desktop or an OS simulation.
- A Hackintosh configuration or a macOS installer.
- Shipping proprietary Apple code or artwork.

## How phases are accepted

A checkbox turns on only when:

1. the code exists in the repository;
2. a reproducible command builds it;
3. a real test produced the expected output or a screenshot;
4. `docs/TEST_RESULTS.md` records the command, environment and result;
5. known limitations are added to `docs/KNOWN_ISSUES.md`.

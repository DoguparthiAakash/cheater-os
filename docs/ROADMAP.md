# Roadmap

The roadmap is ordered by dependency, not by enthusiasm. A phase ends only
when its evidence is recorded in `docs/TEST_RESULTS.md`.

## Phase 0 — Bootstrap (current)

- [x] Repository layout and branding
- [x] Host doctor
- [x] Pinned source lock and fetch tool
- [x] Build real XNU 8020 kernel
- [x] Build static Mach-O userspace and smoke-test the shell on the host
- [ ] Build the UEFI loader
- [ ] Assemble the ESP image
- [ ] Boot XNU in QEMU and capture serial output

## Phase 1 — First boot

- [ ] Loader reaches XNU entry
- [ ] XNU prints early boot output
- [ ] Platform expert initializes
- [ ] Root image mounts
- [ ] `cheater-init` runs as PID 1
- [ ] `csh-cheater` prompt appears on serial

## Phase 2 — Usable single-user system

- [ ] Minimal libc (`malloc`, `printf`, errno, environment)
- [ ] Core utilities: `ls`, `cat`, `cp`, `mv`, `sh`
- [ ] devfs and procfs mount policy
- [ ] Persistent writable data volume
- [ ] Basic user management

## Phase 3 — Graphics

- [ ] Framebuffer driver for QEMU
- [ ] Cheater Graphics software renderer
- [ ] Velocity compositor with one window
- [ ] `velocity-terminal` running `csh-cheater`
- [ ] Dock, top bar, settings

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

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

## Boot

6. **The kernel does not reach BSD yet.** The loader and kernel boot in
   QEMU/OVMF, but the kernel panics at
   `IOPlatformExpert.cpp:2314` (`Unable to find driver for this platform:
   "ACPI"`) because no platform expert is present.
7. **Platform kexts are not integrated.** PDACPIPlatform and IOACPIFamily are
   fetched but are not linked into the kernel image and are not loaded as
   kexts. This is the current boot blocker.
8. **`/sbin/launchd` is a symlink to `cheater-init`.** It is not a launchd
   implementation and does not speak launchd's private protocols.
9. **The root image is HFS+ and unencrypted.** Encryption and a read-only root
   are later milestones.
10. **Secure Boot is disabled.** The OVMF image is for development only.

## Userspace

11. **No libc.** Programs use `libcheater` and raw syscalls. There is no
    `malloc`, `printf`, locale, threading or environment management layer.
12. **Static binaries only.** There is no dyld and no shared library support.
13. **No job control or signals in the shell.** Ctrl-C handling is local to the
    line editor; pipelines and background jobs are not implemented.
14. **`ls` does not show permissions or sizes.** It uses `getdirentries64` and
    `d_type`; a full `stat64` formatter is not written yet.
15. **The shell has no history or tab completion.** It is intentionally small.
16. **The host smoke test is not a kernel test.** Passing on macOS validates the
    syscall wrappers and logic, not Cheater's boot.

## Graphics and desktop

17. **No compositor or graphics stack exists yet.** Branding and design are
    present; Velocity is a specification at this point.
18. **No framebuffer driver.** The QEMU display path is not implemented.

## Security

19. **No sandbox, SIP, encryption, notarization or T2 support.** See
    `docs/SECURITY.md`.
20. **Development kexts, if added, are unsigned.** Do not treat the first image
    as a secure system.

## Documentation

21. **Some documents describe target state, not implemented state.** The
    `PROGRESS`, `TEST_RESULTS` and `KNOWN_ISSUES` files are the source of truth.

# Known Issues

This file lists real, current limitations. It is not a wish list. Items marked
implemented-but-unverified must not be treated as working until a fresh build
and captured QEMU boot log prove them.

## Build

1. **XNU 11215 cannot be built publicly.** It requires the private KDK header
   TrustCache/API.h and TXM/PPL interfaces. XNU 8020 is used instead.
2. **BUILD_WERROR=0 is required.** clang 17 promotes warnings that XNU 8020
   does not satisfy. All actual errors are still fixed in patches.
3. **The public SDK lacks availability.pl and firehose headers/library.**
   The project uses a shadow SDK and builds libfirehose_kernel.a from
   libdispatch source. A clean host without the shadow SDK cannot build XNU.
4. **The XNU build prints a benign xcrun error.** XNU's build scripts try to
   look up PlatformPath; the message does not stop the build. Read the first
   actual compiler/linker error in the build log.
5. **The symbol-set export lists are Apple-build-specific.** Three stale
   entries are removed by patch 0003. Future XNU updates may need similar
   audits.

## Boot

6. **The platform expert fix is implemented but unverified.** Patch 0007 adds
   CheaterPlatformExpert as an in-kernel IODTPlatformExpert subclass and gives
   it a high-priority match for the ACPI IOPlatformExpertDevice nub. It uses
   IOPlatformExpert::configure() to avoid the missing /options NVRAM assertion
   in IODTPlatformExpert::processTopLevel(). A fresh kernel build and QEMU log
   must confirm the class is compiled, matched and started.
7. **This is not full ACPI support.** PDACPIPlatform and IOACPIFamily are not
   integrated. The temporary expert sets max_cpus=1; AP startup, ACPI table
   enumeration, interrupt routing, timers and power management are not
   complete. QEMU SMP remains disabled by default.
8. **BSD and mockfs boot are unverified.** Patches 0008–0012 address known
   standalone-kernel assumptions and enable mockfs, while the loader patch
   loads ramdisk.img and passes rd=md0. No fresh log yet proves bsd_init or a
   successful root mount.
9. **/sbin/launchd is a symlink to cheater-init.** It is not a launchd
   implementation and does not speak launchd's private protocols.
10. **The full root image is HFS+ and unencrypted.** The initial mockfs path
    boots a single Mach-O cheater-init payload; it does not mount the staged
    multi-file HFS+ root image.
11. **Secure Boot is disabled.** The OVMF image is for development only.

## Userspace

12. **No libc.** Programs use libcheater and raw syscalls. There is no
    malloc, printf, locale, threading or environment management layer.
13. **Static binaries only.** There is no dyld and no shared library support.
14. **No job control or signals in the shell.** Ctrl-C handling is local to
    the line editor; pipelines and background jobs are not implemented.
15. **ls does not show permissions or sizes.** It uses getdirentries64 and
    d_type; a full stat64 formatter is not written yet.
16. **The shell has no history or tab completion.** It is intentionally small.
17. **The host smoke test is not a kernel test.** Passing on macOS validates
    syscall wrappers and logic, not Cheater's boot.

## Graphics and desktop

18. **No compositor or graphics stack exists yet.** Branding and design are
    present; Velocity is a specification at this point.
19. **No framebuffer driver.** The QEMU display path is not implemented.

## Security

20. **No sandbox, SIP, encryption, notarization or T2 support.** See
    docs/SECURITY.md.
21. **Development kexts, if added, are unsigned.** Do not treat the first
    image as a secure system.

## Validation policy

22. **A green host test is not a successful OS boot.** The macOS integration
    workflow must build XNU, assemble the image and capture the QEMU serial
    milestones. Only observed log markers may be recorded as complete.

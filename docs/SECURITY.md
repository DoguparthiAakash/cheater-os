# Security

## Current posture

Cheater OS is a development system. It does not claim the security properties
of macOS. In particular, the first releases do **not** provide:

- Secure Boot trust chains or Apple notarization;
- System Integrity Protection;
- FileVault or full-disk encryption;
- T2/SEP or Touch ID;
- a hardened runtime for third-party applications;
- a signed kernel extension policy.

These are not omissions by accident. They require platform firmware, private
interfaces or a much larger signed-update infrastructure. The project documents
the real state instead of inheriting Apple's claims.

## Principles

1. **Least privilege by default.** Userspace starts as a non-root user where
   possible; PID 1 runs as root because the kernel requires it.
2. **No ambient Apple binaries.** Only source-built components are used.
3. **Upstream trust is explicit.** `sources.lock` pins every revision and
   `THIRD_PARTY_NOTICES` records licenses.
4. **Reproducible patches.** Kernel changes are reviewable patch files.
5. **No silent network or disk access.** Build scripts do not install software
   or write to host disks without an explicit command.
6. **Development exceptions are named.** Unsigned kexts or debug boot arguments
   must be documented in the test log.

## Boot security

The first QEMU image uses OVMF without Secure Boot. That is acceptable for a
development VM. A future hardware target would need:

- a signed loader;
- a measured boot chain;
- a policy for kernel and kext signatures;
- recovery and rollback handling.

None of that is implemented. At present the boot chain runs an unsigned
standalone kernel and a read-only CheaterFS ramdisk archive built by the
repository, then starts an unauthenticated root shell on the serial console.
The mockfs CheaterFS parser (patch 0018) is a bring-up filesystem that trusts
the ramdisk supplied by the boot loader; it validates magic, version, bounds,
entry count and extent alignment, but there is no signature or integrity chain
for the ramdisk.

## Kernel attack surface

XNU is a large kernel. The project does not pretend its syscall surface is
minimal. The initial mitigations are inherited from XNU 8020 and the build:

- `BUILD_WERROR=0` is a compiler-compatibility setting, not a security
  relaxation;
- KASLR is supported by the loader;
- the development image does not enable KASAN because it changes performance
  and memory layout;
- no third-party kext is loaded in the first image;
- several boot-time fallbacks (early DRBG, optional pthread, TCP Fast Open
  guard, built-in SHA-256, physmap ramdisk registration) exist only because no
  kexts are loaded; they are documented in `docs/KERNEL.md` and are not claimed
  to be final security designs.

## Userspace security

The first userspace has no dynamic linker, no environment sanitization layer
and no privilege separation beyond UID/GID. It is a root shell on a serial
console plus a root desktop process, not a multi-user system. There is no
login, authentication or access control. Do not expose it to untrusted
networks or pass-through host devices.

The kernel patch 0019 device nodes `/dev/fb0` and `/dev/input0` are created
with mode `0666`: any process in this single-user system can read or overwrite
the framebuffer and can inject keyboard/mouse events. There is no window-system
security, input focus isolation or per-client surface permission model because
Velocity is currently one in-process compositor with no client protocol. The
smoke test's QEMU monitor socket is a local development tool and is removed on
exit; it is not a production interface.

## Reporting

Security issues in Cheater OS original code should be reported privately to the
project maintainer. Issues in upstream XNU, libdispatch, libplatform, GNU-EFI
or xnu-loader should also be reported upstream.

## Roadmap

1. Define a signed boot policy for the QEMU image.
2. Add a minimal capability model for Velocity clients.
3. Add a read-only root and a writable data volume.
4. Add disk encryption once the storage stack is stable.
5. Add a kext signing policy before loading third-party drivers.

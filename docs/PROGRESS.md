# Progress

Last updated: 2026-12-17.

## Verified complete

- Project repository, directory layout and source lock.
- Dependency doctor (`make doctor`).
- Pinned fetch tool and version-controlled patches:
  - XNU patches 0001–0012 and 0014–0015, 0017–0018
    (0013 and 0016 were folded into 0018; numbers are not reused);
  - xnu-loader patches 0001–0002.
- Shadow SDK with independent `availability.pl`.
- `iig` built from PureDarwin iig-tools.
- `libfirehose_kernel.a` built from Apple libdispatch source.
- **Real XNU 8020.140.41 kernel built** as Mach-O x86_64.
- **Static Mach-O userspace built**: `cheater-init`, `csh-cheater`,
  `cheaterfetch`.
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
    `/bin/csh-cheater`; the shell prompt appears on the QEMU serial console.
- **Multi-file root filesystem**: `scripts/mkcheaterfs.py` packs the staged
  root directory into a read-only CheaterFS archive (`build/mockfs.img`) that
  extended mockfs (patch 0018) parses at mountroot time. The archive supplies
  `/bin/csh-cheater`, `/usr/bin/cheaterfetch`, `/etc/cheater-release`,
  `/etc/motd`, `/etc/fstab`, `/etc/rc` and the directory tree.
- **Verified in Cheater userspace (boot 26, `build/logs/qemu-boot26.out`)**:
  `uname`, `ls /`, `ls /bin`, `ls /usr/bin`, `cat /etc/cheater-release`,
  `cat /etc/motd`, `cheaterfetch`, `echo`, `pwd`, `help`, and `exit`
  (init restarts the shell). `cheaterfetch` reports PID/UID/GID from the
  Cheater kernel and reads `/etc/cheater-release` from mockfs.
- **Host tests pass** (`make test`): binary format, shell built-ins, host file
  access, `cheaterfetch`, and a new self-contained CheaterFS archive-format
  test.
- Raw HFS+ root image still built (`build/rootfs.img`, 64 MB) for the future
  HFS+ root path; it is not what the current ESP boots.
- Branding: canonical leaping-jaguar logo, wordmark, boot logo, system icon,
  wallpapers, fonts.
- Documentation set.

## In progress / next

- Replace the bring-up platform expert with a real ACPI platform expert
  (PDACPIPlatform/IOACPIFamily) when it can be built without Xcode.
- Build/load the corecrypto, pthread, storage and HFS+ kexts so the bring-up
  fallbacks (patches 0008, 0011, 0015, 0017) and the mockfs-only root path can
  be retired.
- SMP/AP startup. `CheaterPlatformExpert` is UP-only, so QEMU defaults to
  `-smp 1`.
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
  the shell is single-threaded and does not use them.
- **XNU 11215 (modern)**: private KDK `TrustCache/API.h` / TXM. XNU 8020
  chosen.
- **Graphics/compositor**: design only; not started in code.

## Artifacts

| Artifact | Path | State |
|---|---|---|
| Kernel | `build/kernel/kernel.release` | Built, verified Mach-O, boots to userspace in QEMU |
| Userspace | `build/userspace/bin/*` | Built, host-tested and running under Cheater |
| CheaterFS root archive | `build/mockfs.img` | Built by `make rootfs`, booted as `ramdisk.img` |
| HFS+ root image | `build/rootfs.img` | Built, not yet mountable by this kernel |
| Loader | `build/bootloader/BOOTX64.EFI` | Built, PE32+ EFI |
| ESP image | `build/image/esp.img` | Built, boots to Cheater shell under OVMF |
| Latest boot log | `build/logs/qemu-boot26.out` | XNU -> mockfs -> PID 1 -> shell session |
| Host test log | `build/logs/test9.log` | All host tests passed |
| Earlier milestone logs | `build/logs/qemu-boot*.out` | Boot history including panics and fixes |

## Next actions

1. Make GitHub authentication available and push the kernel patches, loader
   patches, mockfs/CheaterFS work, scripts and docs.
2. Move toward a real kext set (corecrypto, pthread, ACPI platform expert,
   storage/HFS+) and SMP bring-up.
3. Add a minimal libc and standalone utilities on top of `libcheater`.
4. Implement framebuffer driver and the Cheater Graphics / Velocity stack.
5. Record every result in `docs/TEST_RESULTS.md` and update this file.

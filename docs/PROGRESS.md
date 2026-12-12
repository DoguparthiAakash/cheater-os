# Progress

Last updated: 2026-12-12.

## Verified complete

- Project repository, directory layout and source lock.
- Dependency doctor (`make doctor`).
- Pinned fetch tool and applied kernel patches (0001–0006).
- Shadow SDK with independent `availability.pl`.
- `iig` built from PureDarwin iig-tools.
- `libfirehose_kernel.a` built from Apple libdispatch source.
- **Real XNU 8020.140.41 kernel built** as Mach-O x86_64.
- **Static Mach-O userspace built**: `cheater-init`, `csh-cheater`,
  `cheaterfetch`.
- Shell smoke-tested on the host (built-ins, `ls`, `cat`, `cheaterfetch`).
- Raw HFS+ root image built (64 MB).
- Branding: logo, wordmark, boot logo, system icon, wallpapers, fonts.
- Documentation set.
- **UEFI loader built** (`BOOTX64.EFI`, PE32+ EFI application) and ESP image
  assembled with OVMF.
- **QEMU/OVMF boots the loader and the real XNU kernel.** The kernel reaches
  VM setup, the zone allocator, scheduler, IPC, ulock and I/O Kit, with full
  serial output captured in `build/logs/qemu-boot4.log`.

## In progress

- Platform expert integration. The first real boot reaches I/O Kit and panics
  with `Unable to find driver for this platform: "ACPI"` because no
  `IOPlatformExpert` subclass is present. PDACPIPlatform and IOACPIFamily are
  fetched but are not part of the kernel image or a loadable kext set yet.

## Blocked

- XNU 11215 (modern) — private KDK `TrustCache/API.h` / TXM. XNU 8020 chosen.
- Reaching `bsd_init`/`/sbin/launchd` — requires the platform expert.
- Ramdisk mounting — xnu-loader's ramdisk support is present but commented out
  in `upstream/xnu-loader/src/main.c`; it will be enabled once the kernel
  reaches BSD.
- Graphics/compositor — design only; not started in code.

## Artifacts

| Artifact | Path | State |
|---|---|---|
| Kernel | `build/kernel/kernel.release` | Built, verified Mach-O, boots in QEMU |
| Userspace | `build/userspace/bin/*` | Built, host-tested |
| Root image | `build/rootfs.img` | Built, HFS+ |
| Loader | `build/bootloader/BOOTX64.EFI` | Built, PE32+ EFI |
| ESP image | `build/image/esp.img` | Built, boots under OVMF |
| Boot log | `build/logs/qemu-boot4.log` | Current latest kernel serial log |
| GDB transcripts | `build/logs/lldb-*.log` | Loader/kernel debugging records |

## Next actions

1. Get an `IOPlatformExpert` implementation into the boot path
   (`PDACPIPlatform` + `IOACPIFamily`).
2. Boot the kernel past I/O Kit matching to `bsd_init`.
3. Enable ramdisk loading in xnu-loader and pass `rd=md0`.
4. Reach `cheater-init` and the Cheater shell.
5. Record every result in `docs/TEST_RESULTS.md` and update this file.

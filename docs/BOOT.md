# Booting Cheater OS

## Firmware and media

The first target is QEMU with OVMF/EDK2 x86_64 firmware. The same payload is
also packaged as a bootable EFI-only ISO (`build/image/cheater-os.iso`) for
virtual optical drives; the intended VirtualBox VM setup is documented below.
VirtualBox is not installed on the build host, so the recorded boot evidence
is from QEMU/OVMF (the ISO smoke test). No host disk, host EFI variable store
or host boot loader is touched.

Media layout:

```
esp.img (128 MB raw FAT16)
├── EFI/
│   └── BOOT/
│       ├── BOOTX64.EFI     xnu-loader
│       ├── kernel          Mach-O XNU kernel
│       └── boot-args.txt   loader boot arguments
└── ramdisk.img             CheaterFS root archive (mockfs)
```

`xnu-loader` searches every SimpleFileSystem volume for
`\EFI\BOOT\kernel` and `\ramdisk.img`. It can also fetch them over TFTP, but
Cheater OS uses local media for reproducible tests.

`ramdisk.img` is the CheaterFS archive built by `scripts/mkcheaterfs.py` from
the staged root (`build/mockfs.img`). XNU mounts it through its extended
built-in `mockfs` filesystem (patch 0018): mountroot reads the device with
`VNOP_READ`, parses the header and fixed-size entry table, and builds an
in-memory tree with real POSIX modes, fileids, directories, `readdir`, and
`blockmap` extents over the archive. `/sbin/launchd` is stored as a regular-file
copy of `cheater-init`; the archive contains `/bin/csh-cheater`,
`/usr/bin/cheaterfetch`, `/etc/*` and the directory hierarchy. The root `/dev`
node is created by mockfs as the devfs mountpoint and is skipped by the packer.

The 64 MB HFS+ image with the same staged tree (`build/rootfs.img`) is still
built by `make rootfs` for the future HFS+ root path; it is not what the
current ESP boots.

## Loader responsibilities

PureDarwin `xnu-loader` performs the following, all of which are non-trivial:

1. Open the kernel file from the ESP.
2. Parse the Mach-O header, segments and entry point.
3. Reserve a contiguous physical region below 2 GB for the kernel.
4. Copy segments to their physical addresses and apply the KASLR slide.
5. Build the XNU `boot_args` structure and device tree.
6. Load `ramdisk.img` into low memory and append `rd=` to the boot arguments.
7. Exit UEFI boot services.
8. Switch through 32-bit mode into the XNU entry point with the expected
   register state.

Cheater OS does not change the loader's boot ABI. Loader changes are kept as
patches in `boot/patches/` and applied by `scripts/build-bootloader.sh`:

- `0001-xnu-loader-enable-local-ramdisk.patch` enables `load_ramdisk()` for
  local `ramdisk.img`, publishes its physical range in the `/chosen/memory-map`
  `RAMDisk` property, and appends `rd=md0` to the kernel boot arguments when a
  ramdisk was loaded. It also relocates the EFI memory map, splits the
  descriptors overlapping the ramdisk so its pages are `EfiReservedMemoryType`
  (XNU's physical allocator must not reuse them), and fixes the descriptor
  coalescing index so adjacent same-type ranges actually merge. The pinned
  upstream commit had the ramdisk pieces commented out and its append helper
  appended only a space instead of `" rd=md0"`.
- `0002-xnu-loader-relink-when-objects-change.patch` makes the linked
  `BOOTX64.EFI` depend on the actual loader objects, so edits to `xnu-loader`
  are not silently ignored when only the source changes.

## QEMU invocation

`make run` uses the installed QEMU and EDK2 firmware:

```sh
qemu-system-x86_64 \
  -machine q35 -m 2048 -smp 1 -cpu Haswell \
  -drive if=pflash,format=raw,readonly=on,file=$QEMU/share/qemu/edk2-x86_64-code.fd \
  -drive if=pflash,format=raw,file=build/image/OVMF_VARS.fd \
  -drive format=raw,file=build/image/esp.img \
  -display none -serial stdio
```

A writable copy of the firmware variable store is kept per image so that the
host firmware state is never mutated. `make debug` adds `-s -S` and leaves the
CPU stopped until a GDB client connects.

QEMU defaults to `-smp 1` because `CheaterPlatformExpert` is a UP-only
bring-up driver (`ml_set_max_cpus(1)`); override with `QEMU_SMP=<n>` only
after secondary-CPU startup exists. The default CPU is `Haswell`; override
with `QEMU_CPU`.

## Optical ISO (VirtualBox and QEMU)

`make iso` builds `build/image/cheater-os.iso` (47,075,328 bytes, 22,986 x
2048-byte sectors in the latest verified build) from the staged ESP payload:

```
cheater-os.iso (ISO 9660 primary + Joliet)
├── sector 16       Primary Volume Descriptor
├── sector 17       Boot Record Volume Descriptor ("EL TORITO SPECIFICATION")
├── sector 18       Joliet Supplementary Volume Descriptor
├── sector 30       El Torito boot catalog
│                   ├── validation entry: header 0x01, platform 0xEF (EFI),
│                   │   checksum word, key 0x55 0xAA
│                   └── initial/default entry: bootable 0x88, no emulation,
│                       SectorCount = 57344 (28 MB in 512-byte sectors),
│                       LoadRBA = start of the FAT ESP image
├── ISO 9660 tree   EFI/BOOT/BOOTX64.EFI, EFI/BOOT/kernel,
│                   EFI/BOOT/boot-args.txt, ramdisk.img, README.TXT
└── El Torito ESP   28 MB FAT16 image (build/image/iso-esp.img) holding
                    EFI/BOOT/BOOTX64.EFI, EFI/BOOT/kernel,
                    EFI/BOOT/boot-args.txt and ramdisk.img
```

The embedded ESP image is 28 MB rather than the 128 MB `esp.img` because the
El Torito sector count is a 16-bit count of 512-byte sectors, so an EFI boot
image must be below 32 MiB (65,535 sectors). The payload itself is about
20.5 MB (16 MB kernel + 4.3 MB CheaterFS archive + 130 KB loader), so 28 MB
FAT16 has room for it. `scripts/mkiso.py` writes the ISO descriptors, path
tables, directory records and catalog directly because this host has no
`xorriso`/`mkisofs` and `hdiutil makehybrid` ignores El Torito options. It is
an EFI-only catalog (platform `0xEF` in the validation entry, bootable initial
entry); legacy PC-BIOS boot is not supported.

### VirtualBox

VirtualBox was **not installed on the build host**, so these steps are the
intended setup and have not been executed here. The verified EFI boot path is
QEMU/OVMF below and the VirtualBox EFI firmware uses the same EDK2 El Torito
concept (it scans the catalog for a bootable `0x88` no-emulation entry).

GUI steps:

1. Create a VM with type **Other/Unknown (64-bit)**.
2. System > Motherboard: enable **EFI** (disable Secure Boot if shown); set
   base memory to **2048 MB or more** and CPU count to **1** (the platform
   expert is UP-only; SMP > 1 is not supported yet).
3. Storage: attach `build/image/cheater-os.iso` to the virtual optical drive
   (IDE/SATA optical, not a hard disk). Remove or leave empty any virtual hard
   disk; set System > Motherboard > Boot Order so **Optical** is first.
4. Display: VMSVGA with 2D/3D acceleration off is fine. Cheater OS uses the
   UEFI GOP linear framebuffer; `velocityd` accepts 32-bit XRGB modes up to
   1280x800 (1280x800 is the QEMU-verified mode). VirtualBox's default GOP mode
   has not been observed on this host.
5. Optionally enable Serial Ports > COM1 (port `0x3F8`, 115200 baud) to log
   kernel messages.
6. Start the VM. Click inside the window to capture PS/2 keyboard and mouse.
   Expected serial markers are listed under "Boot arguments" below.

`VBoxManage` equivalent (run from the repository root; adapt the VM name and
VirtualBox version if needed):

```sh
cd /path/to/cheater-os
VBoxManage createvm --name "Cheater OS" --ostype Other_64 --register
VBoxManage modifyvm "Cheater OS" --firmware efi --memory 2048 --cpus 1 \
    --vram 16 --graphicscontroller vmsvga --accelerate3d off \
    --boot1 dvd --boot2 none --boot3 none --boot4 none --nic1 none
VBoxManage storagectl "Cheater OS" --name IDE --add ide --controller PIIX4
VBoxManage storageattach "Cheater OS" --storagectl IDE --port 1 --device 0 \
    --type dvddrive --medium "$PWD/build/image/cheater-os.iso"
VBoxManage startvm "Cheater OS"
# Later, remove the VM and its files:
VBoxManage unregistervm "Cheater OS" --delete
```

The ISO is EFI-only: selecting a legacy BIOS VM will not boot it.

### QEMU/OVMF

`make iso-smoke` (`scripts/iso-smoke.py`) automates the verified test:

```sh
make iso
python3 scripts/iso-smoke.py    # or: make iso-smoke
```

It copies a pristine `edk2-i386-vars.fd` to `/tmp/cheater-iso-vars.fd`, boots
with `-machine q35 -m 2048 -smp 1 -cpu Haswell`, `-cdrom
build/image/cheater-os.iso -boot d`, `-net none`, a file serial log and a QEMU
monitor socket, waits for the Velocity ready marker, then requests a 1280x800
screendump. Result on 2026-12-24 (Lucide icon build): **PASS**, ISO booted to
the PureDarwin-adapted Velocity desktop in **53.7 s** under TCG, all serial
markers present, and `build/logs/iso-smoke-desktop.png` shows the translucent
menu bar, Welcome window, focused Terminal below the icon column, desktop
icons and floating dock over the procedural Sunset wallpaper with the Lucide
tiles and window-control glyphs. (Earlier runs took 34.7 s on 2026-12-23 and
29.7-30.7 s on the pre-PureDarwin desktop.) Manual equivalent:

```sh
cp /usr/local/share/qemu/edk2-i386-vars.fd /tmp/ovmf-iso-vars.fd
qemu-system-x86_64 \
  -machine q35 -m 2048 -smp 1 -cpu Haswell \
  -drive if=pflash,format=raw,readonly=on,file=/usr/local/share/qemu/edk2-x86_64-code.fd \
  -drive if=pflash,format=raw,file=/tmp/ovmf-iso-vars.fd \
  -cdrom build/image/cheater-os.iso -boot d \
  -display none -serial stdio -net none -no-reboot
```

Use a fresh variable store for optical boots: `build/image/OVMF_VARS.fd` may
have been written during earlier ESP-disk runs and carry a boot order that no
longer tries the DVD, in which case OVMF falls through to PXE/network boot.

## Expected milestones

| Milestone | Evidence in `build/logs/qemu-boot26.out` |
|---|---|
| Loader starts | Loader serial banner and kernel size |
| Mach-O accepted | Segment table and entry point in the serial log |
| Kernel entry | XNU early boot messages / panic |
| Platform expert | `CheaterPlatformExpert: max_cpus=1 (UP bring-up)` and I/O Kit registry |
| Root mount | `Added memory device md0/rmd0 ...`, `BSD root: md0, major 1, minor 0` |
| PID 1 | `load_init_program: attempting to load /sbin/launchd`, `cheater-init: PID 1` |
| Shell | `Cheater Shell 0.1.0` banner and `cheater:/$` prompt; `uname`, `ls`, `cat`, `cheaterfetch` produce real output |
| Framebuffer/input | `cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32`, `cheaterinput: /dev/input0 PS/2 ready` |
| Velocity desktop | `velocityd: Velocity desktop ready (1280x800 XRGB, /dev/fb0 + /dev/input0)`; `build/logs/gui-*.png` screenshots; full GUI smoke passes 45 checks across 25 screenshots |
| Optical ISO | `build/image/cheater-os.iso` boots via `-cdrom` to the same serial markers and desktop screendump (`build/logs/iso-smoke-desktop.png`); VirtualBox run unperformed (not installed) |

Each row is true only because the corresponding serial output was captured in
`docs/TEST_RESULTS.md`. The real XNU kernel boots under QEMU/OVMF into the
Cheater shell on a multi-file CheaterFS archive.

## Boot arguments

After root mount, `cheater-init` starts `/usr/bin/velocityd` (which uses
`/dev/fb0` and `/dev/input0`) in the background and then starts the serial
`csh-cheater` shell. The desktop's startup evidence is:

```
cheaterfb: /dev/fb0 1280x800 stride 5120 depth 32 at ...
cheaterinput: /dev/input0 PS/2 ready
cheater-init: PID 1
cheater-init: starting /usr/bin/velocityd (Velocity desktop)
cheater-init: starting /bin/csh-cheater
velocityd: Velocity desktop ready (1280x800 XRGB, /dev/fb0 + /dev/input0)
```

The automated GUI smoke test (`python3 scripts/gui-smoke.py`) boots the same
`build/image/esp.img` with a temporary copy of `OVMF_VARS.fd` in `/tmp` and a
monitor socket (`/tmp/cheater-velocity-mon.sock`) to send PS/2 keyboard/mouse
events and request `screendump` PPM captures. It saves PNGs in
`build/logs/gui-*.png` and serial output to `build/logs/qemu-gui-serial.log`.
No host disk or host EFI variable store is modified.

`\EFI\BOOT\boot-args.txt` supplies `-v debug=0x8 keepsyms=1 serial=3`; when a
ramdisk is found the loader appends `rd=md0` unless an `rd=` argument is
already present. The loader also creates `/chosen/boot-args` and the rest of
the XNU device tree from the EFI environment. Do not copy macOS boot arguments
blindly; XNU 8020 accepts many but not all.

The kernel registers the ramdisk device with the permanent physmap
(`patch 0017`): a UEFI-loaded ramdisk can sit above the low memory covered by
`ml_static_ptovirt()`, so `IOFindBSDRoot()` computes the kernel virtual
address as `ramdParms[0] + physmap_base`.

## Platform kexts

A complete x86_64 XNU system eventually needs:

- an ACPI platform expert (`PDACPIPlatform` / `IOACPIFamily` from PureDarwin);
- interrupt, timer and console support;
- a root device path for the ramdisk or disk.

For the first boot these are replaced by the small built-in
`CheaterPlatformExpert` (patch 0007) and the loader-provided memory-disk
device. PDACPIPlatform and IOACPIFamily are still not integrated because they
cannot be built with the Command Line Tools alone.

## Security notes

- OVMF is used without Secure Boot in the first development image.
- No host disk is passed through.
- Networking is disabled in the base `run` target.
- A writable OVMF variable store is generated inside `build/image/`.
- The serial shell is unauthenticated root; it is a development console.

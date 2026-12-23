# Download and test Cheater OS build artifacts

Open the repository's [Build boot media workflow](https://github.com/DoguparthiAakash/cheater-os/actions/workflows/boot-media.yml)
and select the desired completed run. Use the Artifacts section at the bottom.

| Artifact | Contents |
|---|---|
| velocity-preview-x64 | Standalone GUI ISO, GPT disk IMG, VirtualBox VDI, SHA256SUMS.txt, licenses |
| velocity-qemu-evidence | Serial logs, QEMU logs and screenshots of the tested GUI |
| cheater-xnu-x64-experimental | XNU loader, kernel and mockfs payload packaged into ISO, GPT IMG and VDI; validation report and licenses |
| xnu-compiled-kernel-and-init | Real XNU Mach-O and self-contained mockfs PID 1, only on successful compile |
| xnu-compiled-uefi-loader | Compiled XNU EFI loader, built on Linux |
| xnu-build-logs | Compiler/header-export diagnostics |
| xnu-loader-build-logs | ELF loader compilation diagnostics |
| xnu-qemu-evidence | XNU serial logs and status; pass requires Darwin banner, PID 1 marker and rescue shell prompt |

The **Velocity preview contains no XNU kernel**. The Cheater OS kernel build runs on Intel macOS with Xcode, and Linux compiles the loader independently. The XNU artifact exists only if all required compilation and packaging steps
succeed. The independent preview can build even if XNU fails. The standalone GUI media is published only after its QEMU tests succeed.
Experimental XNU artifacts still do not imply QEMU or physical hardware boot success.
Read the job results and evidence. The source commit and pinned upstream
versions are available in the run and included sources.lock.

## VM (recommended)

Extract the artifact ZIP. Verify checksums from that directory:

```sh
sha256sum -c SHA256SUMS.txt
```

Use an x86-64 QEMU/OVMF VM, 2 GiB RAM, standard VGA, UEFI (not legacy BIOS),
and Secure Boot off. Attach the ISO as a virtual optical drive or IMG as a
virtual disk and boot from it. Do not attach physical disks to the VM.

Alternatively use the provided `scripts/smoke-media.py` from the same
repository revision with the downloaded media and correct mode. The preview
exits back to firmware on Esc. XNU is a bring-up target; do not expect a
graphical XNU session or persistent root filesystem.

## VirtualBox: no bootable medium found

If EFI is enabled but the optical ISO is not detected, use the VDI. It contains
the same GPT disk and EFI System Partition as the IMG. The pipeline verifies
the VDI conversion and checks GUI boot and keyboard response in QEMU; it does
not certify the Oracle VirtualBox hypervisor itself.

1. Extract the latest ZIP. In VirtualBox create a new **Other/Unknown (64-bit)**
   VM with 2 GiB RAM. Skip unattended installation.
2. Use an existing virtual hard disk: `velocity-preview-x64.vdi`. Remove
   any blank hard disk and eject the ISO. Attach the VDI to a SATA controller.
3. Enable EFI, disable Secure Boot if available, set Hard Disk first in the
   boot order. Disable 3D acceleration.
4. Start the VM. If it enters an EFI shell, type `map -r` and look for an
   FS mapping corresponding to the Cheater media. On that filesystem,
   for example `fs0:`, run `\EFI\BOOT\BOOTX64.EFI` manually.
   If there is no filesystem mapping, power off and check disk attachment.
5. If it still fails, capture the VirtualBox error and the VM's `VBox.log`
   (from the VM log viewer). Report VirtualBox version and host architecture.

Do not use a physical disk as a VDI or modify your existing OS disk.

## Physical test (experimental)

Use only a spare x86-64 UEFI test machine and a spare USB drive with no
important data. The GPT IMG is intended for USB writing with an image-writing
utility; the ISO is intended for UEFI optical/virtual optical boot, not
necessarily direct USB flashing. Verify destination device carefully:
writing an IMG overwrites it. Back up important data and avoid connecting
production storage. Secure Boot signing is not implemented and changing
firmware security settings may affect installed operating systems; a VM is
safer. Hardware compatibility, graphics on real devices, and XNU boot
completion are not certified.

## GitHub Releases (token required)

`make release` builds `dist/` from the current `build/` outputs with
versioned filenames: the EFI-only ISO, `.zip` files for the ESP/ISO-ESP/HFS+
raw images, the CheaterFS mockfs archive, the XNU kernel, licences, release
notes, `SHA256SUMS.txt` and `release-manifest.json`. Verify checksums with
`(cd dist && shasum -a 256 -c SHA256SUMS.txt)`.

Publishing uses the GitHub Releases API and needs `GH_TOKEN` (or
`GITHUB_TOKEN`) with `Contents: Read and write`:

```sh
GH_TOKEN=... python3 scripts/github-release.py --push
```

`--dry-run` checks the bundle and prints the upload plan without a token.
The release is not published by this host because no GitHub credentials are
available here (D-028).

## Developer commands

- Linux preview: `make media` (see VELOCITY_PREVIEW.md).
- Intel macOS with Xcode: `make kernel`, `SKIP_IMAGE=1 make rootfs`,
  `make bootloader`, then `SKIP_IMAGE=1 RAMDISK_MODE=mockfs bash scripts/build-image.sh`.
- On Linux package the staged ESP with
  `bash scripts/package-media.sh STAGING OUTPUT cheater-xnu-x64`.

The ISO EFI volume uses a fixed 30 MiB capacity. If the payload grows beyond
that, packaging fails rather than silently omitting files. The mockfs ramdisk
is a Mach-O PID 1 executable with its own embedded rescue shell, not a full persistent HFS+ installation. A kernel boot pass requires the Darwin kernel version banner, a marker emitted by PID 1, and a shell prompt. A failure still leaves experimental media and diagnostic logs when packaging succeeded.

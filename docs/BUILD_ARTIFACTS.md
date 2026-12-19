# Download and test Cheater OS build artifacts

Open the repository's [Build boot media workflow](https://github.com/DoguparthiAakash/cheater-os/actions/workflows/boot-media.yml)
and select the desired completed run. Use the Artifacts section at the bottom.

| Artifact | Contents |
|---|---|
| velocity-preview-x64 | Standalone GUI ISO, GPT disk IMG, SHA256SUMS.txt, licenses |
| velocity-qemu-evidence | Serial logs, QEMU logs and screenshots of the tested GUI |
| cheater-xnu-x64-experimental | XNU loader, kernel and mockfs payload packaged into ISO and GPT IMG; validation report and licenses |
| xnu-build-logs | Compiler/header-export diagnostics |
| xnu-qemu-evidence | Experimental XNU boot observation, not a successful boot certification |

The XNU artifact exists only if all required compilation and packaging steps
succeed. The independent preview can build even if XNU fails. An artifact being
present does **not** by itself mean QEMU or physical hardware testing passed.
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

## Developer commands

- Linux preview: `make media` (see VELOCITY_PREVIEW.md).
- Intel macOS with Xcode: `make kernel`, `SKIP_IMAGE=1 make rootfs`,
  `make bootloader`, then `SKIP_IMAGE=1 RAMDISK_MODE=mockfs bash scripts/build-image.sh`.
- On Linux package the staged ESP with
  `bash scripts/package-media.sh STAGING OUTPUT cheater-xnu-x64`.

The ISO EFI volume uses a fixed 30 MiB capacity. If the payload grows beyond
that, packaging fails rather than silently omitting files. The mockfs ramdisk
is a Mach-O PID 1 executable, not a full persistent HFS+ installation.

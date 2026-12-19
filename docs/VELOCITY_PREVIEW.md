# Velocity — native firmware workspace

Velocity is an original Cheater OS desktop foundation. This preview runs directly
on x86-64 UEFI firmware (GOP), not inside a browser or a host operating system.
It is **not** yet an XNU userspace compositor.

## Controls

- 1–4 select Overview, System, Appearance or Session.
- Tab / arrow keys move between pages; T switches the theme.
- Enter activates the Appearance or Session action; Esc returns to firmware.
- A mouse works on firmware exposing EFI Simple Pointer; otherwise use keys.

The System page reports the actual firmware version, GOP display resolution
and pointer availability. The renderer supports 640×480 through 1920×1200,
clipped drawing, an embedded Inter font, two original color themes and no
external dependencies at runtime. It does not access disks, networking or
persistent settings. It does not load XNU or call ExitBootServices.

## Build / test

On x86-64 Linux install GCC, binutils, Python 3 + Pillow, make, Git, mtools,
gdisk, xorriso, QEMU (including qemu-img) and OVMF. Then:

```sh
make test-velocity
make media
python3 scripts/smoke-media.py --mode velocity --output build/smoke/velocity build/artifacts/velocity/velocity-preview-x64.iso
python3 scripts/smoke-media.py --mode velocity --output build/smoke/velocity build/artifacts/velocity/velocity-preview-x64.img
python3 scripts/smoke-media.py --mode velocity --output build/smoke/velocity build/artifacts/velocity/velocity-preview-x64.vdi
```

The renderer tests independently exercise clipping, state transitions and
multiple resolutions with address/undefined-behavior sanitizers. QEMU tests
check actual screen pixels before and after a keyboard-initiated theme change.
The image is unsigned; use UEFI without Secure Boot in a VM, or test on a
spare system only after reviewing the boot-media instructions.

## Next integration milestone

Reuse the portable renderer with a persistent kernel/userspace framebuffer
device and validated keyboard/pointer input after ExitBootServices. A complete
desktop requires virtual memory-backed surfaces, composition, IPC, process
isolation and tested display drivers. The preview does not implement those
components, macOS application compatibility, or GPU acceleration.

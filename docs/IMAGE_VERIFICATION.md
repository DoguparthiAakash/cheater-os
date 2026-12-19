# Boot image validation

`make verify-image` examines the **staged** EFI assets in `build/image/esp`
without mounting disks, launching QEMU or writing firmware variables. It checks
that the loader is a PE32+ x86_64 EFI application, the kernel is an x86_64
Mach-O executable, boot arguments are nonempty UTF-8 without NUL bytes, and
the ramdisk exists. A SHA-256 digest and size are emitted for each file.

```sh
make image                # requires macOS tooling and built components
make verify-image
python3 scripts/verify-image.py --json > build/image/manifest.json
make test-static          # Python regression tests and shell syntax checks
```

**Limits:** this is a static sanity check, not signature verification or an
attestation of a trusted boot chain. It does not establish kernel startup,
filesystem correctness or working userspace. The development image is **not**
ready for installation on physical hardware. Use QEMU with disposable images.

CI runs portable tests on Linux and deliberately does not claim to build XNU,
which currently depends on macOS SDK/toolchain integration. Existing build and
boot evidence stays in `docs/TEST_RESULTS.md`.

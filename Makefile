# Cheater OS top-level build system.
#
# Targets are intentionally explicit: every target either performs real work
# or fails with a message describing the missing input. Nothing installs
# software or writes outside this repository.

SHELL       := /bin/bash
ROOT        := $(CURDIR)
PYTHON      ?= python3
BUILD       := $(ROOT)/build
LOGS        := $(BUILD)/logs
SDK         := $(BUILD)/sdk-real
XNU         := $(ROOT)/upstream/xnu-8020
XNU_OBJ     := $(XNU)/BUILD/obj/RELEASE_X86_64
KERNEL_OUT  := $(BUILD)/kernel/kernel.release
QEMU        ?= qemu-system-x86_64
JOBS        ?= 4

XNU_MAKE_ENV = CHEATER_SDK_OVERLAY="$(SDK)" RC_DARWIN_KERNEL_VERSION=20.6.0
XNU_MAKE_ARGS = ARCH_CONFIGS=X86_64 KERNEL_CONFIGS=RELEASE \
	SDKROOT="$(SDK)" SDKROOT_RESOLVED="$(SDK)" \
	SDKVERSION="$$(/usr/bin/xcrun --sdk macosx --show-sdk-version)" \
	XCRUN="$(ROOT)/toolchain/bin/xcrun" IIG="$(BUILD)/toolchain/bin/iig" \
	PYTHON="$(PYTHON)" BUILD_LTO=0 BUILD_WERROR=0

.PHONY: all doctor fetch toolchain kernel-headers configure kernel bootloader userspace \
        rootfs drivers graphics desktop image verify-image test-static velocity test-velocity media run debug test clean distclean help

all: doctor kernel

help:
	@echo "Cheater OS build targets"
	@echo "  doctor        inspect host tools and SDKs (read-only)"
	@echo "  fetch         clone pinned upstream sources"
	@echo "  toolchain     prepare SDK shims, iig and libfirehose_kernel"
	@echo "  kernel-headers export XNU headers needed by kernel-side libraries"
	@echo "  configure     apply version-controlled XNU patches"
	@echo "  kernel        build the XNU x86_64 kernel"
	@echo "  bootloader    build the UEFI XNU loader (needs cmake + GNU-EFI)"
	@echo "  userspace     build cheater-init, csh-cheater and utilities"
	@echo "  rootfs        stage the root filesystem and build its image"
	@echo "  image         assemble a complete EFI system image for QEMU"
	@echo "  verify-image validate staged EFI assets"
	@echo "  test-static  run portable regression tests"
	@echo "  velocity     build standalone UEFI graphical preview (Linux x64)"
	@echo "  test-velocity test the desktop renderer on the host"
	@echo "  media        package preview into GPT IMG, VDI and UEFI ISO (Linux)"
	@echo "  run           boot the QEMU/OVMF image (needs QEMU)"
	@echo "  debug         boot QEMU with a GDB stub"
	@echo "  test          run host-side tests"
	@echo "  clean         remove generated objects and images"
	@echo "  distclean     remove generated objects, images and upstream checkouts"

doctor:
	@$(PYTHON) scripts/doctor.py

fetch:
	@$(PYTHON) scripts/fetch.py

$(SDK)/SDKSettings.plist: | fetch
	@echo "==> prepare SDK"
	@SDKROOT_REAL="$$(xcrun --show-sdk-path)" bash scripts/prepare-sdk.sh

$(BUILD)/toolchain/bin/iig: | fetch $(SDK)/SDKSettings.plist
	@echo "==> build iig"
	@bash scripts/build-iig.sh

# libfirehose_kernel is compiled against XNU's generated EXPORT_HDRS tree.
# Generate those headers before building the archive; otherwise a clean
# checkout fails because these include directories do not exist yet.
kernel-headers: fetch $(SDK)/SDKSettings.plist $(BUILD)/toolchain/bin/iig
	@echo "==> apply XNU patches before exporting headers"
	@bash scripts/apply-patches.sh
	@echo "==> export XNU kernel headers"
	@mkdir -p $(LOGS)
	@set -o pipefail; cd $(XNU) && \
		$(XNU_MAKE_ENV) $(MAKE) $(XNU_MAKE_ARGS) exporthdrs \
		2>&1 | tee $(LOGS)/xnu-8020-exporthdrs.log

$(SDK)/usr/local/lib/kernel/libfirehose_kernel.a: kernel-headers
	@echo "==> build libfirehose_kernel"
	@bash scripts/build-libfirehose.sh

toolchain: fetch $(SDK)/SDKSettings.plist $(BUILD)/toolchain/bin/iig $(SDK)/usr/local/lib/kernel/libfirehose_kernel.a
	@echo "Toolchain ready."

configure: toolchain
	@echo "==> apply XNU patches"
	@bash scripts/apply-patches.sh
	@mkdir -p $(BUILD)
	@printf 'XNU_DIR := %s\nSDK := %s\n' "$(XNU)" "$(SDK)" > $(BUILD)/config.mk
	@echo "Configured. Build with: make kernel"

kernel: configure
	@echo "==> build XNU kernel (log: build/logs/xnu-8020-build.log)"
	@mkdir -p $(LOGS) $(BUILD)/kernel
	@set -o pipefail; cd $(XNU) && \
		$(XNU_MAKE_ENV) $(MAKE) $(XNU_MAKE_ARGS) -j$(JOBS) \
		2>&1 | tee $(LOGS)/xnu-8020-build.log
	@cp $(XNU_OBJ)/kernel $(KERNEL_OUT)
	@echo "Kernel: $(KERNEL_OUT)"
	@file $(KERNEL_OUT)

bootloader: fetch
	@bash scripts/build-bootloader.sh

userspace:
	@bash scripts/build-userspace.sh

rootfs: userspace
	@bash scripts/build-rootfs.sh

drivers:
	@bash scripts/build-component.sh drivers

graphics:
	@bash scripts/build-component.sh graphics

desktop:
	@bash scripts/build-component.sh desktop

image: kernel rootfs bootloader
	@bash scripts/build-image.sh

verify-image:
	@$(PYTHON) scripts/verify-image.py

test-static:
	@$(PYTHON) -m unittest discover -s tests -p 'test_*.py' -v
	@find scripts -type f -name '*.sh' -print0 | xargs -0 -r -n1 bash -n

velocity:
	@$(PYTHON) scripts/fetch.py --component gnu_efi
	@bash scripts/build-velocity.sh

test-velocity:
	@bash scripts/test-velocity.sh

media: velocity
	@bash scripts/package-media.sh build/velocity/esp build/artifacts/velocity velocity-preview-x64

run: image
	@bash scripts/run-qemu.sh run

debug: image
	@bash scripts/run-qemu.sh debug

test:
	@bash scripts/test.sh

clean:
	@rm -rf $(BUILD)/kernel $(BUILD)/rootfs $(BUILD)/image $(BUILD)/userspace $(BUILD)/velocity $(BUILD)/artifacts
	@rm -f $(BUILD)/rootfs.img $(BUILD)/mockfs.img
	@rm -f $(LOGS)/*.log
	@echo "Removed generated kernel, rootfs, userspace and image outputs."

distclean: clean
	@rm -rf $(BUILD)/sdk-real $(BUILD)/toolchain
	@echo "Removed generated toolchain outputs."
	@echo "Upstream checkouts under upstream/ were kept; remove them manually if desired."

# Cheater OS top-level build system.
#
# Targets are intentionally explicit: every target either performs real work
# or fails with a message describing the missing input.  Nothing installs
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

XNU_MAKE_ENV = \
	IIG=$(BUILD)/toolchain/bin/iig \
	MIG=/Library/Developer/CommandLineTools/usr/bin/mig \
	MIGCOM=/Library/Developer/CommandLineTools/usr/libexec/migcom \
	PYTHON=$(PYTHON)

.PHONY: all doctor fetch toolchain configure kernel bootloader userspace \
        rootfs drivers graphics desktop apps image iso iso-smoke run debug test clean distclean \
        release release-upload help

all: doctor fetch toolchain configure kernel

help:
	@echo "Cheater OS build targets"
	@echo "  doctor      inspect host tools and SDKs (read-only)"
	@echo "  fetch       clone pinned upstream sources"
	@echo "  toolchain   prepare SDK shims, iig and libfirehose_kernel"
	@echo "  configure   apply version-controlled XNU patches"
	@echo "  kernel      build the XNU x86_64 kernel"
	@echo "  bootloader  build the UEFI XNU loader (needs cmake + GNU-EFI)"
	@echo "  userspace   build cheater-init, csh-cheater and utilities"
	@echo "  drivers     verify the /dev/fb0 and /dev/input0 kernel driver"
	@echo "  graphics    build the cgfx software renderer and bitmap font"
	@echo "  desktop     build the Velocity desktop compositor and CRI assets"
	@echo "  apps        build the Cheater .capp runtime and sample Hello.capp bundle"
	@echo "  rootfs      stage the root filesystem and build its image"
	@echo "  image       assemble an EFI system image for QEMU"
	@echo "  iso         build a bootable UEFI ISO for VirtualBox/QEMU"
	@echo "  iso-smoke   boot the ISO in QEMU/OVMF and screenshot the desktop"
	@echo "  run         boot the QEMU/OVMF image (needs QEMU)"
	@echo "  debug       boot QEMU with a GDB stub"
	@echo "  test        run host-side tests"
	@echo "  release     package the ISO and disk images under dist/ for a GitHub Release"
	@echo "  release-upload  publish dist/ as a GitHub Release (needs GH_TOKEN)"
	@echo "  clean       remove generated objects and images"
	@echo "  distclean   remove generated objects, images and upstream checkouts"

doctor:
	@$(PYTHON) scripts/doctor.py

fetch:
	@$(PYTHON) scripts/fetch.py

$(SDK)/SDKSettings.plist:
	@echo "==> prepare SDK"
	@SDKROOT_REAL="$$(xcrun --show-sdk-path)" bash scripts/prepare-sdk.sh

$(BUILD)/toolchain/bin/iig: | $(SDK)/SDKSettings.plist
	@echo "==> build iig"
	@bash scripts/build-iig.sh

$(SDK)/usr/local/lib/kernel/libfirehose_kernel.a: | $(SDK)/SDKSettings.plist
	@echo "==> build libfirehose_kernel"
	@bash scripts/build-libfirehose.sh

toolchain: $(SDK)/SDKSettings.plist $(BUILD)/toolchain/bin/iig $(SDK)/usr/local/lib/kernel/libfirehose_kernel.a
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
		$(XNU_MAKE_ENV) RC_DARWIN_KERNEL_VERSION=20.6.0 \
		make ARCH_CONFIGS=X86_64 KERNEL_CONFIGS=RELEASE \
		SDKROOT=$(SDK) BUILD_LTO=0 BUILD_WERROR=0 -j$(JOBS) \
		2>&1 | tee $(LOGS)/xnu-8020-build.log
	@cp $(XNU_OBJ)/kernel $(KERNEL_OUT)
	@echo "Kernel: $(KERNEL_OUT)"
	@file $(KERNEL_OUT)

bootloader:
	@bash scripts/build-bootloader.sh

userspace:
	@bash scripts/build-userspace.sh

apps: userspace desktop
	@bash scripts/build-apps.sh

rootfs: apps desktop
	@bash scripts/build-rootfs.sh

drivers:
	@bash scripts/build-component.sh drivers

graphics:
	@bash scripts/build-component.sh graphics

desktop:
	@bash scripts/build-component.sh desktop

image: rootfs bootloader
	@bash scripts/build-image.sh

iso: image
	@bash scripts/build-iso.sh

iso-smoke: iso
	@$(PYTHON) scripts/iso-smoke.py

run: image
	@bash scripts/run-qemu.sh run

debug: image
	@bash scripts/run-qemu.sh debug

test:
	@bash scripts/test.sh

release: iso
	@$(PYTHON) scripts/package-release.py --root $(ROOT) --force

release-upload:
	@$(PYTHON) scripts/github-release.py --root $(ROOT)

clean:
	@rm -rf $(BUILD)/kernel $(BUILD)/rootfs $(BUILD)/image $(BUILD)/userspace
	@rm -rf $(BUILD)/graphics $(BUILD)/assets $(BUILD)/preview $(BUILD)/apps $(BUILD)/tools
	@rm -f $(LOGS)/*.log
	@echo "Removed generated kernel, rootfs, userspace, graphics and image outputs."

distclean: clean
	@rm -rf $(BUILD)/sdk-real $(BUILD)/toolchain
	@echo "Removed generated toolchain outputs."
	@echo "Upstream checkouts under upstream/ were kept; remove them manually if desired."

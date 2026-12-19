#!/bin/bash
# Build GNU-EFI and the PureDarwin xnu-loader UEFI application.
#
# The host has no native EFI toolchain, so GNU-EFI is compiled as ELF with
# clang targeting x86_64-unknown-elf, linked with ld.lld and converted to a
# PE/COFF EFI application.  Everything is installed under build/toolchain;
# no host SDK or system prefix is modified.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
UPSTREAM="$ROOT/upstream"
GNUEFI_SRC="$UPSTREAM/gnu-efi"
LOADER_SRC="$UPSTREAM/xnu-loader"
TOOLCHAIN="$ROOT/build/toolchain"
GNUEFI_DIR="$TOOLCHAIN/gnu-efi"
GNUEFI_OBJ="$TOOLCHAIN/gnu-efi-obj"
OUT="$ROOT/build/bootloader"
LOGS="$ROOT/build/logs"
BUILD_DIR="$OUT/cmake"

mkdir -p "$TOOLCHAIN/bin" "$GNUEFI_DIR/lib" "$GNUEFI_OBJ" "$OUT" "$LOGS" "$BUILD_DIR"

die() {
    echo "error: $*" >&2
    exit 1
}

find_tool() {
    local name="$1"
    shift
    if command -v "$name" >/dev/null 2>&1; then
        command -v "$name"
        return 0
    fi
    for candidate in "$@"; do
        if [ -x "$candidate" ]; then
            echo "$candidate"
            return 0
        fi
    done
    return 1
}

if [ ! -d "$GNUEFI_SRC" ]; then
    die "GNU-EFI is missing; run 'make fetch' first"
fi
if [ ! -d "$LOADER_SRC" ]; then
    die "xnu-loader is missing; run 'make fetch' first"
fi

CMAKE="$(find_tool cmake /usr/local/opt/cmake/bin/cmake /opt/homebrew/opt/cmake/bin/cmake)" \
    || die "cmake not found (install it, e.g. 'brew install cmake')"

LLVM_PREFIX=""
for p in /usr/local/opt/llvm /opt/homebrew/opt/llvm; do
    if [ -x "$p/bin/clang" ]; then
        LLVM_PREFIX="$p"
        break
    fi
done

if [ -z "$LLVM_PREFIX" ]; then
    CLANG="$(find_tool clang)" || die "clang not found"
else
    CLANG="$LLVM_PREFIX/bin/clang"
fi

# GNU binutils provides an objcopy that understands efi-app-x86_64.  The
# Homebrew build targets Mach-O and auto-detects ELF input poorly, so the
# wrapper below fixes the input format explicitly.  LLVM's llvm-objcopy does
# not implement the efi-app output target at all.
GNU_OBJCOPY="$(find_tool objcopy /usr/local/opt/binutils/bin/objcopy /opt/homebrew/opt/binutils/bin/objcopy)" \
    || die "GNU objcopy not found (install binutils, e.g. 'brew install binutils')"

LD_LLD="$(find_tool ld.lld /usr/local/opt/lld/bin/ld.lld /usr/local/opt/llvm/bin/ld.lld \
    /opt/homebrew/opt/lld/bin/ld.lld /opt/homebrew/opt/llvm/bin/ld.lld)" \
    || die "ld.lld not found (install lld, e.g. 'brew install lld')"

LLVM_AR="$(find_tool llvm-ar ${LLVM_PREFIX:+"$LLVM_PREFIX/bin/llvm-ar"} \
    /usr/local/opt/llvm/bin/llvm-ar /opt/homebrew/opt/llvm/bin/llvm-ar)" \
    || die "llvm-ar not found"
LLVM_RANLIB="$(find_tool llvm-ranlib ${LLVM_PREFIX:+"$LLVM_PREFIX/bin/llvm-ranlib"} \
    /usr/local/opt/llvm/bin/llvm-ranlib /opt/homebrew/opt/llvm/bin/llvm-ranlib)" \
    || die "llvm-ranlib not found"

for tool in "$CLANG" "$LD_LLD" "$GNU_OBJCOPY" "$LLVM_AR" "$LLVM_RANLIB"; do
    [ -x "$tool" ] || die "required tool is not executable: $tool"
done

# Verify the objcopy really can emit EFI applications.  A build error later is
# much harder to diagnose than this explicit check.
OBJCOPY_INFO="$("$GNU_OBJCOPY" --info 2>&1 || true)"
case "$OBJCOPY_INFO" in
    *pe-x86-64*) ;;
    *) die "objcopy does not list PE x86-64 support: $GNU_OBJCOPY" ;;
esac

# A compiler wrapper is needed because CMake treats CMAKE_C_COMPILER as a
# single path, not a command line with a target triple in it.
LIBGCC_STUB="$TOOLCHAIN/libgcc.a"
"$LLVM_AR" rcs "$LIBGCC_STUB"
CLANG_ELF="$TOOLCHAIN/bin/x86_64-elf-clang"
cat > "$CLANG_ELF" <<EOF
#!/bin/bash
# llvm 23 removed -maccumulate-outgoing-args (the behaviour is now the
# default), while xnu-loader still passes it for older compilers.  Filter it
# so the same sources build with both Apple clang 17 and current LLVM.
for a in "\$@"; do
    if [ "\$a" = "-print-libgcc-file-name" ]; then
        echo "$LIBGCC_STUB"
        exit 0
    fi
done
args=()
for a in "\$@"; do
    [ "\$a" = "-maccumulate-outgoing-args" ] || args+=("\$a")
done
exec "$CLANG" --target=x86_64-unknown-elf "\${args[@]}"
EOF
chmod +x "$CLANG_ELF"

# lld does not implement GNU ld's -no-warn-rwx-segments spelling.
# The GNU-EFI script deliberately separates .dynamic from ELF RELRO sections.
# This ELF is an intermediate only; firmware loads a converted PE/COFF image,
# not an ELF program with a PT_GNU_RELRO dynamic-loader segment.
LD_ELF="$TOOLCHAIN/bin/ld-elf"
cat > "$LD_ELF" <<EOF
#!/bin/bash
args=()
for a in "\$@"; do
    case "\$a" in
        --no-warn-rwx-segments) ;;
        *) args+=("\$a") ;;
    esac
done
exec "$LD_LLD" -z norelro "\${args[@]}"
EOF
chmod +x "$LD_ELF"

# xnu-loader's CMake asks objcopy for --target=efi-app-x86_64.  GNU objcopy
# interprets --target as both input and output format, and efi-app-x86_64 is
# not an input format.  Rewrite it to an explicit ELF input / EFI output pair.
OBJCOPY_EFI="$TOOLCHAIN/bin/objcopy-efi"
cat > "$OBJCOPY_EFI" <<EOF
#!/bin/bash
args=()
for a in "\$@"; do
    if [ "\$a" = "--target=efi-app-x86_64" ]; then
        args+=("-O" "efi-app-x86_64")
    else
        args+=("\$a")
    fi
done
exec "$GNU_OBJCOPY" -I elf64-x86-64 "\${args[@]}"
EOF
chmod +x "$OBJCOPY_EFI"

echo "==> build GNU-EFI for x86_64 EFI"
if [ ! -f "$GNUEFI_DIR/lib/libefi.a" ] || [ ! -f "$GNUEFI_DIR/lib/libgnuefi.a" ] \
   || [ ! -f "$GNUEFI_DIR/lib/crt0-efi-x86_64.o" ]; then
    make -C "$GNUEFI_SRC" ARCH=x86_64 OBJDIR="$GNUEFI_OBJ" \
        CC="$CLANG_ELF" AS="$CLANG_ELF" LD="$LD_LLD" \
        AR="$LLVM_AR" RANLIB="$LLVM_RANLIB" OBJCOPY="$OBJCOPY_EFI" \
        HOSTCC=clang NO_GLIBC=1 \
        CFLAGS="-fshort-wchar -fno-stack-protector" \
        lib gnuefi > "$LOGS/gnu-efi-build.log" 2>&1 \
        || { tail -40 "$LOGS/gnu-efi-build.log" >&2; die "GNU-EFI build failed (log: build/logs/gnu-efi-build.log)"; }

    # Mirror the layout xnu-loader's CMakeLists expects:
    #   include/efi/*.h, include/efi/x86_64/*.h, lib/{crt0,libgnuefi,libefi,lds}
    mkdir -p "$GNUEFI_DIR/include/efi/protocol" "$GNUEFI_DIR/include/efi/x86_64" \
             "$GNUEFI_DIR/include/efi/legacy" "$GNUEFI_DIR/include/protocol"
    cp "$GNUEFI_SRC"/inc/*.h "$GNUEFI_DIR/include/efi/"
    cp "$GNUEFI_SRC"/inc/protocol/*.h "$GNUEFI_DIR/include/efi/protocol/"
    cp "$GNUEFI_SRC"/inc/x86_64/*.h "$GNUEFI_DIR/include/efi/x86_64/"
    cp "$GNUEFI_SRC"/inc/legacy/*.h "$GNUEFI_DIR/include/efi/legacy/" 2>/dev/null || true
    cp "$GNUEFI_SRC"/inc/protocol/*.h "$GNUEFI_DIR/include/protocol/"
    cp "$GNUEFI_OBJ/lib/libefi.a" "$GNUEFI_DIR/lib/"
    cp "$GNUEFI_OBJ/gnuefi/libgnuefi.a" "$GNUEFI_DIR/lib/"
    cp "$GNUEFI_OBJ/gnuefi/crt0-efi-x86_64.o" "$GNUEFI_DIR/lib/"
    cp "$GNUEFI_SRC/gnuefi/elf_x86_64_efi.lds" "$GNUEFI_DIR/lib/"
    echo "GNU-EFI installed under $GNUEFI_DIR"
else
    echo "GNU-EFI already built"
fi

# Apply Cheater OS loader patches (kept in boot/patches) idempotently.
if [ -d "$ROOT/boot/patches" ]; then
    shopt -s nullglob
    for p in "$ROOT"/boot/patches/*.patch; do
        name="$(basename "$p")"
        if git -C "$LOADER_SRC" apply --reverse --check "$p" >/dev/null 2>&1; then
            echo "loader patch [ok]   $name (already applied)"
        elif git -C "$LOADER_SRC" apply --check "$p" >/dev/null 2>&1; then
            git -C "$LOADER_SRC" apply "$p"
            echo "loader patch [apply] $name"
        else
            die "$name does not apply cleanly to xnu-loader"
        fi
    done
    shopt -u nullglob
fi

echo "==> configure xnu-loader"
# A bare-metal clang has no libgcc; the loader does not use 128-bit division,
# so an empty archive satisfies CMake's -print-libgcc-file-name probe.
[ -f "$BUILD_DIR/libgcc.a" ] || "$LLVM_AR" rcs "$BUILD_DIR/libgcc.a"

cmake --fresh -S "$LOADER_SRC" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="$CLANG_ELF" \
    -DCMAKE_ASM_COMPILER="$CLANG_ELF" \
    -DCMAKE_C_FLAGS="-isystem $ROOT/toolchain/freestanding" \
    -DCMAKE_ASM_FLAGS="-isystem $ROOT/toolchain/freestanding" \
    -DCMAKE_LINKER="$LD_ELF" \
    -DCMAKE_OBJCOPY="$OBJCOPY_EFI" \
    -DCMAKE_AR="$LLVM_AR" \
    -DCMAKE_RANLIB="$LLVM_RANLIB" \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
    -DGNU_EFI_DIR="$GNUEFI_DIR" \
    -DARCH=x86_64 > "$LOGS/xnu-loader-cmake.log" 2>&1 \
    || { tail -40 "$LOGS/xnu-loader-cmake.log" >&2; die "xnu-loader configure failed (log: build/logs/xnu-loader-cmake.log)"; }

echo "==> build xnu-loader"
cmake --build "$BUILD_DIR" --target xnu-loader -j "${JOBS:-4}" \
    > "$LOGS/xnu-loader-build.log" 2>&1 \
    || { tail -60 "$LOGS/xnu-loader-build.log" >&2; die "xnu-loader build failed (log: build/logs/xnu-loader-build.log)"; }

if [ ! -f "$BUILD_DIR/xnu-loader.efi" ]; then
    die "build finished but xnu-loader.efi is missing"
fi

cp "$BUILD_DIR/xnu-loader.efi" "$OUT/BOOTX64.EFI"
echo "Bootloader: $OUT/BOOTX64.EFI"
file "$OUT/BOOTX64.EFI"

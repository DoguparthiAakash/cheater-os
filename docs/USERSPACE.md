# Userspace

## Philosophy

The first Cheater userspace is small and freestanding. It does not link
libSystem, dyld or Apple frameworks. Every program is a static Mach-O x86_64
executable that talks to XNU through the BSD syscall instruction. This makes
the ABI visible and the boot surface auditable.

The trade-off is that there is no libc yet. `libcheater` provides the minimal
types, syscall wrappers and string helpers the first programs need. A real libc
integration is a later milestone.

## Components

### `libraries/libcheater`

| File | Purpose |
|---|---|
| `include/cheater/types.h` | Fixed-width base types |
| `include/cheater/syscall.h` | XNU syscall numbers, wrappers, constants |
| `include/cheater/string.h` | inline `strlen`, `strcmp`, `itoa`, etc. |
| `include/cheater/fb.h` | `/dev/fb0` info/ioctl ABI (patch 0019) |
| `include/cheater/input.h` | `/dev/input0` 16-byte event ABI (patch 0019) |
| `runtime.c` | freestanding `memset`, `memcpy`, `memmove`, `memcmp`, `bzero`, `strlen` needed by compiled C |
| `crt0.S` | `_start`, stack argument unpacking, exit |

Syscall numbers come from the generated `bsd/sys/syscall.h` of
`xnu-8020.140.41`. Darwin puts the BSD syscall class in the high bits
(`0x2000000`), which the wrappers add. The carry flag is inspected and converted
to a negative errno.

**Second return value in `rdx`.** XNU's `unix_syscall64` in
`bsd/dev/i386/systemcalls.c` writes `regs->rdx` on every syscall return
(normally 0; `fork` uses it for the child flag). The inline assembly in
`cheater_syscall6` must therefore move the third argument into `rdx` *inside*
the assembly sequence (`movq %5, %%rdx; syscall; setc ...`) and list `rdx` as a
clobber, not pin a live C value in `rdx` across the `syscall`. During desktop
bring-up the old wrapper kept `s` in `rdx`; an earlier `ioctl` zeroed it and
the following dereference crashed PID 2 (`EXC_CORPSE_NOTIFY`). The corrected
wrapper makes `read`, `write`, `ioctl` and the framebuffer/input path stable
across repeated boots. `cheater_fork()` still needs its special conversion of
the `rdx=1` child flag described below.

`cheater_fork()` needs one extra detail: XNU's raw `fork` syscall returns the
child PID in `rax` to both processes and sets `rdx=1` in the child (see
`thread_set_child()` in XNU), while the parent sees `rdx=0`. The wrapper issues
`syscall` with `rdx` as an in/out register, checks the carry flag, and returns
`0` in the child, the child PID in the parent, or a negative errno. Without
this conversion the child takes the parent path.

### `cheater-init` (PID 1)

- opens `/dev/console` and wires it to fds 0, 1 and 2;
- prints the boot banner;
- forks `/bin/csh-cheater`;
- waits and restarts the shell if it exits;
- falls back to executing the shell directly if `fork` is unavailable.

XNU's `bsd_init` looks for `/sbin/launchd`. The rootfs makes that a symlink to
`cheater-init`. This is not a launchd implementation; it is the PID 1 behavior
Cheater OS needs now.

### `csh-cheater` (Cheater Shell)

Built-ins:

- `help`, `echo`, `pwd`, `cd`, `ls`, `cat`;
- `uname`, `cheaterfetch`, `clear`;
- `reboot`, `poweroff`, `exit`.

Other commands are looked up in `/bin` then `/usr/bin`, forked and executed
with the inherited environment. Before that, `NAME.capp` or `NAME` is tried as
a Cheater application bundle: an explicit `.capp` path is resolved against the
shell's cwd, and a bare name is looked up as `/Applications/NAME.capp`. The
shell reads `Info.capp`, validates `CAPPMAGIC=1` and the
`Contents/MacOS/...` executable path, then forks/execs that static Mach-O
binary (see `docs/CAPP.md`). The shell uses only raw syscalls. It relies on
the tty line discipline for input echo (the shell does not echo typed
characters a second time) and keeps a small line buffer with backspace and
Ctrl-C handling.

`ls` uses `getdirentries64` and the Darwin `dirent` layout. `cat` streams with
`read`/`write`. `cd` normalizes `.` and `..` without libc.

### `cheaterfetch`

Prints the Cheater mark, kernel identity, architecture, boot method, executable
format, PID, UID/GID and the contents of `/etc/cheater-release`.

### `capp` and `Hello.capp`

`/usr/bin/capp` is a static Mach-O utility (`userspace/capp/capp.c`) with
`list`, `info`, `check` and `run` subcommands for `.capp` bundles. It checks
the manifest and parses Mach-O load commands in the guest, rejecting dynamic
load commands. `/Applications/Hello.capp` is the sample bundle built by
`make apps` from `userspace/apps/hello.c` with `scripts/mkcapp.py`; its icon
is a copy of the bundled CRI1 terminal icon. The current `.capp` generation
covers freestanding console/static programs; there is no window-server client
protocol, network app store or Apple `.app`/`.dmg` support (`docs/CAPP.md`).

### `velocityd` (Velocity desktop)

A static Mach-O compositor built from `desktop/velocity/` with cgfx (graphics
renderer), the generated OFL Inter UI atlas (16/32 px, default UI text) and the
8x16 bitmap font for terminal/mono text. Its interface adapts PureDarwin's desktop
layout (menu bar, floating dock, right-aligned desktop icons, Finder-style
Files, Settings home/pane cards) inside one process; see `docs/DESKTOP.md`
and `docs/DECISIONS.md` D-024 to D-027. `cheater-init` launches it before the
serial shell. It opens `/dev/fb0` (requiring 32-bit XRGB, 1280x800 on QEMU)
and `/dev/input0`, loads 20 CRI1 images (three Cheater logos, 14 rasterised
Lucide UI icons and three Lucide window-control glyphs) from
`/usr/share/velocity/`, and runs a
poll loop: drain all PS/2 input events, update state, repaint the full frame
into a static 4 MB buffer and write it to `/dev/fb0`. Wallpapers are four
procedural PureDarwin gradient presets cached in memory, not files. Its apps
(Welcome, Terminal, Files, Settings, About) are in-process modules, not
separate executables. It paints and presents the first frame **before**
logging exactly one startup line:

```
velocityd: Velocity desktop ready (1280x800 XRGB, /dev/fb0 + /dev/input0)
```

See `docs/DESKTOP.md` for layout, input mapping and behavior.

## Filesystem layout

```
/
├── Applications/Hello.capp/
│   ├── Info.capp
│   └── Contents/MacOS/hello
│       Contents/Resources/icon-terminal-64.cri
├── bin/csh-cheater
├── sbin/cheater-init
├── sbin/launchd -> cheater-init
├── usr/bin/capp
├── usr/bin/cheaterfetch
├── usr/bin/velocityd
├── usr/share/velocity/
│   ├── logo.cri, logo-220.cri, logo-86.cri
│   ├── icon-files-48.cri, icon-terminal-48.cri, icon-settings-48.cri
│   ├── icon-terminal-64.cri, icon-folder-64.cri, icon-volume-64.cri
│   ├── icon-menu-search-16.cri, icon-menu-volume-16.cri, icon-menu-wifi-16.cri
│   ├── icon-folder-16.cri, icon-volume-16.cri
│   └── icon-pref-display-30.cri, icon-pref-locale-30.cri,
│       icon-pref-software-30.cri
├── etc/cheater-release
├── etc/motd
├── etc/fstab
├── etc/rc
├── dev/
├── tmp/
├── var/
├── root/
└── proc/
```

The root ESP boots a read-only CheaterFS archive built from this staged tree
(`build/mockfs.img`), not the HFS+ image yet. `scripts/mkcheaterfs.py` skips
the top-level `dev` directory when packing; XNU creates `/dev` as the devfs
mountpoint during `bsd_init`, and devfs is mounted over it. Symlinks are
dereferenced by the packer, so `/sbin/launchd` becomes a regular-file copy of
`cheater-init` in the archive. Inside the running system `/dev/console` works,
and `cheater-init` also falls back to fd 1 if it cannot be opened.

## Building

```sh
make userspace
```

Outputs:

- `build/userspace/bin/cheater-init`
- `build/userspace/bin/csh-cheater`
- `build/userspace/bin/cheaterfetch`

The desktop is built separately with `make graphics` and `make desktop`:

- `build/graphics/cgfx.o`, `build/graphics/iso_font.o`
- `build/userspace/bin/velocityd` (static Mach-O x86_64, ~96 KB)
- `build/assets/*.cri` (20 files: `logo`, `logo-220`, `logo-86`, 14 Lucide
  UI icons and 3 Lucide window-control glyphs; no `wallpaper.cri`)

`make rootfs` stages these into `build/rootfs/` and packs the CheaterFS archive.

The build uses:

```sh
clang -target x86_64-apple-macos11 -nostdlib -ffreestanding ...
ld -arch x86_64 -platform_version macos 11.0 11.0 -static -e _start ...
```

## Host smoke tests

The shell and fetch tool are ABI-compatible enough to run on the host, which is
useful for testing without booting the VM:

```sh
printf 'help\necho hi\nuname\nexit\n' | build/userspace/bin/csh-cheater
build/userspace/bin/cheaterfetch
```

The results are recorded in `docs/TEST_RESULTS.md`. Host smoke tests validate
the syscall wrappers and shell logic only; the kernel/userspace test is the
QEMU boot log `build/logs/qemu-boot26.out`, where the same shell runs under
the real Cheater XNU kernel with a CheaterFS archive root and executes `uname`,
`ls /`, `ls /bin`, `ls /usr/bin`, `cat /etc/cheater-release`, `cat /etc/motd`,
`cheaterfetch`, `echo`, `pwd`, `help` and `exit` with correct output.

The graphical userspace test is `python3 scripts/gui-smoke.py`: it boots the
same ESP image, checks `velocityd`'s startup line, types into the terminal,
moves/clicks the PS/2 mouse through the QEMU monitor and validates the
resulting framebuffer screenshots (`build/logs/gui-*.png`). The current
PureDarwin-adapted layout is checked by 25 screenshots and 45 pixel/region
checks; details and the latest result are in `docs/TEST_RESULTS.md`.

The optical-medium variant is `make iso-smoke` (`scripts/iso-smoke.py`): it
boots `build/image/cheater-os.iso` as QEMU's `-cdrom` with a pristine OVMF
variable store, waits for the same `velocityd` startup marker and saves the
desktop framebuffer to `build/logs/iso-smoke-desktop.png`. It passed on
2026-12-20 (29.7-30.7 s under TCG); VirtualBox itself was not installed on the
build host.

## Next userspace milestones

1. A minimal libc layer with `malloc`, `printf`, environment and errno.
2. A real init/service manager (launchd-compatible subset or independent).
3. CheaterKit SDK with headers, linker scripts and a `cc` wrapper.
4. Dyld or a static-only policy decision; the first releases remain static.
5. Core utilities (`ls`, `cat`, `cp`, `mv`, `sh`) as separate binaries.
6. Velocity client protocol/shared surfaces and separate app processes.

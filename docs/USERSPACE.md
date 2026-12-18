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
| `include/cheater/string.h` | `strlen`, `strcmp`, `memcpy`, `itoa`, etc. |
| `crt0.S` | `_start`, stack argument unpacking, exit |

Syscall numbers come from the generated `bsd/sys/syscall.h` of
`xnu-8020.140.41`. Darwin puts the BSD syscall class in the high bits
(`0x2000000`), which the wrappers add. The carry flag is inspected and converted
to a negative errno.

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
with the inherited environment. The shell uses only raw syscalls. It relies on
the tty line discipline for input echo (the shell does not echo typed
characters a second time) and keeps a small line buffer with backspace and
Ctrl-C handling.

`ls` uses `getdirentries64` and the Darwin `dirent` layout. `cat` streams with
`read`/`write`. `cd` normalizes `.` and `..` without libc.

### `cheaterfetch`

Prints the Cheater mark, kernel identity, architecture, boot method, executable
format, PID, UID/GID and the contents of `/etc/cheater-release`.

## Filesystem layout

```
/
├── bin/csh-cheater
├── sbin/cheater-init
├── sbin/launchd -> cheater-init
├── usr/bin/cheaterfetch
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

## Next userspace milestones

1. A minimal libc layer with `malloc`, `printf`, environment and errno.
2. A real init/service manager (launchd-compatible subset or independent).
3. CheaterKit SDK with headers, linker scripts and a `cc` wrapper.
4. Dyld or a static-only policy decision; the first releases remain static.
5. Core utilities (`ls`, `cat`, `cp`, `mv`, `sh`) as separate binaries.
6. Terminal and graphics clients for Velocity.

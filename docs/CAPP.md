# Cheater Application Bundles (`.capp`)

## What a `.capp` is

`capp` is Cheater OS's own application bundle format. It is a directory with a
plain-text manifest, a freestanding static x86_64 Mach-O executable and an
optional CRI1 icon:

```
Hello.capp/
  Info.capp
  Contents/
    MacOS/
      hello
    Resources/
      icon-terminal-64.cri
```

It is **not** Apple's `.app` bundle format, does not use Apple frameworks and
cannot contain Apple applications, `.dmg` images or dynamically linked macOS
programs. Cheater OS has no dyld, libSystem, AppKit or CoreFoundation, so a
`.capp` executable must be linked statically against `libcheater` (or otherwise
be completely freestanding).

## Manifest: `Info.capp`

`Info.capp` is UTF-8 text of at most 4096 bytes with `key=value` lines, blank
lines and `#` comments. The first non-comment line must be:

```
CAPPMAGIC=1
```

| Key | Required | Description |
|---|---|---|
| `name` | yes | Display name, 1–64 characters (`A-Z a-z 0-9 space . _ + -`) |
| `identifier` | yes | Reverse-DNS identifier such as `os.cheater.hello` |
| `version` | yes | Version string, e.g. `1.0.0` |
| `executable` | yes | Must be `Contents/MacOS/<name>` |
| `icon` | no | Must be `Contents/Resources/<name>.cri` (CRI1 image) |
| `description` | no | Up to 200 printable ASCII characters |

Unknown keys, duplicate keys, missing required keys and unsafe path
components (`..`, absolute paths, symlinks) are rejected.

## Executable rules

`scripts/mkcapp.py` and the in-OS `capp` utility both parse the Mach-O header
and load commands. A bundle executable must be:

- 64-bit little-endian Mach-O (`MH_MAGIC_64`),
- CPU type x86_64 (`CPU_TYPE_X86_64`),
- file type `MH_EXECUTE`,
- with an `LC_UNIXTHREAD` or `LC_MAIN` entry point,
- with **no** dynamic-loading commands (`LC_LOAD_DYLIB`, `LC_LOAD_DYLINKER`,
  `LC_LOAD_WEAK_DYLIB`, `LC_REEXPORT_DYLIB`, `LC_LAZY_LOAD_DYLIB`,
  `LC_LOAD_UPWARD_DYLIB`, `LC_DYLD_INFO*`, chained-fixups or exports-trie
  commands).

This makes the format safe for the current single-process, no-dyld system:
anything that needs a dynamic loader is rejected instead of failing
mysteriously at launch time.

## Packing and checking (build host)

```sh
python3 scripts/mkcapp.py pack \
    --exec build/userspace/bin/hello \
    --name Hello --identifier os.cheater.hello --version 1.0.0 \
    --out build/apps/Hello.capp \
    --icon build/assets/icon-terminal-64.cri \
    --description "Cheater OS sample application bundle"

python3 scripts/mkcapp.py check build/apps/Hello.capp
python3 scripts/mkcapp.py info  build/apps/Hello.capp
```

`make apps` builds the static `capp` utility, the sample `hello` executable and
`build/apps/Hello.capp`. `make image`/`make iso` stage the bundle under
`/Applications/Hello.capp` and install `/usr/bin/capp`.

## Using bundles in Cheater OS

Inside the shell (`csh-cheater`):

```sh
Hello.capp                         # explicit bundle in the current directory
/Applications/Hello.capp one two   # absolute bundle + arguments
Hello                              # /Applications/Hello.capp if present
capp list                          # list bundles in /Applications
capp info /Applications/Hello.capp
capp check /Applications/Hello.capp
capp run /Applications/Hello.capp one two
```

The shell reads the bundle's `Info.capp`, resolves `Contents/MacOS/...` and
forks/execs that static binary. `capp run` performs the same checks and
replaces itself with the app via `execve`.

## Security model and current limits

- The root filesystem is currently a read-only CheaterFS archive; there is no
  installer, network stack or application store, so apps are added at image
  build time (`build/apps/` -> `/Applications/`). Nothing in the repository
  downloads software.
- Bundles are validated for static x86_64 Mach-O executables; they are not
  signed and there is no sandbox, entitlements or privilege separation yet.
- The desktop compositor owns `/dev/fb0` and `/dev/input0`. The sample
  `Hello.capp` and `capp run` are console applications; there is no window
  client protocol yet for third-party GUI windows, so future GUI apps will
  need a compositor surface protocol before they can share the screen with
  Velocity.
- Apple `.app`, `.dmg`, HFS+/APFS images and official Apple applications are
  not supported, cannot run (no dyld/AppKit/HFS+) and are not redistributed
  for licensing reasons. See `docs/KNOWN_ISSUES.md` and D-029/D-030 in
  `docs/DECISIONS.md`.

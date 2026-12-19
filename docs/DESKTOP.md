# Velocity Desktop

Velocity is the Cheater OS desktop environment. It is an independent
compositor and shell, not a macOS theme and not a web application.

## Current state

Velocity 0.1 is implemented and runs inside XNU on the QEMU/OVMF target.
`scripts/gui-smoke.py` boots the real `build/image/esp.img`, drives the emulated
PS/2 keyboard and mouse through the QEMU monitor, reads back the framebuffer,
and verifies the desktop end to end. The last run passed all 21 checks and
saved 21 screenshots under `build/logs/gui-*.png`; the serial log is
`build/logs/qemu-gui-serial.log`.

It is still a first-generation desktop:

- `desktop/velocity/` builds one static Mach-O x86_64 binary,
  `build/userspace/bin/velocityd` (about 79 KB), and installs it in the root
  archive as `/usr/bin/velocityd`.
- All applications are modules inside that one process (`main.c`, `window.c`,
  `terminal.c`, `apps.c`, `render.c`, `format.c`). There is no client protocol,
  shared-memory surface or separate application processes yet.
- The compositor repaints the whole frame with Cheater Graphics whenever its
  state is dirty. There are no damage rectangles, animations or double buffer
  yet; see `docs/GRAPHICS.md` for the measured frame cost.
- `cheater-init` forks and execs `velocityd` in the background before starting
  the serial `csh-cheater` shell. The shell remains usable on `/dev/console`
  as a fallback while the desktop owns `/dev/fb0` and `/dev/input0`.

## Components

| File | Responsibility |
|---|---|
| `desktop/velocity/velocity.h` | state, window model, shared hit-test geometry, prototypes |
| `desktop/velocity/main.c` | framebuffer/input open, CRI asset load, PS/2 key mapping, event loop |
| `desktop/velocity/window.c` | focus/z-order, open/minimize/close/maximize, drag, mouse dispatch |
| `desktop/velocity/render.c` | top bar, desktop icons, dock, window chrome, cursor, app drawing |
| `desktop/velocity/terminal.c` | built-in terminal emulator and its command set |
| `desktop/velocity/apps.c` | read-only Files browser over CheaterFS |
| `desktop/velocity/format.c` | time/date formatting without libc |
| `graphics/renderer/cgfx.{c,h}` | independent software 2D renderer |
| `graphics/fonts/iso_font.{c,h}` | bundled 8x16 bitmap font |
| `libraries/libcheater/runtime.c` | freestanding `memset`/`memcpy`/`memmove`/`memcmp`/`bzero`/`strlen` |

`scripts/build-desktop.sh` regenerates the CRI1 assets with
`scripts/mkassets.py`, compiles the Velocity modules and links them with
`crt0.o`, `runtime.o`, `cgfx.o` and `iso_font.o` as a static executable
(`-static -e _start`). The staged archive contains:

```
/usr/bin/velocityd
/usr/share/velocity/wallpaper.cri    1280x800
/usr/share/velocity/logo.cri         420x116
/usr/share/velocity/logo-220.cri     220x61
/usr/share/velocity/logo-86.cri      86x24
```

## Layout (1280x800 reference)

| Element | Geometry / behaviour |
|---|---|
| Top bar | `x=0, y=0, w=1280, h=32`; logo `logo-86` at left, `Velocity / <active app>`, date and clock at right; clock updates once per minute |
| Desktop icons | 3 shortcuts at `x=24, y=62 + 96*i`, 52x52 tile with 76x82 hit area: `Computer` (opens About), `Terminal` (opens/focuses Terminal), `Cheater OS` (opens About) |
| Dock | 256x68 at `x=512, y=718`; 4 slots (58 px each) at `x=524, 582, 640, 698`: Terminal, Files, Settings, About; 46x46 icons at slot x+6, y=727; hover highlight and name tooltip above the dock; active/open pips |
| Cursor | 24x20 arrow, tip at `(mouse_x, mouse_y)`; arrow fill is exactly `0xFAF8F4`, used by the smoke test to read back pointer position |
| Window frame | 40 px title bar, 14 px rounded outer corners, shadow, thin border, traffic-light buttons drawn at local centres `x=22, 46, 70, y=20` (hit spans `x=10..82, y=8..34`) |
| Welcome | `(96, 104, 560, 392)`; Cheater OS logo, kernel/platform/display/desktop rows, buttons `Open Terminal`, `About Cheater OS`, `Files` |
| Terminal | `(684, 96, 560, 400)` focused at startup; prompt `cheater:/$ ` |
| Files | `(350, 170, 580, 400)`; sidebar Root/System/Programs/Utilities/Velocity, directory list, selection, status bar |
| Settings | `(400, 192, 480, 360)`; three toggle rows (Dim wallpaper, Desktop icons, 24-hour clock) plus live display/input/renderer info |
| About | `(390, 144, 500, 400)`; logo, `Cheater OS 0.1.0`, real kernel/platform/display/desktop/input rows |

Window controls:

- Red (left): close the window.
- Yellow (middle): minimize it; clicking its dock icon (or focusing it from a
  desktop shortcut) restores and focuses it.
- Green (right): maximize to `x=8, y=36, w=1264, h=672` (above the dock) and
  restore the saved bounds.
- Clicking a visible window raises/focuses it; dragging the title bar moves the
  window, clamped so it cannot be lost off screen.

## Applications

### Terminal

The built-in terminal is a small line-oriented command interpreter, not
`csh-cheater`. It displays scrollback, an orange cursor, and supports:

```
help  echo  pwd  ls  cat  date  whoami  uname  cheaterfetch
clear  open APP  about  files  settings  terminal  welcome  exit
```

`ls` and `cat` read through XNU syscalls (`getdirentries64`, `open`/`read`), so
the terminal shows the real CheaterFS root archived in `build/mockfs.img`.
`open` accepts `terminal`, `files`, `settings`, `about` or `welcome`; the
shorter `about`, `files`, `settings` and `terminal` forms also work. `exit`
closes the terminal window. PS/2 make/break codes, Shift and Caps Lock are
mapped in `main.c`; there is no readline or history yet.

### Files

Files is a read-only browser for the CheaterFS root. Clicking a directory in
the sidebar selects `/`, `/etc`, `/bin`, `/usr/bin` or `/usr/share/velocity`.
Clicking a folder row enters it; `..` returns to the parent. Clicking a regular
file selects it and shows its real byte size in the status bar. Entering a
directory reports the real item count. It has no rename, copy, delete or
external-drag support.

### Settings

Three live toggles change compositor state immediately:

- **Dim wallpaper** darkens the area behind windows with a 72/255 black blend.
- **Desktop icons** shows or hides the three desktop shortcuts.
- **24-hour clock** switches the top-bar clock between 24-hour `HH:MM` and
  AM/PM formatting.

The settings are per-boot only; there is no preference file yet.

### About

Shows the canonical Cheater OS mark and real state from the binary and
framebuffer: XNU `8020.140.41`, `x86_64 UEFI - QEMU q35`, `1280 x 800 - 32-bit
XRGB framebuffer`, `Velocity 0.1 - cgfx software compositor`, and `PS/2
keyboard and mouse`.

## Input

`velocityd` reads 16-byte events from `/dev/input0` (patch 0019):

- type 1 (`CHEATER_INPUT_KEY`): PS/2 set-1 scancode byte; `0xE0` prefixes
  are handled, key releases clear Shift, Caps Lock toggles;
- type 2 (`CHEATER_INPUT_MOUSE`): button mask in `code`, relative `dx`, and
  `dy` positive upward.

Every queued event is drained before one repaint. The emulated i8042 buffers
only a small PS/2 queue and drops packets with overflow bits set while the
compositor is busy, so a large relative move is not guaranteed to arrive as one
packet. The automated smoke test therefore moves in at most 48 px steps, waits
for the repaint, and reads the actual cursor-tip pixel back from the
framebuffer; if a step was lost it sends the remaining delta again. This makes
pointer positioning deterministic without pretending the PS/2 path is lossless.

## Verification

`make desktop` builds `velocityd` and the CRI assets. `make test` checks the
CRI headers, sizes, wallpaper dimensions and logo alpha, checks that the root
archive contains `velocityd` and all four assets, and runs the host layout
preview in `tools/velocity-preview/`.

The real end-to-end test is:

```sh
make image
python3 scripts/gui-smoke.py
```

It boots `build/image/esp.img` with a private copy of the OVMF variable store,
types terminal commands through the QEMU monitor `sendkey`, moves/clicks the
PS/2 mouse, takes framebuffer screenshots and checks pixels/regions. It covers:

1. focused startup window and wallpaper presentation;
2. `help` and `ls`/`cat`/`cheaterfetch`/`date`/`echo`/error output;
3. dock hover tooltip and clicking Files;
4. Files root listing, sidebar `/etc`, file selection/status;
5. title-bar drag of Files;
6. minimize Terminal and restore/focus it from the dock;
7. maximize Terminal, verify the new extent, restore its old bounds;
8. open Settings and toggle dim, 12-hour clock and desktop icons (and verify
   icons return exactly);
9. open About from the desktop, close it, open it from the Welcome button and
   from the dock, with dock tooltip;
10. terminal `clear` + `exit`, checking focus returns to About;
11. serial log contains no panic and no `velocityd` error.

## Future work

The long-term design remains a client/server compositor: separate
applications connect over IPC, share surfaces, receive input and draw damage
regions. That protocol does not exist yet. Before it is added the priorities
are damage-based partial redraw, double buffering, a real libc/application
toolkit, and non-TCG performance validation. See `docs/ROADMAP.md` and
`docs/KNOWN_ISSUES.md`.

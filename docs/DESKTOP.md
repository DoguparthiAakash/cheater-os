# Velocity Desktop

Velocity is the Cheater OS desktop shell: a single static Mach-O process that
owns `/dev/fb0` and `/dev/input0` and draws every pixel with Cheater Graphics
(cgfx). Version 0.1 adapts **PureDarwin's desktop interface** (menu bar,
floating dock, right-aligned desktop icons, Finder-style Files, Settings home
with wallpaper banner, About and Welcome cards) to Cheater OS's framebuffer
compositor.

It is an adaptation, not a running copy of PureDarwin's applications:
PureDarwin's desktop is built on AppKit/CoreGraphics/QuartzCore, Wayland and a
dynamic userspace that Cheater OS does not have. What Cheater OS uses from
PureDarwin is the layout, constants, visual language, gradient definitions and
selected icons, reimplemented inside one freestanding process. See
`docs/DECISIONS.md` (D-024 to D-027) and `THIRD_PARTY_NOTICES` for licensing.

## Current state

- `desktop/velocity/` builds one static Mach-O x86_64 binary,
  `build/userspace/bin/velocityd` (about 96 KB), installed as
  `/usr/bin/velocityd` in the read-only CheaterFS root archive.
- All applications are modules in that process (`main.c`, `window.c`,
  `terminal.c`, `apps.c`, `render.c`, `format.c`). There is no client protocol,
  shared-memory surface or separate application process.
- The compositor repaints the whole 1280x800 frame with cgfx whenever its
  state is dirty. There is no damage tracking, animation or double buffering.
- `cheater-init` forks and execs `velocityd` before the serial `csh-cheater`
  shell. The shell stays usable on `/dev/console` while the desktop owns
  `/dev/fb0` and `/dev/input0`.
- 20 CRI1 images (three Cheater logos, 14 Lucide UI icons and three Lucide
  window-control glyphs rasterised from `assets/lucide/icons/`) are loaded
  from `/usr/share/velocity/`.
  Wallpapers are **not** image assets: they are painted procedurally from the
  ported PureDarwin gradient definitions and cached in a 1280x800 buffer.

## Components

| File | Responsibility |
|---|---|
| `desktop/velocity/velocity.h` | state, window model, PureDarwin-derived metrics, shared hit-test geometry |
| `desktop/velocity/main.c` | framebuffer/input open, 20 CRI loads, PS/2 key mapping, first-frame-before-ready loop |
| `desktop/velocity/window.c` | default bounds, focus/z-order, open/minimize/close/maximize, drag, mouse dispatch |
| `desktop/velocity/render.c` | procedural wallpapers, menu bar, desktop icons, dock, window chrome, app drawing, cursor |
| `desktop/velocity/terminal.c` | built-in terminal interpreter over real XNU syscalls |
| `desktop/velocity/apps.c` | read-only Files browser over CheaterFS and Settings interactions |
| `desktop/velocity/format.c` | time/date formatting without libc |
| `graphics/renderer/cgfx.{c,h}` | independent software 2D renderer |
| `graphics/fonts/iso_font.{c,h}` | bundled 8x16 bitmap font (terminal/mono) |
| `graphics/fonts/font_atlas.h`, `scripts/font2atlas.m` | OFL Inter coverage-atlas tables generated from `assets/fonts/Inter.ttf` into `build/graphics/velocity_font.c` (default UI font) |
| `libraries/libcheater/runtime.c` | freestanding memory/string helpers |

`scripts/build-desktop.sh` runs `scripts/mkassets.py` and compiles the six
Velocity modules into `velocityd` linked statically with `crt0.o`,
`runtime.o`, `cgfx.o`, `velocity_font.o` and `iso_font.o`.

### Staged assets

```
/usr/bin/velocityd
/usr/share/velocity/logo.cri                 420x116  orange/white mark mask
/usr/share/velocity/logo-220.cri             220x61   logo
/usr/share/velocity/logo-86.cri              86x24    logo (menu bar/About tile)
/usr/share/velocity/icon-files-48.cri        48x48    Lucide folder-open tile (Dock Files)
/usr/share/velocity/icon-terminal-48.cri     48x48    Lucide square-terminal tile (Dock Terminal)
/usr/share/velocity/icon-settings-48.cri     48x48    Lucide settings tile (Dock Settings)
/usr/share/velocity/icon-terminal-64.cri     64x64    Lucide square-terminal tile (desktop Terminal / .capp)
/usr/share/velocity/icon-folder-64.cri       64x64    Lucide folder tile (Files folders, `..`)
/usr/share/velocity/icon-volume-64.cri       64x64    Lucide hard-drive tile (desktop Computer)
/usr/share/velocity/icon-menu-search-16.cri  16x16    Lucide search glyph (menu bar / Settings)
/usr/share/velocity/icon-menu-volume-16.cri  16x16    Lucide volume-2 glyph (menu bar)
/usr/share/velocity/icon-menu-wifi-16.cri    16x16    Lucide wifi glyph (menu bar, decorative)
/usr/share/velocity/icon-folder-16.cri       16x16    Lucide folder glyph (Files sidebar)
/usr/share/velocity/icon-volume-16.cri       16x16    Lucide hard-drive glyph (Files sidebar Root)
/usr/share/velocity/icon-pref-display-30.cri 30x30    Lucide palette glyph (Settings Appearance)
/usr/share/velocity/icon-pref-locale-30.cri  30x30    Lucide image glyph (Settings Desktop)
/usr/share/velocity/icon-pref-software-30.cri 30x30   Lucide info glyph (Settings About)
/usr/share/velocity/icon-window-close-12.cri 12x12    Lucide x glyph (close control)
/usr/share/velocity/icon-window-minimize-12.cri 12x12 Lucide minus glyph (minimize control)
/usr/share/velocity/icon-window-zoom-12.cri  12x12    Lucide plus glyph (zoom control)
```

There is no `wallpaper.cri`. `scripts/mkassets.py` removes a stale one if it
finds it, and `make test` fails if it reappears. Keeping the 4 MB wallpaper
out of the archive is also required by the EFI-only ISO: the El Torito boot
catalog uses a 16-bit sector count, so the embedded FAT16 ESP image must stay
at or below 32 MB (see D-022 and D-025).

The three logo CRIs are cropped/resampled from
`assets/branding/leaping-cheater-jaguar.png` with `sips` into a white alpha
mask so they can be tinted Cheater orange or white. The 14 UI icon CRIs and
3 window-control CRIs are rasterised at build time from the vendored Lucide
SVGs in `assets/lucide/icons/` (ISC licence, release 1.96.0 at commit
`92e9f3192b35c5ef10375626234e68bf29afde52`; see `assets/lucide/ICON-CREDITS`).
Because cgfx has no SVG decoder, `scripts/mkassets.py` compiles
`scripts/svg2png.m` into `build/tools/svg2png` with the host's clang and
AppKit; it writes RGBA PNGs that the script decodes in pure Python and packs
as CRI1. Dock/desktop/Files tiles are full-colour rounded gradient tiles with
the white Lucide glyph composited on top; menu-bar, sidebar, Settings and
window-control icons are transparent glyph masks tinted by Velocity. The older
PureDarwin/Trenta SVGs remain in `assets/puredarwin/icons/` for provenance
but are no longer part of the active icon set (D-031).

## Layout (1280x800 reference)

Coordinates are derived from the helpers in `velocity.h` and the defaults in
`window.c`; `make test` and the GUI smoke test use the same values.

| Element | Geometry / behaviour |
|---|---|
| Menu bar | `h=26`, full width, translucent white/warm fill `#F6F0EC` at alpha 184 over the wallpaper plus 1 px bottom line `#E3DDD9`. Orange 26 px logo at `x=5`; text starts at `x=34`: bold `Velocity` followed by the active app name (`Welcome`, `Terminal`, `Files`, `Settings`, `About`, or `Desktop` when none is focused). At right: clock (`sw-9-textwidth`, 24-hour by default), then 16 px search, battery (procedural), Wi-Fi and volume glyphs, each in a 16 px box with 9 px side padding. |
| Desktop icons | Right-aligned cell grid: grid `x=10, y=30, w=1260, h=691`, cell 100x104, 6 rows at 800 px. Slots fill top-to-bottom, then right-to-left: at 1280x800 all three sit in the rightmost column at cell `x=1170`, `y=30 / 134 / 238`; the 64x64 tile is at `x=1188`, `y=cell+4`; the label is centred at `y=cell+76` (`Computer`, `Terminal`, `Cheater OS`, white with a 1 px dark shadow). Clicking a cell acts on its icon; the whole cell is the hit area. |
| Dock | Floating translucent bar `239x63` at `x=(sw-239)/2=520`, `y=sh-6-63=731`, radius 16, with an 8-layer drop shadow; sits above windows. Items at `y=738`, 48x48: Files `x=529`, Terminal `x=583`, Settings `x=637`, 5 px separator `x=691`, About `x=702`. Icons are the 48 px CRIs; About is an orange rounded tile with the white logo. Hovering magnifies the tile by 12% and lifts it 6 px and shows a 30 px tooltip (`bx` centred on the item at `y=699`, white alpha 235 with shadow, dark text). Open apps show a 4x4 running dot at `(item.x + item.w/2 - 2, item.y - 5)`. Clicking opens/raises the app; hit testing accepts `item.x ± 3` inside the bar. |
| Cursor | 24x20 arrow at `(mouse_x, mouse_y)`; fill `#FAF8F4`, outline `#101216`. The fill colour is used by the smoke test to read back the pointer position. |
| Window frame | Title bar height 34, rounded 10 px outer corners, soft shadow, 1 px border. Dark windows (Terminal only): focused title gradient `#303236 -> #2A2C2F` with `#17191B` bottom line, inactive `#27292C -> #232528`; border `#141618`; title light. Light windows (Welcome, Files, Settings, About): focused `#FAF8F6 -> #EDEAE6`, inactive flat `#ECE9E6`, bottom line `#D8D3CE`; border focused `#BDB7B1`, inactive `#D2CDC8`; title dark. Title is centred bold and truncated at 90 px margins. Traffic lights: radius 6 circles centred at local `(22, 17)`, `(46, 17)`, `(70, 17)`; focused red `#FF5F57`, yellow `#FEBC2E`, green `#28C840`; inactive `#C9C6C2` on light windows, `#4A4D52` on dark. Each circle carries a 12 px Lucide glyph mask from the icon pack: `x` (close), `minus` (minimize) and `plus` (zoom). Focused glyphs are dark red `#5A120D`, amber `#5E3A00` and green `#0D4A15`; inactive glyphs use a subtle darker/lighter tint (`#9B9895` on light, `#2A2C2F` on dark). Tests sample the circle fill 5 px left of centre so the glyph does not affect colour checks. Hit zones cover the full titlebar height for local `x` 10-34 (close), 34-58 (minimize), 58-82 (maximize/restore); elsewhere the title bar focuses and starts a drag. |
| Welcome | Default `(44, 88, 520, 400)`. Orange 220 px logo, `Cheater OS` (scale 2 bold), `Engineered for Speed.` in orange, a four-row card (Kernel, Platform, Display, Desktop) and three capsule buttons at `y=w.h-44=356` relative: `Open Terminal` (`x=54..206`), `About Cheater OS` (`216..368`), `Files` (`378..466`). |
| Terminal | Default `(580, 348, 672, 372)`, focused at startup, placed below the desktop-icon column. Prompt `cheater:/$ `, 80-column text area, 18 visible rows, scrollback up to 200 lines, input line at `h-24` with orange cursor (filled when focused, hollow otherwise). |
| Files | Default `(260, 78, 760, 600)`. Sidebar `PLACES`: Root `/`, System `/etc`, Programs `/bin`, Utilities `/usr/bin`, Velocity `/usr/share/velocity`. Toolbar with back chevron (parent), disabled forward chevron and current path title. Grid `5 cols x 4 rows = 20 entries` at this size. |
| Settings | Default `(260, 88, 760, 580)`. Toolbar, back chevron, breadcrumbs and a visual-only `Search settings` field. Home pane: wallpaper-cover banner with white logo, `Cheater OS 0.1.0`, version/host line and `cheater - root` pill; three tiles (`Appearance`, `Desktop`, `About`); System card with three switches; Display/Input footer lines. |
| About | Default `(360, 168, 560, 420)`. Orange 220 px logo, `Cheater OS 0.1.0` (scale 2), `Engineered for Speed.`, a five-row card (Kernel, Platform, Display, Desktop, Input) and a centred footer line. |

Default placement rules in `window.c` centre Files, Settings and About in the
area between the menu bar and the dock at runtime; the numbers above are the
computed values for 1280x800. Terminal's default `y` is
`26 + 4 + 3*104 + 6 = 348` and its `x` is `sw - 28 - 672 = 580`.

### Window controls

- Red (left): close the window; focus passes to the next visible window.
- Yellow (middle): minimize; the dock icon (or its desktop shortcut) restores
  and focuses it.
- Green (right): maximize to `(8, 30, sw-16, 695)` (from y=30 to 6 px above the
  dock, in front of the menu bar area below it) and restore the saved bounds.
- Clicking a visible window raises/focuses it. Dragging a non-maximized title
  bar clamps the window to `y >= 28`, `x` between `-w+120` and `sw-120`, and
  `y <= sh-48` so it cannot be lost.
- Minimized windows are skipped by hit testing and painting; their dock icon
  still shows a running dot because the app is still open.

## Applications

### Welcome

Shows the Cheater mark, the OS name and tagline, and the real configured
kernel, platform, display and desktop strings. `Open Terminal` opens or
focuses Terminal, `About Cheater OS` opens About, and `Files` opens Files.

### Terminal

A line-oriented built-in interpreter, not `csh-cheater` and not a PTY. It
supports backspace, Shift and Caps Lock, scrollback and:

```
help  echo  pwd  ls  cat  date  whoami  uname  cheaterfetch
clear  open APP  about  files  settings  terminal  welcome  exit
```

`open` accepts `terminal`, `files`, `settings`, `about` or `welcome`;
`about`, `files`, `settings`, `terminal` work as shorthands. `ls` and `cat`
use real XNU syscalls (`getdirentries64`, `open`/`read`) against the
CheaterFS root archive. `exit` closes the Terminal window. Keyboard input is
delivered only to an active, visible Terminal; there is no readline, history
or selection. Line colours distinguish prompts (orange `#FF8A3D`), accent
output, muted text and errors (`#FF7A6E`).

### Files (PureDarwin Finder layout)

Read-only browser over CheaterFS. Directories sort before files, then
alphabetically. Clicking a folder enters it; `..` returns to the parent and
the toolbar back chevron does the same. Clicking a regular file selects it
and shows `name - N bytes` in the status bar after opening the real file;
directories report `N items in <dir>`. The cell grid holds at most
`cols * rows` entries (20 at the 760x600 default, 5 columns x 4 rows); there
is no scrolling, so a directory with more entries is truncated to that
capacity in this generation. Labels wider than the cell are truncated with
`..`. Selected items get a tinted rounded backdrop behind the icon and an
orange pill behind the label. Folders use `icon-folder-64`; files are drawn as
a document page with the extension in bold grey. The sidebar is a fixed list
of five CheaterFS paths; it is hidden automatically only if the window is
narrower than 420 px. There is no rename, copy, delete, drag-out or new
folder support.

### Settings (PureDarwin Settings layout)

The window has three panes:

- **Home** (default) — wallpaper-cover banner with white logo, version and
  `cheater - root` pill; an `APPEARANCE & DESKTOP` section with three tiles:
  `Appearance` (opens the Appearance pane), `Desktop` (opens the Desktop &
  Wallpaper pane) and `About` (opens the About window); a `SYSTEM` card with
  the three live switches; and Display/Input footer lines read from state.
- **Appearance** — heading, explanatory text, the same three switches in a
  card and a session-only note.
- **Desktop & Wallpaper** — four 171x110 swatch cards (80 px tall previews:
  Sunset, Lagoon, Dusk, Graphite; cached 160x96 procedural thumbnails). The
  selected swatch has a 2 px Cheater-orange ring, bold label and orange dot.

The three switches act immediately on compositor state:

- **Dim picture** (`setting_dim`) — blends black at alpha 72/255 over the
  wallpaper before windows, menu bar and dock are drawn.
- **Desktop icons** (`setting_icons`) — hides or shows the desktop icon
  column; the menu bar and windows are unchanged.
- **24-hour clock** (`setting_clock24`) — switches the menu-bar clock between
  24-hour `HH:MM` and AM/PM formatting.

The Settings search field is visual only and the clock's minute boundary
repaints lazily. Settings, including the wallpaper preset, are per-boot only;
there is no preference file.

### About

Shows the canonical Cheater mark and state read at runtime: kernel
`XNU 8020.140.41 (Mach, BSD, I/O Kit)`, platform `x86_64 UEFI - QEMU q35`,
framebuffer `1280 x 800 - 32-bit XRGB framebuffer`, desktop
`Velocity 0.1 - cgfx software compositor`, and input `PS/2 keyboard and
mouse`.

## Wallpapers

The four desktop pictures are procedural ports of PureDarwin's
`Userspace/Dock/DesktopPictures/gradients.js` and its `render.py` CSS
semantics (vendored as `assets/puredarwin/gradients.js`). Their names and
palettes:

| Preset | Name | Character |
|---|---|---|
| 0 (default) | Sunset | peach `#F0B583` corner glow over orange/rose gradient |
| 1 | Lagoon | teal `#7FD3C9` glow over cyan/blue gradient |
| 2 | Dusk | lavender `#C58AD8` glow over purple gradient |
| 3 | Graphite | light grey `#8D8F94` glow over charcoal gradient |

Each preset is a top-first list of layers with colour stops at percentage
positions. The C implementation supports radial layers (radii and centre as
percentages of picture width/height, Gaussian-ish elliptical distance via an
inline `sqrtsd`) and 135-degree linear layers, whose CSS projection simplifies
to `t = (x + y + 1) / (width + height)` at pixel centres. Stops interpolate
with premultiplied alpha and layers composite `acc = src + acc * (1 - src.a)`
for straight-alpha output.

`vel_render` lazily regenerates the full-screen `wallpaper_buf` (owned by
`main.c` and the preview harness) only when the preset or framebuffer size
changes; normal frames copy the cached rows into the screen buffer. The
Settings banner and swatches sample a cover crop of the cached full wallpaper
(or one of four lazily built 160x96 thumbnails). `Dim picture` then tints the
cached picture black at alpha 72/255 before any other UI is drawn.

## Menu bar, dock and desktop notes

The menu bar titles, status glyphs (search, battery, Wi-Fi, volume) and the
Settings search field are **visual only**; there are no working menu
dropdowns, battery/network services or Spotlight search. Clicking the menu
bar or status icons does nothing in this generation. The dock is the only
launcher besides desktop icons, window buttons and Terminal commands.

## Input

`velocityd` reads 16-byte events from `/dev/input0` (kernel patch 0019):

- type 1 (`CHEATER_INPUT_KEY`): PS/2 set-1 scancode; `0xE0` prefixes are
  consumed, Shift make/break tracked, Caps Lock toggles; Enter maps to `\n`
  and Backspace to `\b`. Characters go only to the active Terminal window.
- type 2 (`CHEATER_INPUT_MOUSE`): button mask in `code`, relative `dx`, `dy`
  positive upward. Mouse events are handled in window manager order: dock
  hit, topmost window (titlebar controls or content), desktop icons, then
  empty desktop (clears active window).

All queued events are drained before one repaint. Because the polled i8042
path can drop packets under load, `scripts/gui-smoke.py` moves the pointer in
at most 48 px steps, confirms the `#FAF8F4` cursor-tip pixel from a
screendump and resends any remaining delta (D-021).

## Verification

`make desktop` builds `velocityd` and all 20 CRI assets. `make test` checks:

- the 20 asset files exist with the expected names/dimensions, the 14
  Lucide SVG sources and ISC licence are present, no `wallpaper.cri` is
  present, logos carry populated alpha and every icon has non-empty alpha
  coverage;
- the root archive contains `/usr/bin/velocityd` and all 20 CRIs at
  `/usr/share/velocity/` (and no `wallpaper.cri`);
- `tools/velocity-preview/render.sh` renders twelve host scenarios: `start`,
  `terminal`, `files`, `settings`, `settings_appearance`, `settings_wallpaper`,
  `about`, `welcome`, `start_dock`, `wallpaper_lagoon`, `wallpaper_dusk`,
  `wallpaper_graphite`, and a test asserts Byte-exact differences and sampled
  pixels.

The real end-to-end test is:

```sh
make image
python3 scripts/gui-smoke.py
```

It boots `build/image/esp.img` with OVMF and a private variable-store copy,
waits for `velocityd: Velocity desktop ready`, drives the real PS/2
keyboard/mouse through the QEMU monitor, captures 25 screenshots and checks
pixels/region hashes plus the serial log. It covers startup frames and
colours, Terminal command output, dock tooltips and launches, Files root and
`/etc` browsing, file selection and back, titlebar dragging, minimize/restore
and maximize/restore, Welcome's About button, Settings dimming, clock format,
desktop-icon toggling (and exact restore), the Desktop & Wallpaper pane and
Lagoon selection, About from desktop and dock, and Terminal `clear` + `exit`
returning focus to About.

`make iso` rebuilds `build/image/cheater-os.iso` from the same ESP payload
(embedded as a ≤32 MB FAT16 image) and `make iso-smoke` / `make iso` boot
path verifies the optical boot, serial markers and a 1280x800 desktop
screendump in QEMU/OVMF. VirtualBox is not installed on this host and has not
been exercised.

## Limitations and substitutions

- PureDarwin's AppKit/Wayland desktop code cannot run on Cheater OS: this
  generation has no dynamic linker, frameworks, Objective-C runtime,
  WindowServer, Wayland/Mesa or separate processes. The interface is
  reimplemented in C against cgfx.
- The default UI text uses an anti-aliased 16/32 px atlas generated at build
  time from the bundled OFL Inter font (proportional advances, ASCII 32..126),
  with bold as a double-strike at `x+1`. PureDarwin's exact system font sizes
  are approximated, not reproduced. The terminal keeps the bundled 8x16
  bitmap grid via `cgfx_mono_text*`, which is also the fallback for non-ASCII
  bytes. JetBrains Mono is vendored but unused; San Francisco is not used.
- PureDarwin's Hexley-derived `beak` logo is not used. Cheater's own mark is
  used in the menu bar, Welcome/About/Settings banner and About dock tile.
- The UI icons and window-control glyphs come from the ISC-licensed Lucide
  icon pack (MIT notice for Feather-derived icons; D-031). Official Apple icon artwork is proprietary and is not
  copied or shipped; the older CC BY-SA 4.0 Trenta/PureDarwin SVGs are kept
  only as attributed reference sources.
- The accent colour is Cheater orange (`#F26B1D`, highlight `#FF8A3D`) rather
  than PureDarwin blue.
- Desktop picture assets are not shipped as CRI/PNG; procedural generation
  substitutes for PureDarwin's pre-rendered 2560x1600 PNGs and avoids growing
  the ESP/ISO payload.
- Files is limited to 20 visible entries and five fixed sidebar locations;
  Settings has no search backend; menu bar titles and status icons are
  decorative; desktop state is per-boot.

## Future work

The long-term target remains a client/server compositor with separate
application processes, shared surfaces, input routing and damage regions. The
next steps are damage-based partial redraw, double buffering, a real libc and
window toolkit, persistent preferences, vector text and native/non-TCG
performance measurements. See `docs/ROADMAP.md` and `docs/KNOWN_ISSUES.md`.

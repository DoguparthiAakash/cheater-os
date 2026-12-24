# Graphics

## Scope

Cheater OS does not use Apple's WindowServer, CoreAnimation, Metal or Quartz.
Those are proprietary and unavailable. The graphics stack is an independent
software renderer and compositor written for this project.

## Current state

The graphics path is implemented and verified in QEMU/OVMF:

- kernel patch 0019 publishes `/dev/fb0` over the linear framebuffer set up by
  UEFI (`bsd/dev/cheater/cheater_gfx.c`);
- `graphics/renderer/cgfx.{c,h}` is the independent 2D software renderer;
- `graphics/fonts/iso_font.{c,h}` supplies the bundled 8x16 bitmap glyphs
  (terminal/mono text); `graphics/fonts/font_atlas.h` and the generated
  `build/graphics/velocity_font.c` supply the default Inter UI atlas;
- `desktop/velocity/` is the single-process Velocity compositor using cgfx;
- `python3 scripts/gui-smoke.py` drives real QEMU input and validates the
  resulting pixels from framebuffer screenshots.

The renderer is CPU-only. There is no GPU acceleration, damage tracking,
double buffering or anti-aliased vector path rasterizer yet.

## Layers

```
Velocity Desktop (desktop/velocity)
  windows · top bar · dock · apps · cursor
            │
     Cheater Graphics API (graphics/renderer/cgfx)
  canvas · blend · rounded rects · shadows · gradients · text · CRI images
            │
   Velocity compositor (userspace velocityd)
  full-frame render into 1280x800 0x00RRGGBB pixels, write(2) to /dev/fb0
            │
   Framebuffer device (kernel patch 0019, /dev/fb0)
            │
   UEFI GOP linear framebuffer (QEMU std VGA via OVMF)
```

Note that the Velocity compositor and renderer both run in userspace. The
kernel driver only exposes the linear framebuffer; it does not draw pixels.

## Cheater Graphics (cgfx)

Pixel format is `0x00RRGGBB` stored little-endian (memory order B, G, R, X),
matching `/dev/fb0`. CRI1 images loaded from `/usr/share/velocity/*.cri` store
straight-alpha `0xAARRGGBB` pixels; the top byte is opacity and the RGB bytes
are plain colour.

Implemented API:

- `cgfx_clear`, `cgfx_fill`, `cgfx_pixel`, `cgfx_blend`, `cgfx_blend_pixel`;
- `cgfx_fill_rounded`, `cgfx_blend_rounded`, `cgfx_stroke_rounded`;
- `cgfx_shadow` (soft layered drop shadow, painted as nested rings);
- `cgfx_vgradient`, `cgfx_vgradient_alpha`;
- `cgfx_circle`, `cgfx_circle_alpha`, `cgfx_ring`, `cgfx_line`,
  `cgfx_line_alpha`;
- `cgfx_text`, `cgfx_text_alpha`, `cgfx_text_n`, `cgfx_text_clip`,
  `cgfx_text_center`, `cgfx_text_width`;
- `cgfx_draw_image`, `cgfx_draw_image_tint` (scaled and unscaled);
- `cgfx_load_cri` for the CRI1 container (`"CRI1"`, u32 width, u32 height,
  u32 reserved, then width*height u32 pixels).

Blending uses an exact integer divide-by-255 (`div255`) instead of integer
division. Rounded rectangles compute one row span per scanline rather than
testing every pixel with a circle equation. `cgfx_shadow` paints each nested
ring once with the combined alpha that the old repeated-layer approach would
have produced, instead of blending every layer over the whole expanded area.
These changes cut a warm full-frame repaint under QEMU/TCG from roughly
0.7-1.2 s to 42-69 ms in an instrumented boot; the very first frame after
startup is still about 0.56 s because TCG is translating and warming cold code.

## CRI assets

`scripts/mkassets.py` generates 20 uncompressed CRI1 files from repository
sources (no wallpapers: desktop pictures are procedural, see below):

| Asset | Dimensions | Source (Lucide pack) | Use |
|---|---|---|---|
| `logo.cri` | 420x116 | cropped canonical mark via `sips` | orange/white mask (logo art) |
| `logo-220.cri` | 220x61 | same | Welcome/About/banner logo |
| `logo-86.cri` | 86x24 | same | menu bar mark and About dock tile |
| `icon-files-48.cri` | 48x48 | `folder-open.svg` on blue tile | dock Files |
| `icon-terminal-48.cri` | 48x48 | `square-terminal.svg` on dark tile | dock Terminal |
| `icon-settings-48.cri` | 48x48 | `settings.svg` on slate tile | dock Settings |
| `icon-terminal-64.cri` | 64x64 | `square-terminal.svg` on dark tile | desktop Terminal / `.capp` sample icon |
| `icon-folder-64.cri` | 64x64 | `folder.svg` on blue tile | Files folders and `..` |
| `icon-volume-64.cri` | 64x64 | `hard-drive.svg` on teal tile | desktop Computer |
| `icon-menu-search-16.cri` | 16x16 | `search.svg` glyph mask | menu bar/Settings search glyph |
| `icon-menu-volume-16.cri` | 16x16 | `volume-2.svg` glyph mask | menu bar volume glyph |
| `icon-menu-wifi-16.cri` | 16x16 | `wifi.svg` glyph mask | menu bar Wi-Fi glyph |
| `icon-folder-16.cri` | 16x16 | `folder.svg` glyph mask | Files sidebar folders |
| `icon-volume-16.cri` | 16x16 | `hard-drive.svg` glyph mask | Files sidebar Root |
| `icon-pref-display-30.cri` | 30x30 | `palette.svg` glyph mask | Settings Appearance tile |
| `icon-pref-locale-30.cri` | 30x30 | `image.svg` glyph mask | Settings Desktop tile |
| `icon-pref-software-30.cri` | 30x30 | `info.svg` glyph mask | Settings About tile |
| `icon-window-close-12.cri` | 12x12 | `x.svg` glyph mask | focused/inactive close control glyph |
| `icon-window-minimize-12.cri` | 12x12 | `minus.svg` glyph mask | focused/inactive minimize control glyph |
| `icon-window-zoom-12.cri` | 12x12 | `plus.svg` glyph mask | focused/inactive zoom control glyph |

The three logos are made from `assets/branding/leaping-cheater-jaguar.png`
(2172x724) using `sips`; luminance becomes alpha and pixels are white so
cgfx can tint them Cheater orange or white. The SVG icons come from the
open-source Lucide pack (ISC licence, release 1.96.0 at commit
`92e9f3192b35c5ef10375626234e68bf29afde52`; see `assets/lucide/LICENSE` and
`assets/lucide/ICON-CREDITS`). Because cgfx has no SVG decoder,
`scripts/mkassets.py` builds `scripts/svg2png.m` into `build/tools/svg2png`
(host clang + AppKit), rasterises each Lucide SVG to RGBA PNG, decodes the
PNG in pure Python and packs it as CRI1. Full-colour Dock/desktop/Files tile
icons composite the white Lucide glyph over a rounded gradient tile in Python;
the other icons remain transparent masks tinted by Velocity (orange in
Settings, gray in the Files sidebar, ink in the menu bar, and dark red/amber/
green or subtle inactive tints inside the window-control circles).
`scripts/test.sh` checks all 20 files, verifies the Lucide sources and ISC
licence, and rejects a stale `wallpaper.cri`. The earlier PureDarwin/Trenta
SVGs remain in `assets/puredarwin/icons/` with their CC BY-SA 4.0 notices for
provenance but are no longer part of the active icon set (D-031).

The canonical source artwork remains
`assets/branding/leaping-cheater-jaguar.png` (supplied by the project owner);
the `.svg` drafts in that directory are kept for reference.

## Procedural wallpapers

`wallpaper.cri` is retired. `render.c` ports PureDarwin's four
`DesktopPictures` gradients (Sunset, Lagoon, Dusk, Graphite) from
`assets/puredarwin/gradients.js` into a small runtime rasteriser. The full
1280x800 picture is generated once per preset/resolution into a cached
`wallpaper_buf` (4,096,000 bytes in BSS, owned by `velocity_state`), while
four lazily built 160x96 thumbnails feed the Settings swatches and the banner
cover-samples the cached full picture. On ordinary frames the cached rows are
copied into the screen buffer. This avoids a 4 MB asset in the root archive
and keeps the embedded ISO ESP under El Torito's 32 MB 16-bit sector limit.

## Velocity render pipeline

Each dirty frame in `velocityd`:

1. `vel_render` regenerates the cached procedural wallpaper if the preset or
   screen size changed, then copies its 1280x800 rows into the screen buffer;
2. if Settings' **Dim picture** is on, blends black over the whole screen at
   alpha 72/255;
3. draws the PureDarwin-style desktop icons (unless disabled), then windows in
   z-order;
4. draws the translucent menu bar (orange logo, `Velocity` and active app,
   clock and status glyphs);
5. draws the floating translucent dock with hover magnification, running dots
   and tooltip;
6. draws the software cursor last.

`present()` writes the whole `fb_info.size` (4,096,000 bytes) to `/dev/fb0`
with one `write(2)`. The driver treats writes as a ring over the frame size and
copies in 256 KB chunks, so a full-frame write always starts at offset 0.
In the instrumented run present cost about 9-16 ms after the first frame.
Warm frame time was about 42-69 ms render + 9-16 ms present under QEMU TCG,
roughly 12-20 frames/s during input-driven repaints. The desktop is responsive
but does not meet the original 60 fps design target; that needs damage regions,
double buffering and native/non-TCG hardware measurements.

## Palette

| Name | Value | Use |
|---|---|---|
| Cheater Orange | `#F26B1D` | primary accent (PureDarwin blue replaced) |
| Cheater Orange Hi | `#FF8A3D` | Terminal prompt and hover accent |
| Ember | `#C2410C` | reserved dark accent (not used by desktop chrome) |
| Terminal bg / fg | `#1D1F21` / `#D8D8D8` | dark Terminal window |
| Window bg / paper | `#F4F1EE` / `#FFFFFF` | light windows / Files content |
| Sidebar | `#E8E6E6` | Files places list |
| Cursor fill/outline | `#FAF8F4` / `#101216` | software cursor arrow (the fill is the smoke test's pointer probe pixel) |

The rest of the PureDarwin colour semantics (focus dark/light title bar
gradients, traffic lights `#FF5F57`/`#FEBC2E`/`#28C840`, translucent white
menu bar/dock, orange Settings ring) live in `desktop/velocity/render.c` and
are listed in `docs/DESKTOP.md`.

## Fonts

The default UI face is the bundled **Inter** font (`assets/fonts/Inter.ttf`,
SIL OFL 1.1). Because there is no TrueType rasterizer in the guest, the
build-host tool `scripts/font2atlas.m` uses macOS CoreText/CoreGraphics at
build time to rasterise ASCII 32..126 into two coverage-glyph tables (16 px
line box with 13 px baseline and 32 px line box with 26 px baseline,
proportional advances). `scripts/build-graphics.sh` compiles and runs the tool
to produce `build/graphics/velocity_font.c`, which is compiled into
`velocity_font.o` and linked into `velocityd`. The OFL permits embedding
rendered glyph outlines/bitmaps; the generated file retains the Inter
copyright and licence notice and `THIRD_PARTY_NOTICES` lists the source font.

`cgfx_text*` uses the Inter atlas with fractional-coverage alpha blending,
per-pixel clipping and proportional `cgfx_text_width`. Bold title text is a
double-strike at `x+1`, as before. `cgfx_mono_text*` keeps the bundled
`iso_font.c` 8x16 bitmap for the terminal, its fixed 8-px cursor grid and any
non-ASCII fallback bytes; `cgfx_mono_width` reports that grid. PureDarwin's
type sizes are approximated with the two Inter sizes; JetBrains Mono remains
vendored but unused.

## Verification

- `make graphics` builds `build/tools/font2atlas`, generates
  `build/graphics/velocity_font.c` from `assets/fonts/Inter.ttf`, and builds
  `cgfx.o`, `velocity_font.o` and `iso_font.o`.
- `make desktop` builds `build/userspace/bin/velocityd` and the CRI assets.
- `make test` validates the 20-asset CRI set (dimensions, Lucide sources and
  ISC licence, logo alpha, icon coverage, no `wallpaper.cri`), the archive
  contents and the 12 host preview scenarios
  (`tools/velocity-preview/render.sh`), including that the four procedural
  wallpapers and Settings panes render distinctly and that the Lucide
  window-control glyphs are drawn at the traffic-light centres.
- `python3 scripts/gui-smoke.py` boots QEMU, reads framebuffer screenshots and
  verifies rendered regions, text changes, dimming, icon toggles, window
  movement and pointer position. Screenshots are in `build/logs/gui-*.png` and
  results are recorded in `docs/TEST_RESULTS.md`.

## Future work

1. Damage rectangles and partial redraw instead of full-frame repaint.
2. Double buffering or page-flip presentation.
3. Anti-aliased vector path rasterization; extended character coverage and
   optional JetBrains Mono / selectable UI font atlas.
4. A compositor client protocol with shared-memory surfaces.
5. Optional GPU backend; never as a prerequisite for core functionality.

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
- `graphics/fonts/iso_font.{c,h}` supplies the bundled 8x16 bitmap glyphs;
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

`scripts/mkassets.py` generates uncompressed CRI1 files from the repository
branding sources:

| Asset | Size | Dimensions | Use |
|---|---|---|---|
| `wallpaper.cri` | 4,096,016 B | 1280x800 | full-screen wallpaper (opaque) |
| `logo.cri` | 194,896 B | 420x116 | Welcome and About logo |
| `logo-220.cri` | 53,696 B | 220x61 | watermark above the dock |
| `logo-86.cri` | 8,272 B | 86x24 | top-bar mark |

The canonical source artwork remains
`assets/branding/leaping-cheater-jaguar.png` (2172x724, supplied by the project
owner). `logo.png`, `logo-monochrome.png` and `wordmark.png` are copies of it;
the `.svg` files in that directory are earlier drafts kept for reference.

## Velocity render pipeline

Each dirty frame in `velocityd`:

1. `vel_render` copies the screen-sized opaque wallpaper into the screen
   buffer with 64-bit words (no per-pixel alpha test for the full-screen case);
2. if Settings' **Dim wallpaper** is on, blends black over the whole screen at
   alpha 72/255;
3. draws the watermark, desktop icons, dock and windows in z-order;
4. draws the top bar (vertical gradient, logo, active app name, date, clock);
5. draws the dock, hover highlight and tooltip;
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
| Cheater Orange | `#F26B1D` | primary accent |
| Cheater Orange Hi | `#FF8A3D` | hover/highlight accent |
| Ember | `#C2410C` | pressed/dark accent |
| Ink | `#111318` | dark background |
| Graphite | `#1C1F26` | panels |
| Cloud | `#F5F2EC` | light background |
| Sand | `#D9CFC1` | secondary neutral |
| Cursor fill | `#FAF8F4` | software cursor arrow (also the smoke test's pointer probe pixel) |

## Fonts

The current desktop renders text with the bundled `iso_font.c` 8x16 bitmap
font at integer scales 1x and 2x. The `assets/fonts/` Inter and JetBrains Mono
files remain planned for a future vector/rasterizer path; they are not used by
cgfx yet. `cgfx_text` uses simple bitmap blitting with no anti-aliasing.

## Verification

- `make graphics` builds `build/graphics/cgfx.o` and `iso_font.o`.
- `make desktop` builds `build/userspace/bin/velocityd` and the CRI assets.
- `make test` validates the CRI headers/sizes/alpha, the archive contents and
  the host preview (`tools/velocity-preview/render.sh`).
- `python3 scripts/gui-smoke.py` boots QEMU, reads framebuffer screenshots and
  verifies rendered regions, text changes, dimming, icon toggles, window
  movement and pointer position. Screenshots are in `build/logs/gui-*.png` and
  results are recorded in `docs/TEST_RESULTS.md`.

## Future work

1. Damage rectangles and partial redraw instead of full-frame repaint.
2. Double buffering or page-flip presentation.
3. Anti-aliased vector paths and the bundled Inter/JetBrains Mono fonts.
4. A compositor client protocol with shared-memory surfaces.
5. Optional GPU backend; never as a prerequisite for core functionality.

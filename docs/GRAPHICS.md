# Graphics

## Scope

Cheater OS does not use Apple's WindowServer, CoreAnimation, Metal or Quartz.
Those are proprietary and unavailable. The graphics stack is an independent
software renderer and compositor written for this project.

The current repository contains branding and wallpapers and has reached a
serial-console userspace boot (Cheater shell running under XNU). It does not
yet claim a working framebuffer path or compositor.

## Layers

```
Velocity Desktop / applications
            │
     Cheater Graphics API
            │
   Velocity compositor (userspace)
            │
   Framebuffer device (I/O Kit driver)
            │
        Display hardware
```

### Cheater Graphics

A small 2D renderer with:

- 32-bit ARGB surfaces;
- clipping, alpha blending and rounded rectangles;
- vector paths and antialiasing;
- text via a bundled OFL font rasterizer;
- damage rectangles for partial redraws.

The first implementation is CPU-only. A GPU backend is a later optimization,
not a prerequisite.

### Velocity compositor

- one window per client surface;
- z-order, focus and hit testing;
- shadows and rounded corners;
- a top bar and an application dock;
- software cursor;
- double-buffered presentation to the framebuffer.

## Palette

The visual identity uses a leaping-cheetah mark and a warm orange accent.

| Name | Value | Use |
|---|---|---|
| Cheetah Orange | `#F26B1D` | primary accent |
| Ember | `#C2410C` | pressed/dark accent |
| Ink | `#111318` | dark background |
| Graphite | `#1C1F26` | panels |
| Cloud | `#F5F2EC` | light background |
| Sand | `#D9CFC1` | secondary neutral |

Exact asset values live in `assets/branding/`.

The canonical logo is `assets/branding/leaping-cheater-jaguar.png`
(2172x724, supplied by the project owner). `logo.png`, `logo-monochrome.png`
and `wordmark.png` are copies of it. The `.svg` files in that directory are
earlier drafts kept for reference; they are no longer the source of truth until
a vector version of the final mark is produced.

## Fonts

- Inter (OFL) for UI;
- JetBrains Mono (OFL) for terminals and code.

Both are bundled under `assets/fonts/` with their license files.

## Early graphics plan

1. Serial-only boot.
2. A QEMU framebuffer device (Bochs/QXL) and a kernel driver that hands a
   linear framebuffer to userspace.
3. A userspace test pattern (gradient, rectangles, text).
4. Velocity compositor with one window and a cursor.
5. Desktop shell, dock and applications.

Each step gets a screenshot or a serial log in `docs/TEST_RESULTS.md`. Until
then, the graphics stack is design, not implementation.

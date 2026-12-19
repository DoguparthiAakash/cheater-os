# Velocity Desktop

Velocity is the Cheater OS desktop environment. It is an independent
compositor and shell, not a macOS theme and not a web application.

## Current state

The native UEFI Velocity preview now has an independently tested portable
renderer and GOP adapter. It provides four interactive pages, a graphite/copper
visual identity, theme switching and keyboard navigation. See
[VELOCITY_PREVIEW.md](VELOCITY_PREVIEW.md) for controls and validation scope.
The XNU userspace compositor is still a future milestone; the layout below is
a target, not a claim of implemented window management.

## Layout

```
┌──────────────────────────────────────────────────────────────┐
│  Cheater       File   Edit   View   Window   Help     12:34  │  top bar
├──────────────────────────────────────────────────────────────┤
│                                                              │
│        ┌──────────────────────────────┐                      │
│        │  Terminal                    │                      │
│        │  cheater:/$                  │                      │
│        │                              │                      │
│        └──────────────────────────────┘                      │
│                                                              │
│                                                              │
├──────────────────────────────────────────────────────────────┤
│   [Files] [Terminal] [Settings]                     [clock]  │  dock
└──────────────────────────────────────────────────────────────┘
```

## Principles

1. **Fast first.** The compositor targets a software-rendered 60 fps on modest
   virtual hardware. Animations are short and optional.
2. **Keyboard native.** The shell is usable without a mouse; a command palette
   is a first-class entry point.
3. **Honest about state.** The desktop does not display fake system data. Every
   panel reads a real kernel or userspace source.
4. **Small surface.** The first desktop has a terminal, a file browser and a
   settings panel. More applications come later.

## Components

| Component | Responsibility |
|---|---|
| `velocityd` | compositor, input routing, surface management |
| `velocity-panel` | top bar, clock, system status |
| `velocity-dock` | application launcher and window list |
| `velocity-terminal` | terminal emulator on top of `csh-cheater` |
| `velocity-files` | file browser |
| `velocity-settings` | display, theme, keyboard |

## Application model

The first model is intentionally simple:

- a client connects to `velocityd` over a Mach port or a Unix socket;
- it creates a shared-memory surface;
- it receives input events and damage notifications;
- it draws with Cheater Graphics.

A document/window restoration model is a later concern. The first applications
are single-window.

## Visual identity

- Leaping-cheetah mark, not a Jaguar reproduction.
- Warm orange accent on ink/graphite panels.
- Rounded corners (10–14 px), soft shadows, no glassmorphism.
- Inter for UI, JetBrains Mono for terminals.
- Wallpaper: `assets/wallpapers/velocity-dark.svg`.

## Milestones

1. Framebuffer test pattern from userspace.
2. One window, one font, one rectangle.
3. `velocity-terminal` running `csh-cheater`.
4. Dock and top bar.
5. File browser.
6. Settings and theme switching.
7. Multi-window and damage-based redraw.

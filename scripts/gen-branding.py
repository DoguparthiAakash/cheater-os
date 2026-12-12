#!/usr/bin/env python3
"""Generate Cheater OS branding variants and rasters from the master SVG.

Requires: qlmanage (macOS), Pillow, fontTools, and the Inter font in assets/fonts.
The SVG sources are authoritative; PNGs are build artifacts checked into assets
so that boot/install tooling never needs an SVG rasterizer at runtime.
"""
from __future__ import annotations

import base64
import io
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BRAND = ROOT / "assets" / "branding"
WALL = ROOT / "assets" / "wallpapers"
TMP = ROOT / "build" / "branding-tmp"

from PIL import Image  # noqa: E402

MASTER = (BRAND / "logo.svg").read_text()


def fragment() -> str:
    defs = re.search(r"<defs>.*?</defs>", MASTER, re.S).group(0)
    # Everything between the defs block and the closing root tag: torso group,
    # head, ears and all four legs. No masks are used.
    body = re.search(r"<defs>.*?</defs>(.*)</svg>", MASTER, re.S).group(1)
    return defs + "\n" + body


FRAG = fragment()


def write(name: str, text: str) -> None:
    (BRAND / name).write_text(text)


def _stops(offsets: list[str], colors: list[str]) -> str:
    return "".join(f'<stop offset="{o}" stop-color="{c}"/>' for o, c in zip(offsets, colors))


def recolor(svg: str, stops: list[str], far: list[str], tail: list[str]) -> str:
    def swap(gid: str, offsets: list[str], colors: list[str]) -> None:
        nonlocal svg
        pat = re.compile(r'(<linearGradient id="%s"[^>]*>).*?(</linearGradient>)' % gid, re.S)
        svg = pat.sub(lambda m: m.group(1) + _stops(offsets, colors) + m.group(2), svg)
    swap("metal", ["0", "0.20", "0.46", "0.72", "1"], stops)
    swap("metalFar", ["0", "0.55", "1"], far)
    swap("metalTail", ["0", "0.55", "1"], tail)
    return svg


# --- vector variants -------------------------------------------------------
write("logo-dark.svg", MASTER)  # silver on transparent, for dark surfaces
write("logo-light.svg", recolor(MASTER,
      ["#555555", "#3A3A3A", "#1E1E1E", "#0E0E0E", "#000000"],
      ["#2E2E2E", "#181818", "#000000"],
      ["#5A5A5A", "#2C2C2C", "#101010"]))
mono = re.sub(r'fill="url\(#metal[^)]*\)"', 'fill="#0D0D0D"', MASTER)
write("logo-monochrome.svg", mono)

boot = f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1920 1080" width="1920" height="1080">
  <title>Cheater OS boot screen</title>
  <rect width="1920" height="1080" fill="#000000"/>
  <g transform="translate(600 300) scale(0.9)" opacity="0.98">{FRAG}</g>
  <text x="960" y="742" fill="#E6E6E6" font-family="Inter, Helvetica Neue, Arial, sans-serif" font-size="34" font-weight="600" letter-spacing="18" text-anchor="middle">CHEATER OS</text>
  <text x="960" y="778" fill="#6B6B6B" font-family="Inter, Helvetica Neue, Arial, sans-serif" font-size="14" font-weight="500" letter-spacing="8" text-anchor="middle">ENGINEERED FOR SPEED.</text>
  <rect x="810" y="862" width="300" height="4" rx="2" fill="#1A1A1A"/>
  <rect x="810" y="862" width="96" height="4" rx="2" fill="#C0C0C0"/>
</svg>'''
write("boot-logo.svg", boot)

icon = f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024">
  <title>Cheater OS system icon</title>
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#161616"/><stop offset="0.62" stop-color="#0D0D0D"/><stop offset="1" stop-color="#000000"/>
    </linearGradient>
    <linearGradient id="edge" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#3A3A3A"/><stop offset="0.5" stop-color="#1B1B1B"/><stop offset="1" stop-color="#303030"/>
    </linearGradient>
  </defs>
  <rect x="32" y="32" width="960" height="960" rx="212" fill="url(#bg)" stroke="url(#edge)" stroke-width="6"/>
  <g transform="translate(152 312) scale(0.9)">{FRAG}</g>
</svg>'''
write("system-icon.svg", icon)

wall = f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 3840 2160" width="3840" height="2160">
  <defs>
    <radialGradient id="glow" cx="0.18" cy="0.16" r="0.9">
      <stop offset="0" stop-color="#232323"/><stop offset="0.45" stop-color="#111111"/><stop offset="1" stop-color="#000000"/>
    </radialGradient>
    <linearGradient id="sweep" x1="0" y1="0" x2="1" y2="0">
      <stop offset="0" stop-color="#C0C0C0" stop-opacity="0"/><stop offset="0.55" stop-color="#C0C0C0" stop-opacity="0.10"/><stop offset="1" stop-color="#C0C0C0" stop-opacity="0"/>
    </linearGradient>
    <linearGradient id="car" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#B8B8B8" stop-opacity="0.20"/><stop offset="1" stop-color="#B8B8B8" stop-opacity="0.03"/>
    </linearGradient>
    <filter id="soft"><feGaussianBlur stdDeviation="18"/></filter>
  </defs>
  <rect width="3840" height="2160" fill="url(#glow)"/>
  <path d="M-200 1500 C 900 1350 1600 1450 2300 1250 C 3000 1050 3500 1150 4040 980 L 4040 2160 L -200 2160 Z" fill="url(#car)"/>
  <path d="M-200 560 C 700 470 1300 650 2100 500 C 2900 350 3400 430 4040 300" fill="none" stroke="url(#sweep)" stroke-width="3"/>
  <path d="M-200 610 C 700 520 1300 700 2100 550 C 2900 400 3400 480 4040 350" fill="none" stroke="url(#sweep)" stroke-width="1.5"/>
  <g opacity="0.07" filter="url(#soft)" transform="translate(2380 860) scale(1.7)">{FRAG}</g>
  <rect x="120" y="120" width="3600" height="1920" rx="8" fill="none" stroke="#FFFFFF" stroke-opacity="0.045" stroke-width="2"/>
</svg>'''
(WALL / "velocity-dark.svg").write_text(wall)


# --- wordmark as outlines --------------------------------------------------
def outlined_wordmark() -> str:
    from fontTools.pens.svgPathPen import SVGPathPen
    from fontTools.ttLib import TTFont
    from fontTools.varLib.instancer import instantiateVariableFont

    font = TTFont(ROOT / "assets" / "fonts" / "Inter.ttf")
    font = instantiateVariableFont(font, {"wght": 700}, inplace=False)
    cmap = font.getBestCmap()
    glyphs = font.getGlyphSet()
    hmtx = font["hmtx"]
    upem = font["head"].unitsPerEm

    def run(text: str, size: float, tracking: float, baseline: float) -> tuple[str, float]:
        scale = size / upem
        x = 0.0
        out = []
        for ch in text:
            name = cmap[ord(ch)]
            pen = SVGPathPen(glyphs)
            glyphs[name].draw(pen)
            d = pen.getCommands()
            if d:
                out.append(f'<path transform="translate({x * scale:.3f} {baseline}) scale({scale:.6f} {-scale:.6f})" d="{d}"/>')
            x += hmtx[name][0] + tracking / scale
        width = x * scale - tracking
        return "".join(out), width

    title, tw = run("CHEATER", 96, 14, 126)
    sub, _ = run("O S", 34, 22, 186)
    tag, tw3 = run("ENGINEERED FOR SPEED.", 15, 6.5, 214)
    tx = 450 - tw / 2
    sx = 450 - (sub and 0 or 0)  # sub is centered via its own measured width
    # recompute sub width
    _, sw = run("O S", 34, 22, 0)
    sx = 450 - sw / 2
    tx3 = 450 - tw3 / 2
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 900 240" width="900" height="240" role="img" aria-labelledby="wm">
  <title id="wm">Cheater OS wordmark</title>
  <defs><linearGradient id="wmetal" x1="0" y1="0" x2="1" y2="0">
    <stop offset="0" stop-color="#F2F2F2"/><stop offset="0.45" stop-color="#C0C0C0"/><stop offset="1" stop-color="#8F8F8F"/>
  </linearGradient></defs>
  <g fill="url(#wmetal)"><g transform="translate({tx:.2f} 0)">{title}</g><g transform="translate({sx:.2f} 0)">{sub}</g></g>
  <g fill="#8A8A8A"><g transform="translate({tx3:.2f} 0)">{tag}</g></g>
</svg>'''


write("wordmark.svg", outlined_wordmark())


# --- rasterization ---------------------------------------------------------
from PIL import ImageChops, ImageDraw  # noqa: E402


def raster(svg: Path, size: int, bg: str | None = None) -> Image.Image:
    """Render with Quick Look. If bg is set, a solid sheet is injected behind
    the artwork (Quick Look always composites thumbnails onto white)."""
    TMP.mkdir(parents=True, exist_ok=True)
    for old in TMP.glob(svg.name + "*.png"):
        old.unlink()
    target = svg
    if bg:
        text = svg.read_text()
        sheet = f'<rect width="100%" height="100%" fill="{bg}"/>'
        text = re.sub(r"(<svg\b[^>]*>)", lambda m: m.group(1) + sheet, text, count=1)
        target = TMP / (svg.stem + "-bg.svg")
        target.write_text(text)
    subprocess.run(["qlmanage", "-t", "-s", str(size), "-o", str(TMP), str(target)],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    out = TMP / (target.name + ".png")
    if not out.exists():
        raise SystemExit(f"qlmanage failed to rasterize {svg}")
    return Image.open(out).convert("RGBA")


def trim_white(im: Image.Image) -> Image.Image:
    """Remove the white letterbox Quick Look adds around non-square SVGs."""
    bgim = Image.new("RGB", im.size, (255, 255, 255))
    diff = ImageChops.difference(im.convert("RGB"), bgim).convert("L")
    diff = diff.point(lambda p: 255 if p > 6 else 0)
    box = diff.getbbox()
    return im.crop(box) if box else im


def compose(svg: Path, name: str, out_size: tuple[int, int], bg: str,
            pad: float = 0.02, rounded: bool = False) -> None:
    im = trim_white(raster(svg, max(out_size), bg=bg))
    # Quick Look leaves a 1px separator at the bottom of thumbnails.
    if im.height > 8:
        im = im.crop((0, 0, im.width, im.height - 3))
    W, H = out_size
    inner_w = int(W * (1 - pad * 2))
    inner_h = int(H * (1 - pad * 2))
    ratio = min(inner_w / im.width, inner_h / im.height)
    im = im.resize((max(1, round(im.width * ratio)), max(1, round(im.height * ratio))),
                   Image.LANCZOS)
    canvas = Image.new("RGBA", out_size, bg)
    canvas.alpha_composite(im, ((W - im.width) // 2, (H - im.height) // 2))
    if rounded:
        mask = Image.new("L", out_size, 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, W - 1, H - 1], radius=int(W * 0.207), fill=255)
        canvas.putalpha(mask)
    canvas.save(BRAND / name, optimize=True)
    print(f"  {name}: {W}x{H}")


print("Rasterizing branding:")
compose(BRAND / "logo.svg", "logo.png", (1024, 512), "#000000")
compose(BRAND / "logo-dark.svg", "logo-dark.png", (1024, 512), "#000000")
compose(BRAND / "logo-light.svg", "logo-light.png", (1024, 512), "#E6E6E6")
compose(BRAND / "logo-monochrome.svg", "logo-monochrome.png", (1024, 512), "#FFFFFF")
compose(BRAND / "wordmark.svg", "wordmark.png", (1200, 320), "#000000", pad=0.0)

compose(BRAND / "system-icon.svg", "system-icon.png", (1024, 1024), "#000000",
        pad=0.0, rounded=True)

im = trim_white(raster(BRAND / "boot-logo.svg", 1920, bg="#000000"))
im = im.resize((1920, 1080), Image.LANCZOS)
im.save(BRAND / "boot-logo.png", optimize=True)
print("  boot-logo.png: 1920x1080")

im = trim_white(raster(WALL / "velocity-dark.svg", 1920, bg="#000000"))
im = im.resize((1920, 1080), Image.LANCZOS)
im.save(WALL / "velocity-dark.png", optimize=True)
print("  velocity-dark.png: 1920x1080")

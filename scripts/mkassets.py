#!/usr/bin/env python3
"""Convert Cheater OS PNG artwork into CRI images for the Velocity desktop.

CRI ("Cheater Raw Image") is a tiny uncompressed format the freestanding
cgfx renderer reads directly from the read-only root filesystem:

    0x00  char magic[4]   "CRI1"
    0x04  u32  width
    0x08  u32  height
    0x0c  u32  reserved
    0x10  u32  pixels[width * height]  0xAARRGGBB, row-major

The PNG decoding is pure Python (zlib); sips is only used for high-quality
cropping/resampling of the source artwork on the macOS build host.
"""
from __future__ import annotations

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WALLPAPER_SRC = "assets/wallpapers/velocity-dark.png"
LOGO_SRC = "assets/branding/leaping-cheater-jaguar.png"
LOGO_WIDTHS = (420, 220, 86)
WALLPAPER_W, WALLPAPER_H = 1280, 800


def decode_png(path: str):
    """Decode a non-interlaced 8-bit RGB/RGBA PNG into (w, h, rgba bytearray)."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos = 8
    idat = bytearray()
    w = h = bd = ct = interlace = None
    while pos < len(data):
        (length,) = struct.unpack_from(">I", data, pos)
        ctype = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            w, h, bd, ct, _comp, _filt, interlace = struct.unpack(">IIBBBBB", chunk)
        elif ctype == b"IDAT":
            idat += chunk
        elif ctype == b"IEND":
            break
    if w is None or bd != 8 or interlace != 0:
        raise ValueError(f"{path}: unsupported PNG (bit depth/interlace)")
    if ct == 2:
        bpp = 3
    elif ct == 6:
        bpp = 4
    elif ct == 0:
        bpp = 1
    elif ct == 4:
        bpp = 2
    else:
        raise ValueError(f"{path}: unsupported PNG colour type {ct}")

    raw = zlib.decompress(bytes(idat))
    stride = w * bpp
    out = bytearray(h * stride)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ftype = raw[p]
        p += 1
        line = bytearray(raw[p:p + stride])
        p += stride
        if ftype == 1:  # Sub
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 0xFF
        elif ftype == 2:  # Up
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xFF
        elif ftype == 3:  # Average
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:  # Paeth
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                pa = abs(b - c)
                pb = abs(a - c)
                pc = abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 0xFF
        elif ftype != 0:
            raise ValueError(f"{path}: bad PNG filter {ftype}")
        out[y * stride:(y + 1) * stride] = line
        prev = line

    # Normalise to RGBA.
    rgba = bytearray(w * h * 4)
    if bpp == 4:
        rgba[:] = out
    elif bpp == 3:
        for i in range(w * h):
            rgba[i * 4:i * 4 + 3] = out[i * 3:i * 3 + 3]
            rgba[i * 4 + 3] = 255
    elif bpp == 1:
        for i in range(w * h):
            v = out[i]
            rgba[i * 4:i * 4 + 4] = bytes((v, v, v, 255))
    else:  # grey + alpha
        for i in range(w * h):
            v = out[i * 2]
            rgba[i * 4:i * 4 + 4] = bytes((v, v, v, out[i * 2 + 1]))
    return w, h, rgba


def encode_png_rgb(path: str, w: int, h: int, rgb: bytes) -> None:
    """Write a minimal 8-bit RGB PNG (used for the cropped logo interim)."""
    def chunk(ctype: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(ctype + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + ctype + payload + struct.pack(">I", crc)

    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw += rgb[y * stride:(y + 1) * stride]
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + \
        chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def run_sips(args: list[str]) -> None:
    if shutil.which("sips") is None:
        raise RuntimeError("sips (macOS) is required to resample Cheater artwork")
    subprocess.run(["sips", *args], check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def write_cri(path: str, w: int, h: int, argb: list[int]) -> None:
    with open(path, "wb") as f:
        f.write(b"CRI1")
        f.write(struct.pack("<III", w, h, 0))
        f.write(struct.pack(f"<{w * h}I", *argb))


def make_wallpaper(src: str, tmp: str, out: str) -> None:
    src_png = os.path.join(tmp, "wallpaper_src.png")
    resize_png = os.path.join(tmp, "wallpaper_resized.png")
    crop_png = os.path.join(tmp, "wallpaper_crop.png")
    shutil.copyfile(src, src_png)
    sw, sh, _ = decode_png(src_png)
    new_w = round(sw * WALLPAPER_H / sh)
    run_sips(["-z", str(WALLPAPER_H), str(new_w), src_png, "--out", resize_png])
    run_sips(["-c", str(WALLPAPER_H), str(WALLPAPER_W), resize_png, "--out", crop_png])
    w, h, rgba = decode_png(crop_png)
    if (w, h) != (WALLPAPER_W, WALLPAPER_H):
        raise RuntimeError(f"wallpaper ended up {w}x{h}, expected {WALLPAPER_W}x{WALLPAPER_H}")
    n = w * h
    argb = [0] * n
    for i in range(n):
        j = i * 4
        argb[i] = 0xFF000000 | (rgba[j] << 16) | (rgba[j + 1] << 8) | rgba[j + 2]
    write_cri(out, w, h, argb)
    print(f"  wallpaper.cri  {w}x{h}  {n * 4 + 16} bytes  (from {os.path.basename(src)})")


def crop_logo(src: str, tmp: str) -> tuple[str, int, int]:
    """Resize the logo to 900px wide, crop the black margins and keep RGB."""
    small = os.path.join(tmp, "logo_small.png")
    shutil.copyfile(src, os.path.join(tmp, "logo_src.png"))
    run_sips(["-Z", "900", os.path.join(tmp, "logo_src.png"), "--out", small])
    w, h, rgba = decode_png(small)
    minx, miny, maxx, maxy = w, h, -1, -1
    for y in range(h):
        row = y * w * 4
        for x in range(w):
            j = row + x * 4
            if rgba[j] > 24 or rgba[j + 1] > 24 or rgba[j + 2] > 24:
                if x < minx:
                    minx = x
                if x > maxx:
                    maxx = x
                if y < miny:
                    miny = y
                if y > maxy:
                    maxy = y
    if maxx < minx:
        raise RuntimeError("logo image is entirely black")
    pad = 6
    minx = max(0, minx - pad)
    miny = max(0, miny - pad)
    maxx = min(w - 1, maxx + pad)
    maxy = min(h - 1, maxy + pad)
    cw, ch = maxx - minx + 1, maxy - miny + 1
    rgb = bytearray(cw * ch * 3)
    for y in range(ch):
        for x in range(cw):
            sj = ((miny + y) * w + (minx + x)) * 4
            dj = (y * cw + x) * 3
            rgb[dj:dj + 3] = rgba[sj:sj + 3]
    crop_path = os.path.join(tmp, "logo_crop.png")
    encode_png_rgb(crop_path, cw, ch, bytes(rgb))
    return crop_path, cw, ch


def make_logo(target_w: int, crop_path: str, cw: int, ch: int, tmp: str, out: str) -> None:
    target_h = max(1, round(target_w * ch / cw))
    resized = os.path.join(tmp, f"logo_{target_w}.png")
    run_sips(["-z", str(target_h), str(target_w), crop_path, "--out", resized])
    w, h, rgba = decode_png(resized)
    if (w, h) != (target_w, target_h):
        raise RuntimeError(f"logo ended up {w}x{h}, expected {target_w}x{target_h}")
    # The source artwork is a white mark on black; convert luminance to alpha
    # so it can be composited in white or Cheater orange over any surface.
    n = w * h
    argb = [0] * n
    for i in range(n):
        j = i * 4
        lum = max(rgba[j], rgba[j + 1], rgba[j + 2])
        if lum > 0:
            a = lum * 255 // 248
            if a > 255:
                a = 255
        else:
            a = 0
        argb[i] = (a << 24) | 0x00FFFFFF
    write_cri(out, w, h, argb)
    print(f"  {os.path.basename(out):<15} {w}x{h}  {n * 4 + 16} bytes")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=ROOT)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "assets"))
    ap.add_argument("--src-root", default=None,
                    help="alternative source tree containing assets/")
    args = ap.parse_args()
    src_root = args.src_root or args.root
    out_dir = args.out
    os.makedirs(out_dir, exist_ok=True)
    print("Generating Velocity assets (CRI1)")
    with tempfile.TemporaryDirectory(prefix="cheater-assets-") as tmp:
        wallpaper = os.path.join(src_root, WALLPAPER_SRC)
        logo = os.path.join(src_root, LOGO_SRC)
        if not os.path.isfile(wallpaper) or not os.path.isfile(logo):
            print("error: source artwork missing under assets/", file=sys.stderr)
            return 1
        make_wallpaper(wallpaper, tmp, os.path.join(out_dir, "wallpaper.cri"))
        crop_path, cw, ch = crop_logo(logo, tmp)
        for tw in LOGO_WIDTHS:
            name = "logo.cri" if tw == LOGO_WIDTHS[0] else f"logo-{tw}.cri"
            make_logo(tw, crop_path, cw, ch, tmp, os.path.join(out_dir, name))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

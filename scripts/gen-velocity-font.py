#!/usr/bin/env python3
"""Bake existing OFL-licensed Inter glyphs into an allocation-free C atlas."""
from pathlib import Path
import sys
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]

def main():
    path = Path(sys.argv[1])
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w') as out:
        out.write('/* Generated from assets/fonts/Inter.ttf (SIL OFL). */\n')
        for size in (14, 18, 30):
            font = ImageFont.truetype(str(ROOT / 'assets/fonts/Inter.ttf'), size)
            # Fixed cell with room for descenders; per-glyph advance remains proportional.
            width, height = size + 3, size + 9
            out.write(f'static const unsigned char atlas_{size}[95][{width * height}] = {{\n')
            advances = []
            for code in range(32, 127):
                ch = chr(code)
                # Align lowercase and uppercase on a common baseline.
                image = Image.new('L', (width, height))
                ImageDraw.Draw(image).text((1, size + 1), ch, font=font, fill=255, anchor='ls')
                out.write(' {' + ','.join(map(str, image.getdata())) + '},\n')
                advances.append(max(4, round(font.getlength(ch))))
            out.write('};\n')
            out.write(f'static const unsigned char advance_{size}[95] = {{' + ','.join(map(str, advances)) + '};\n')
            out.write(f'static const Font font_{size} = {{{width}, {height}, &atlas_{size}[0][0], advance_{size}}};\n')

if __name__ == '__main__':
    main()

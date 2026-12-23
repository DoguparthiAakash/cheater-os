/* Glyph-atlas tables emitted by scripts/font2atlas.m (build/graphics/
 * velocity_font.c) for the bundled OFL Inter UI font, plus the legacy 8x16
 * bitmap font used for non-ASCII fallback and the terminal. */
#ifndef CHEATER_FONT_ATLAS_H
#define CHEATER_FONT_ATLAS_H

#include <cheater/types.h>

typedef struct {
    unsigned char advance;  /* pen advance in pixels */
    signed char left;       /* bitmap left edge relative to pen */
    unsigned char top;      /* bitmap top row relative to line-box top */
    unsigned char w;        /* coverage bitmap width */
    unsigned char h;        /* coverage bitmap height */
    unsigned short offset;  /* offset into the atlas pixel blob */
} cgfx_glyph;

#define CGFX_UI_GLYPH_FIRST 32
#define CGFX_UI_GLYPH_LAST 126
#define CGFX_UI_GLYPH_COUNT (CGFX_UI_GLYPH_LAST - CGFX_UI_GLYPH_FIRST + 1)

typedef struct {
    int line_height;        /* line box height in pixels */
    int baseline;           /* baseline from line-box top in pixels */
    int glyph_count;        /* 95: ASCII 32..126 */
    const cgfx_glyph *glyphs;
    const unsigned char *pixels; /* 8-bit coverage */
} cgfx_font_atlas;

/* Index 0 = scale 1 (16 px line), index 1 = scale 2 (32 px line). */
extern const cgfx_font_atlas cgfx_ui_fonts[2];

#endif

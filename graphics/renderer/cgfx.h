/* Cheater Graphics (cgfx): independent software 2D renderer for Cheater OS.
 *
 * Pixels are 32-bit 0x00RRGGBB values stored little-endian (memory order
 * B,G,R,X), matching the /dev/fb0 framebuffer convention.  Images loaded from
 * CRI files carry 0xAARRGGBB pixels (straight alpha in the top byte).
 */
#ifndef CHEATER_CGFX_H
#define CHEATER_CGFX_H

#include <cheater/types.h>
#include <cheater/string.h>

typedef struct cgfx_canvas {
    cheater_uint32_t *px;
    int w;
    int h;
    int stride; /* in pixels */
} cgfx_canvas;

typedef struct cgfx_image {
    cheater_uint32_t *px; /* 0xAARRGGBB */
    int w;
    int h;
} cgfx_image;

#define CGFX_RGB(r, g, b) \
    ((cheater_uint32_t)(((r) & 0xff) << 16 | ((g) & 0xff) << 8 | ((b) & 0xff)))

/* Cheater OS visual identity palette */
#define CGFX_ORANGE      0xF26B1D
#define CGFX_ORANGE_HI   0xFF8A3D
#define CGFX_EMBER       0xC2410C
#define CGFX_INK         0x111318
#define CGFX_GRAPHITE    0x1C1F26
#define CGFX_PANEL       0x22262F
#define CGFX_BORDER      0x343A46
#define CGFX_CLOUD       0xF5F2EC
#define CGFX_SAND        0xD9CFC1
#define CGFX_MUTED       0x8A8F98
#define CGFX_TERM_BG     0x0E1015
#define CGFX_TERM_FG     0xE8E6E3

void cgfx_init(cgfx_canvas *c, cheater_uint32_t *px, int w, int h, int stride);

void cgfx_clear(cgfx_canvas *c, cheater_uint32_t color);
void cgfx_fill(cgfx_canvas *c, int x, int y, int w, int h, cheater_uint32_t color);
void cgfx_blend(cgfx_canvas *c, int x, int y, int w, int h,
                cheater_uint32_t color, int alpha);
void cgfx_pixel(cgfx_canvas *c, int x, int y, cheater_uint32_t color);
void cgfx_blend_pixel(cgfx_canvas *c, int x, int y, cheater_uint32_t color, int alpha);

void cgfx_fill_rounded(cgfx_canvas *c, int x, int y, int w, int h, int r,
                       cheater_uint32_t color);
void cgfx_blend_rounded(cgfx_canvas *c, int x, int y, int w, int h, int r,
                        cheater_uint32_t color, int alpha);
void cgfx_stroke_rounded(cgfx_canvas *c, int x, int y, int w, int h, int r,
                         int thickness, cheater_uint32_t color, int alpha);
void cgfx_shadow(cgfx_canvas *c, int x, int y, int w, int h, int r,
                 int spread, int alpha);
void cgfx_vgradient(cgfx_canvas *c, int x, int y, int w, int h,
                    cheater_uint32_t top, cheater_uint32_t bottom);
void cgfx_vgradient_alpha(cgfx_canvas *c, int x, int y, int w, int h,
                          cheater_uint32_t top, cheater_uint32_t bottom, int alpha);
void cgfx_circle(cgfx_canvas *c, int cx, int cy, int r, cheater_uint32_t color);
void cgfx_circle_alpha(cgfx_canvas *c, int cx, int cy, int r,
                       cheater_uint32_t color, int alpha);
void cgfx_ring(cgfx_canvas *c, int cx, int cy, int r, int thickness,
               cheater_uint32_t color);
void cgfx_line(cgfx_canvas *c, int x0, int y0, int x1, int y1,
               cheater_uint32_t color);
void cgfx_line_alpha(cgfx_canvas *c, int x0, int y0, int x1, int y1,
                     cheater_uint32_t color, int alpha);

void cgfx_text(cgfx_canvas *c, int x, int y, const char *s,
               cheater_uint32_t color, int scale);
void cgfx_text_alpha(cgfx_canvas *c, int x, int y, const char *s,
                     cheater_uint32_t color, int scale, int alpha);
void cgfx_text_n(cgfx_canvas *c, int x, int y, const char *s, int n,
                 cheater_uint32_t color, int scale);
void cgfx_text_clip(cgfx_canvas *c, int x, int y, int clipx, int clipw,
                    const char *s, cheater_uint32_t color, int scale);
void cgfx_text_center(cgfx_canvas *c, int cx, int y, const char *s,
                      cheater_uint32_t color, int scale);
int cgfx_text_width(const char *s, int scale);
/* Fixed 8x16 bitmap-face variants for the terminal and other grid text. */
void cgfx_mono_text(cgfx_canvas *c, int x, int y, const char *s,
                    cheater_uint32_t color, int scale);
void cgfx_mono_text_alpha(cgfx_canvas *c, int x, int y, const char *s,
                          cheater_uint32_t color, int scale, int alpha);
void cgfx_mono_text_clip(cgfx_canvas *c, int x, int y, int clipx, int clipw,
                         const char *s, cheater_uint32_t color, int scale);
int cgfx_mono_width(const char *s, int scale);
void cgfx_fmt_long(char *buf, long v);
void cgfx_fmt_2digit(char *buf, int v);

void cgfx_draw_image(cgfx_canvas *c, const cgfx_image *img,
                     int dx, int dy, int dw, int dh, int alpha);
/* Draw with the image's alpha but replace RGB with tint (0 keeps original). */
void cgfx_draw_image_tint(cgfx_canvas *c, const cgfx_image *img,
                          int dx, int dy, int dw, int dh, int alpha,
                          cheater_uint32_t tint);
int cgfx_load_cri(const char *path, cheater_uint32_t *storage, int max_pixels,
                  cgfx_image *out);

#endif

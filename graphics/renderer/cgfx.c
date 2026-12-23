/* Cheater Graphics (cgfx): CPU-only 2D renderer for Velocity. */
#include "cgfx.h"
#include <cheater/syscall.h>
#include "../fonts/iso_font.h"
#include "../fonts/font_atlas.h"

/* Exact rounding division by 255 for 0..65025 without an integer divide. */
static inline cheater_uint32_t
div255(cheater_uint32_t x)
{
    x += 128;
    return (x + (x >> 8)) >> 8;
}

static inline cheater_uint32_t
blend_rgb(cheater_uint32_t dst, cheater_uint32_t src, int a)
{
    cheater_uint32_t ua, ia, r, g, b;

    if (a <= 0) {
        return dst;
    }
    if (a >= 255) {
        return src & 0x00ffffffU;
    }
    ua = (cheater_uint32_t)a;
    ia = 255U - ua;
    r = div255(((src >> 16) & 255U) * ua + ((dst >> 16) & 255U) * ia);
    g = div255(((src >> 8) & 255U) * ua + ((dst >> 8) & 255U) * ia);
    b = div255((src & 255U) * ua + (dst & 255U) * ia);
    return (r << 16) | (g << 8) | b;
}

void
cgfx_init(cgfx_canvas *c, cheater_uint32_t *px, int w, int h, int stride)
{
    c->px = px;
    c->w = w;
    c->h = h;
    c->stride = stride;
}

void
cgfx_clear(cgfx_canvas *c, cheater_uint32_t color)
{
    cgfx_fill(c, 0, 0, c->w, c->h, color);
}

void
cgfx_pixel(cgfx_canvas *c, int x, int y, cheater_uint32_t color)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h) {
        return;
    }
    c->px[y * c->stride + x] = color & 0x00ffffffU;
}

void
cgfx_blend_pixel(cgfx_canvas *c, int x, int y, cheater_uint32_t color, int alpha)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || alpha <= 0) {
        return;
    }
    cheater_uint32_t *p = &c->px[y * c->stride + x];
    *p = blend_rgb(*p, color, alpha > 255 ? 255 : alpha);
}

void
cgfx_fill(cgfx_canvas *c, int x, int y, int w, int h, cheater_uint32_t color)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;
    cheater_uint32_t rgb = color & 0x00ffffffU;

    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    for (int py = y0; py < y1; py++) {
        cheater_uint32_t *row = c->px + py * c->stride;
        for (int px = x0; px < x1; px++) {
            row[px] = rgb;
        }
    }
}

void
cgfx_blend(cgfx_canvas *c, int x, int y, int w, int h,
           cheater_uint32_t color, int alpha)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;

    if (x1 <= x0 || y1 <= y0 || alpha <= 0) {
        return;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    if (alpha == 255) {
        cgfx_fill(c, x, y, w, h, color);
        return;
    }
    cheater_uint32_t rgb = color & 0x00ffffffU;
    for (int py = y0; py < y1; py++) {
        cheater_uint32_t *row = c->px + py * c->stride;
        for (int px = x0; px < x1; px++) {
            row[px] = blend_rgb(row[px], rgb, alpha);
        }
    }
}

/* Row inset of a rounded rectangle: first pixel column from each edge that
 * lies inside the shape on row ry (relative to the rectangle's top). */
static int
rr_row_inset(int ry, int w, int h, int r)
{
    int dy, lim;

    if (r <= 0 || w <= 0 || h <= 0) {
        return 0;
    }
    if (r > w / 2) {
        r = w / 2;
    }
    if (r > h / 2) {
        r = h / 2;
    }
    if (r <= 0 || (ry >= r && ry < h - r)) {
        return 0;
    }
    if (ry < r) {
        dy = 2 * r - (2 * ry + 1);
    } else {
        dy = (2 * ry + 1) - 2 * (h - r);
    }
    lim = 4 * r * r - dy * dy;
    for (int px = 0; px < r; px++) {
        int dx = 2 * r - (2 * px + 1);
        if (dx * dx <= lim) {
            return px;
        }
    }
    return r;
}

/* Half-open horizontal span [lo, hi) of a rounded rect on absolute row py. */
static int
rounded_span(int x, int y, int w, int h, int r, int py, int *lo, int *hi)
{
    int inset;

    if (w <= 0 || h <= 0 || py < y || py >= y + h) {
        return 0;
    }
    inset = rr_row_inset(py - y, w, h, r);
    *lo = x + inset;
    *hi = x + w - inset;
    return *hi > *lo;
}

static inline void
blend_run(cheater_uint32_t *row, int x0, int x1, cheater_uint32_t rgb,
          int alpha)
{
    for (int px = x0; px < x1; px++) {
        row[px] = blend_rgb(row[px], rgb, alpha);
    }
}

void
cgfx_fill_rounded(cgfx_canvas *c, int x, int y, int w, int h, int r,
                  cheater_uint32_t color)
{
    int y0 = y < 0 ? 0 : y;
    int y1 = y + h > c->h ? c->h : y + h;
    cheater_uint32_t rgb = color & 0x00ffffffU;

    if (w <= 0 || h <= 0 || y1 <= y0) {
        return;
    }
    for (int py = y0; py < y1; py++) {
        int lo, hi;
        if (!rounded_span(x, y, w, h, r, py, &lo, &hi)) {
            continue;
        }
        if (lo < 0) {
            lo = 0;
        }
        if (hi > c->w) {
            hi = c->w;
        }
        cheater_uint32_t *row = c->px + py * c->stride;
        for (int px = lo; px < hi; px++) {
            row[px] = rgb;
        }
    }
}

void
cgfx_blend_rounded(cgfx_canvas *c, int x, int y, int w, int h, int r,
                   cheater_uint32_t color, int alpha)
{
    int y0, y1;
    cheater_uint32_t rgb;

    if (w <= 0 || h <= 0 || alpha <= 0) {
        return;
    }
    if (alpha >= 255) {
        cgfx_fill_rounded(c, x, y, w, h, r, color);
        return;
    }
    rgb = color & 0x00ffffffU;
    y0 = y < 0 ? 0 : y;
    y1 = y + h > c->h ? c->h : y + h;
    for (int py = y0; py < y1; py++) {
        int lo, hi;
        if (!rounded_span(x, y, w, h, r, py, &lo, &hi)) {
            continue;
        }
        if (lo < 0) {
            lo = 0;
        }
        if (hi > c->w) {
            hi = c->w;
        }
        if (hi > lo) {
            blend_run(c->px + py * c->stride, lo, hi, rgb, alpha);
        }
    }
}

void
cgfx_stroke_rounded(cgfx_canvas *c, int x, int y, int w, int h, int r,
                    int thickness, cheater_uint32_t color, int alpha)
{
    int y0, y1, iw, ih, ir;
    cheater_uint32_t rgb;

    if (w <= 0 || h <= 0 || thickness <= 0 || alpha <= 0) {
        return;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    rgb = color & 0x00ffffffU;
    y0 = y < 0 ? 0 : y;
    y1 = y + h > c->h ? c->h : y + h;
    iw = w - 2 * thickness;
    ih = h - 2 * thickness;
    ir = r - thickness;
    for (int py = y0; py < y1; py++) {
        int olo, ohi, ilo = 0, ihi = 0;
        if (!rounded_span(x, y, w, h, r, py, &olo, &ohi)) {
            continue;
        }
        int has_inner = rounded_span(x + thickness, y + thickness,
                                     iw, ih, ir, py, &ilo, &ihi);
        if (!has_inner) {
            ilo = ihi = olo; /* force whole outer span */
            if (ilo < 0) {
                ilo = 0;
            }
        }
        if (olo < 0) {
            olo = 0;
        }
        if (ohi > c->w) {
            ohi = c->w;
        }
        if (ilo > ohi) {
            ilo = ohi;
        }
        if (ihi < olo) {
            ihi = olo;
        }
        cheater_uint32_t *row = c->px + py * c->stride;
        if (has_inner) {
            if (ilo > olo) {
                blend_run(row, olo, ilo, rgb, alpha);
            }
            if (ohi > ihi) {
                blend_run(row, ihi, ohi, rgb, alpha);
            }
        } else if (ohi > olo) {
            blend_run(row, olo, ohi, rgb, alpha);
        }
    }
}

/* Soft drop shadow.  Instead of repainting every expanded layer over the
 * whole shape (O(spread * area)), paint each nested ring once with the
 * combined alpha it would receive from the layers that reach it.  The
 * interior of the element is left untouched: callers draw their opaque or
 * translucent element over the shadow. */
void
cgfx_shadow(cgfx_canvas *c, int x, int y, int w, int h, int r,
            int spread, int alpha)
{
    int layers = spread;
    int a, k;

    if (layers < 1 || w <= 0 || h <= 0 || alpha <= 0) {
        return;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    a = alpha / layers;
    if (a < 1) {
        a = 1;
    }
    for (k = spread; k >= 1; k--) {
        int count = spread - k + 1;
        int rem = 255;
        int eff;
        int ox = x - k, oy = y - k + 2;
        int ow = w + 2 * k, oh = h + 2 * k, orad = r + k;
        int ix = x - (k - 1), iy = y - (k - 1) + 2;
        int iw = w + 2 * (k - 1), ih = h + 2 * (k - 1);
        int irad = r + (k - 1);
        int py0 = oy < 0 ? 0 : oy;
        int py1 = oy + oh > c->h ? c->h : oy + oh;

        for (int j = 0; j < count; j++) {
            rem = (int)div255((cheater_uint32_t)rem * (255 - a));
        }
        eff = 255 - rem;
        if (eff <= 0) {
            continue;
        }
        for (int py = py0; py < py1; py++) {
            int olo, ohi, ilo = 0, ihi = 0;
            if (!rounded_span(ox, oy, ow, oh, orad, py, &olo, &ohi)) {
                continue;
            }
            int has_inner = rounded_span(ix, iy, iw, ih, irad, py,
                                         &ilo, &ihi);
            cheater_uint32_t *row = c->px + py * c->stride;
            if (olo < 0) {
                olo = 0;
            }
            if (ohi > c->w) {
                ohi = c->w;
            }
            if (ohi <= olo) {
                continue;
            }
            if (has_inner) {
                if (ilo > olo) {
                    int e = ilo < ohi ? ilo : ohi;
                    blend_run(row, olo, e, 0, eff);
                }
                if (ihi < ohi) {
                    int s = ihi > olo ? ihi : olo;
                    blend_run(row, s, ohi, 0, eff);
                }
            } else {
                blend_run(row, olo, ohi, 0, eff);
            }
        }
    }
}

void
cgfx_vgradient(cgfx_canvas *c, int x, int y, int w, int h,
               cheater_uint32_t top, cheater_uint32_t bottom)
{
    cgfx_vgradient_alpha(c, x, y, w, h, top, bottom, 255);
}

void
cgfx_vgradient_alpha(cgfx_canvas *c, int x, int y, int w, int h,
                     cheater_uint32_t top, cheater_uint32_t bottom, int alpha)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > c->w ? c->w : x + w;
    int y1 = y + h > c->h ? c->h : y + h;

    if (x1 <= x0 || y1 <= y0 || h <= 0 || alpha <= 0) {
        return;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    for (int py = y0; py < y1; py++) {
        int t = py - y;
        int r = (int)(top >> 16 & 255) + (((int)(bottom >> 16 & 255) -
                (int)(top >> 16 & 255)) * t) / (h > 1 ? h - 1 : 1);
        int g = (int)(top >> 8 & 255) + (((int)(bottom >> 8 & 255) -
                (int)(top >> 8 & 255)) * t) / (h > 1 ? h - 1 : 1);
        int b = (int)(top & 255) + (((int)(bottom & 255) -
                (int)(top & 255)) * t) / (h > 1 ? h - 1 : 1);
        cheater_uint32_t rgb = ((cheater_uint32_t)r << 16) |
                               ((cheater_uint32_t)g << 8) | (cheater_uint32_t)b;
        cheater_uint32_t *row = c->px + py * c->stride;
        if (alpha == 255) {
            for (int px = x0; px < x1; px++) {
                row[px] = rgb;
            }
        } else {
            for (int px = x0; px < x1; px++) {
                row[px] = blend_rgb(row[px], rgb, alpha);
            }
        }
    }
}

void
cgfx_circle(cgfx_canvas *c, int cx, int cy, int r, cheater_uint32_t color)
{
    cgfx_circle_alpha(c, cx, cy, r, color, 255);
}

void
cgfx_circle_alpha(cgfx_canvas *c, int cx, int cy, int r,
                  cheater_uint32_t color, int alpha)
{
    int r2 = r * r;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (dx * dx + dy * dy <= r2) {
                cgfx_blend_pixel(c, cx + dx, cy + dy, color, alpha);
            }
        }
    }
}

void
cgfx_ring(cgfx_canvas *c, int cx, int cy, int r, int thickness,
          cheater_uint32_t color)
{
    int ro2 = r * r;
    int ri = r - thickness;
    int ri2 = ri > 0 ? ri * ri : -1;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            int d2 = dx * dx + dy * dy;
            if (d2 <= ro2 && d2 > ri2) {
                cgfx_pixel(c, cx + dx, cy + dy, color);
            }
        }
    }
}

void
cgfx_line(cgfx_canvas *c, int x0, int y0, int x1, int y1, cheater_uint32_t color)
{
    cgfx_line_alpha(c, x0, y0, x1, y1, color, 255);
}

void
cgfx_line_alpha(cgfx_canvas *c, int x0, int y0, int x1, int y1,
                cheater_uint32_t color, int alpha)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int sx = x0 < x1 ? 1 : -1;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx - dy;

    for (;;) {
        cgfx_blend_pixel(c, x0, y0, color, alpha);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* ---- text: Inter UI atlas (from the bundled OFL font) and 8x16 mono ---- */

static void
bitmap_glyph_draw(cgfx_canvas *c, int gx, int y, unsigned char ch,
                  cheater_uint32_t color, int scale, int alpha,
                  int clipx, int clip_end, int use_clip)
{
    const unsigned char *glyph = &cheater_font8x16[ch * CHEATER_FONT_H];

    for (int row = 0; row < CHEATER_FONT_H; row++) {
        unsigned char bits = glyph[row];
        if (!bits) {
            continue;
        }
        for (int col = 0; col < CHEATER_FONT_W; col++) {
            if (!(bits & (1u << col))) {
                continue;
            }
            int bx = gx + col * scale;
            int by = y + row * scale;
            if (use_clip && (bx + scale <= clipx || bx >= clip_end)) {
                continue;
            }
            for (int sy = 0; sy < scale; sy++) {
                int py = by + sy;
                if (py < 0 || py >= c->h) {
                    continue;
                }
                for (int sx = 0; sx < scale; sx++) {
                    int px = bx + sx;
                    if (px < 0 || px >= c->w) {
                        continue;
                    }
                    if (use_clip && (px < clipx || px >= clip_end)) {
                        continue;
                    }
                    if (alpha >= 255) {
                        c->px[py * c->stride + px] = color & 0x00ffffffU;
                    } else {
                        cgfx_blend_pixel(c, px, py, color, alpha);
                    }
                }
            }
        }
    }
}

static void
ui_text_n(cgfx_canvas *c, int x, int y, const char *s, int n,
          cheater_uint32_t color, int scale, int alpha,
          int clipx, int clip_end, int use_clip)
{
    const cgfx_font_atlas *fa;
    int pen = x;

    if (n <= 0 || alpha <= 0) {
        return;
    }
    if (scale < 1) {
        scale = 1;
    }
    fa = &cgfx_ui_fonts[scale >= 2 ? 1 : 0];
    for (int i = 0; i < n && s[i]; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch >= CGFX_UI_GLYPH_FIRST && ch <= CGFX_UI_GLYPH_LAST) {
            const cgfx_glyph *g = &fa->glyphs[ch - CGFX_UI_GLYPH_FIRST];
            if (g->w && g->h) {
                int gx = pen + g->left;
                int gy = y + g->top;
                const unsigned char *src = fa->pixels + g->offset;
                for (int row = 0; row < g->h; row++) {
                    int py = gy + row;
                    const unsigned char *srow = src + row * g->w;
                    for (int col = 0; col < g->w; col++) {
                        unsigned char cov = srow[col];
                        int px;
                        if (!cov) {
                            continue;
                        }
                        px = gx + col;
                        if (use_clip && (px < clipx || px >= clip_end)) {
                            continue;
                        }
                        if (py < 0 || py >= c->h || px < 0 || px >= c->w) {
                            continue;
                        }
                        int eff = div255((cheater_uint32_t)alpha * cov);
                        if (eff >= 255) {
                            c->px[py * c->stride + px] = color & 0x00ffffffU;
                        } else if (eff > 0) {
                            cgfx_blend_pixel(c, px, py, color, eff);
                        }
                    }
                }
            }
            pen += g->advance;
        } else {
            bitmap_glyph_draw(c, pen, y, ch, color, scale, alpha,
                              clipx, clip_end, use_clip);
            pen += CHEATER_FONT_W * scale;
        }
    }
}

void
cgfx_text_n(cgfx_canvas *c, int x, int y, const char *s, int n,
            cheater_uint32_t color, int scale)
{
    ui_text_n(c, x, y, s, n, color, scale, 255, 0, c->w, 0);
}

void
cgfx_text(cgfx_canvas *c, int x, int y, const char *s,
          cheater_uint32_t color, int scale)
{
    cgfx_text_n(c, x, y, s, (int)cheater_strlen(s), color, scale);
}

void
cgfx_text_alpha(cgfx_canvas *c, int x, int y, const char *s,
                cheater_uint32_t color, int scale, int alpha)
{
    if (alpha > 255) {
        alpha = 255;
    }
    ui_text_n(c, x, y, s, (int)cheater_strlen(s), color, scale, alpha,
              0, c->w, 0);
}

void
cgfx_text_clip(cgfx_canvas *c, int x, int y, int clipx, int clipw,
               const char *s, cheater_uint32_t color, int scale)
{
    int clip_end = clipx + clipw;
    if (scale < 1) {
        scale = 1;
    }
    if (clipx < 0) {
        clipx = 0;
    }
    if (clip_end > c->w) {
        clip_end = c->w;
    }
    if (clip_end <= clipx) {
        return;
    }
    ui_text_n(c, x, y, s, (int)cheater_strlen(s), color, scale, 255,
              clipx, clip_end, 1);
}

void
cgfx_text_center(cgfx_canvas *c, int cx, int y, const char *s,
                 cheater_uint32_t color, int scale)
{
    int w = cgfx_text_width(s, scale);
    cgfx_text(c, cx - w / 2, y, s, color, scale);
}

int
cgfx_text_width(const char *s, int scale)
{
    const cgfx_font_atlas *fa;
    int w = 0;

    if (scale < 1) {
        scale = 1;
    }
    fa = &cgfx_ui_fonts[scale >= 2 ? 1 : 0];
    for (int i = 0; s[i]; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch >= CGFX_UI_GLYPH_FIRST && ch <= CGFX_UI_GLYPH_LAST) {
            w += fa->glyphs[ch - CGFX_UI_GLYPH_FIRST].advance;
        } else {
            w += CHEATER_FONT_W * scale;
        }
    }
    return w;
}

/* Terminal and other fixed-grid text keep the 8x16 bitmap face. */

void
cgfx_mono_text(cgfx_canvas *c, int x, int y, const char *s,
               cheater_uint32_t color, int scale)
{
    int n = (int)cheater_strlen(s);
    if (scale < 1) {
        scale = 1;
    }
    for (int i = 0; i < n; i++) {
        bitmap_glyph_draw(c, x + i * CHEATER_FONT_W * scale, y,
                          (unsigned char)s[i], color, scale, 255,
                          0, c->w, 0);
    }
}

void
cgfx_mono_text_alpha(cgfx_canvas *c, int x, int y, const char *s,
                     cheater_uint32_t color, int scale, int alpha)
{
    int n = (int)cheater_strlen(s);
    if (alpha > 255) {
        alpha = 255;
    }
    if (scale < 1) {
        scale = 1;
    }
    for (int i = 0; i < n; i++) {
        bitmap_glyph_draw(c, x + i * CHEATER_FONT_W * scale, y,
                          (unsigned char)s[i], color, scale, alpha,
                          0, c->w, 0);
    }
}

void
cgfx_mono_text_clip(cgfx_canvas *c, int x, int y, int clipx, int clipw,
                    const char *s, cheater_uint32_t color, int scale)
{
    int n = (int)cheater_strlen(s);
    int clip_end = clipx + clipw;

    if (scale < 1) {
        scale = 1;
    }
    if (clipx < 0) {
        clipx = 0;
    }
    if (clip_end > c->w) {
        clip_end = c->w;
    }
    if (clip_end <= clipx) {
        return;
    }
    for (int i = 0; i < n; i++) {
        bitmap_glyph_draw(c, x + i * CHEATER_FONT_W * scale, y,
                          (unsigned char)s[i], color, scale, 255,
                          clipx, clip_end, 1);
    }
}

int
cgfx_mono_width(const char *s, int scale)
{
    if (scale < 1) {
        scale = 1;
    }
    return (int)cheater_strlen(s) * CHEATER_FONT_W * scale;
}

void
cgfx_fmt_long(char *buf, long v)
{
    cheater_itoa(v, buf, 10);
}

void
cgfx_fmt_2digit(char *buf, int v)
{
    if (v < 0) {
        v = 0;
    }
    if (v > 99) {
        v = 99;
    }
    buf[0] = (char)('0' + v / 10);
    buf[1] = (char)('0' + v % 10);
    buf[2] = '\0';
}

void
cgfx_draw_image_ex(cgfx_canvas *c, const cgfx_image *img,
                   int dx, int dy, int dw, int dh, int alpha,
                   cheater_uint32_t tint)
{
    if (!img || !img->px || img->w <= 0 || img->h <= 0 || dw <= 0 || dh <= 0) {
        return;
    }
    /* Clip destination rectangle to the canvas. */
    int dx0 = dx < 0 ? 0 : dx;
    int dy0 = dy < 0 ? 0 : dy;
    int dx1 = dx + dw > c->w ? c->w : dx + dw;
    int dy1 = dy + dh > c->h ? c->h : dy + dh;
    if (dx1 <= dx0 || dy1 <= dy0) {
        return;
    }
    if (alpha > 255) {
        alpha = 255;
    }
    if (dw == img->w && dh == img->h) {
        /* Unscaled fast path (used for the full-screen wallpaper). */
        for (int py = dy0; py < dy1; py++) {
            const cheater_uint32_t *srow = img->px + (py - dy) * img->w;
            cheater_uint32_t *drow = c->px + py * c->stride;
            for (int px = dx0; px < dx1; px++) {
                cheater_uint32_t sp = srow[px - dx];
                int a = (int)(sp >> 24);
                if (alpha < 255) {
                    a = (int)div255((cheater_uint32_t)a * (cheater_uint32_t)alpha);
                }
                if (a <= 0) {
                    continue;
                }
                if (tint) {
                    sp = tint;
                }
                if (a == 255) {
                    drow[px] = sp & 0x00ffffffU;
                } else {
                    drow[px] = blend_rgb(drow[px], sp, a);
                }
            }
        }
        return;
    }
    int sxstep = (img->w << 16) / dw;
    int systep = (img->h << 16) / dh;
    int sy0 = ((dy0 - dy) * systep);
    for (int py = dy0; py < dy1; py++) {
        int sy = sy0 >> 16;
        if (sy >= img->h) {
            sy = img->h - 1;
        }
        const cheater_uint32_t *srow = img->px + sy * img->w;
        cheater_uint32_t *drow = c->px + py * c->stride;
        int sx = ((dx0 - dx) * sxstep);
        for (int px = dx0; px < dx1; px++) {
            int sxi = sx >> 16;
            sx += sxstep;
            if (sxi >= img->w) {
                sxi = img->w - 1;
            }
            cheater_uint32_t sp = srow[sxi];
            int a = (int)(sp >> 24);
            if (alpha < 255) {
                a = (int)div255((cheater_uint32_t)a * (cheater_uint32_t)alpha);
            }
            if (a <= 0) {
                continue;
            }
            if (tint) {
                sp = tint;
            }
            drow[px] = blend_rgb(drow[px], sp, a);
        }
        sy0 += systep;
    }
}

void
cgfx_draw_image(cgfx_canvas *c, const cgfx_image *img,
                int dx, int dy, int dw, int dh, int alpha)
{
    cgfx_draw_image_ex(c, img, dx, dy, dw, dh, alpha, 0);
}

void
cgfx_draw_image_tint(cgfx_canvas *c, const cgfx_image *img,
                     int dx, int dy, int dw, int dh, int alpha,
                     cheater_uint32_t tint)
{
    cgfx_draw_image_ex(c, img, dx, dy, dw, dh, alpha, tint & 0x00ffffffU);
}

int
cgfx_load_cri(const char *path, cheater_uint32_t *storage, int max_pixels,
              cgfx_image *out)
{
    struct {
        char magic[4];
        cheater_uint32_t w;
        cheater_uint32_t h;
        cheater_uint32_t reserved;
    } hdr;
    int fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    int got = 0;

    if (fd < 0) {
        return -1;
    }
    if (cheater_read(fd, &hdr, sizeof(hdr)) != (long)sizeof(hdr)) {
        cheater_close(fd);
        return -2;
    }
    if (hdr.magic[0] != 'C' || hdr.magic[1] != 'R' ||
        hdr.magic[2] != 'I' || hdr.magic[3] != '1') {
        cheater_close(fd);
        return -3;
    }
    long pixels = (long)hdr.w * (long)hdr.h;
    if (hdr.w == 0 || hdr.h == 0 || pixels > max_pixels) {
        cheater_close(fd);
        return -4;
    }
    long want = pixels * 4;
    char *dst = (char *)storage;
    while (got < want) {
        long chunk = want - got;
        if (chunk > 65536) {
            chunk = 65536;
        }
        long n = cheater_read(fd, dst + got, (cheater_size_t)chunk);
        if (n <= 0) {
            break;
        }
        got += (int)n;
    }
    cheater_close(fd);
    if (got != want) {
        return -5;
    }
    out->px = storage;
    out->w = (int)hdr.w;
    out->h = (int)hdr.h;
    return 0;
}

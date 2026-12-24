/* Velocity compositor: draws the PureDarwin-derived desktop, windows and
 * cursor with cgfx on the software framebuffer.
 *
 * Layout constants, colours and the wallpaper gradients follow PureDarwin's
 * desktop (Dock/main.m, MenuBar, Finder/FinderView.m, Settings/SettingsView.m,
 * Terminal/TerminalView.m, DesktopPictures/gradients.js).  PureDarwin is
 * Copyright (c) 2026 The PureDarwin Project, MPL-2.0 OR BSD-2-Clause; the
 * adaptation for Cheater OS keeps the Cheater orange accent and substitutes
 * the 8x16 cgfx bitmap font for Inter.
 */
#include "velocity.h"

/* ---- palette (PureDarwin light values; Cheater orange accent) ---- */

#define COL_BG          0xF4F1EE
#define COL_SURFACE     0xFBFBFB
#define COL_PAPER       0xFFFFFF
#define COL_TEXT        0x1B1B1B
#define COL_TEXT2       0x6E6E6E
#define COL_TEXT3       0x8A8A8A
#define COL_LINE        0xE2E2E2
#define COL_HAIR        0xF0EBE6
#define COL_SIDEBAR     0xE8E6E6
#define COL_SIDEBAR_BR  0xD6D6D6
#define COL_TOOLBAR_LINE 0xDCD6D0
#define COL_BACK_BTN    0x555555
#define COL_BTN_DIS     0xC4C4C4
#define COL_CARD_RING   0x50321E /* used at alpha 0.1 */
#define COL_TERM_BG     0x1D1F21
#define COL_TERM_FG     0xD8D8D8
#define COL_TERM_DIM    0x8A8A8A

static cheater_uint32_t
gray(int v)
{
    if (v < 0) {
        v = 0;
    }
    if (v > 255) {
        v = 255;
    }
    return ((cheater_uint32_t)v << 16) | ((cheater_uint32_t)v << 8) |
           (cheater_uint32_t)v;
}

static cheater_uint32_t
rgba_mix(cheater_uint32_t a, cheater_uint32_t b, int t, int span)
{
    int ar = (int)((a >> 16) & 255), ag = (int)((a >> 8) & 255), ab = (int)(a & 255);
    int br = (int)((b >> 16) & 255), bg = (int)((b >> 8) & 255), bb = (int)(b & 255);
    if (span <= 0) {
        span = 1;
    }
    int r = ar + ((br - ar) * t) / span;
    int g = ag + ((bg - ag) * t) / span;
    int bl = ab + ((bb - ab) * t) / span;
    return ((cheater_uint32_t)r << 16) | ((cheater_uint32_t)g << 8) |
           (cheater_uint32_t)bl;
}

/* ---- text helpers: pure bold is a double strike (no bold bitmap font) ---- */

static void
text_bold(cgfx_canvas *c, int x, int y, const char *s,
          cheater_uint32_t color, int scale)
{
    cgfx_text(c, x, y, s, color, scale);
    cgfx_text(c, x + 1, y, s, color, scale);
}

static void
text_clip_bold(cgfx_canvas *c, int x, int y, int clipx, int clipw,
               const char *s, cheater_uint32_t color, int scale)
{
    cgfx_text_clip(c, x, y, clipx, clipw, s, color, scale);
    cgfx_text_clip(c, x + 1, y, clipx, clipw, s, color, scale);
}

static void
text_center_bold(cgfx_canvas *c, int cx, int y, const char *s,
                 cheater_uint32_t color, int scale)
{
    int w = cgfx_text_width(s, scale);
    text_bold(c, cx - w / 2, y, s, color, scale);
}

/* Fill a rectangle clipped to a window's rounded outline so content fills
 * (sidebars, status bars) never paint outside the rounded window frame. */
static void
fill_win_rect(cgfx_canvas *c, const vel_window *w, int x, int y, int ww,
              int hh, cheater_uint32_t color, int alpha)
{
    const int r = 10;
    int py0 = y < w->y ? w->y : y;
    int py1 = y + hh > w->y + w->h ? w->y + w->h : y + hh;
    int px0 = x < w->x ? w->x : x;
    int px1 = x + ww > w->x + w->w ? w->x + w->w : x + ww;

    if (px1 <= px0 || py1 <= py0 || alpha <= 0) {
        return;
    }
    for (int py = py0; py < py1; py++) {
        int ry = py - w->y;
        int inset = 0;
        if (ry < r) {
            int dy = 2 * r - (2 * ry + 1);
            int lim = 4 * r * r - dy * dy;
            for (int px = 0; px < r; px++) {
                int dx = 2 * r - (2 * px + 1);
                if (dx * dx <= lim) {
                    inset = px;
                    break;
                }
            }
        } else if (ry >= w->h - r) {
            int dy = (2 * ry + 1) - 2 * (w->h - r);
            int lim = 4 * r * r - dy * dy;
            for (int px = 0; px < r; px++) {
                int dx = 2 * r - (2 * px + 1);
                if (dx * dx <= lim) {
                    inset = px;
                    break;
                }
            }
        }
        int sx0 = w->x + inset;
        int sx1 = w->x + w->w - inset;
        if (sx0 < px0) {
            sx0 = px0;
        }
        if (sx1 > px1) {
            sx1 = px1;
        }
        if (sx1 <= sx0) {
            continue;
        }
        if (alpha >= 255) {
            cgfx_fill(c, sx0, py, sx1 - sx0, 1, color);
        } else {
            cgfx_blend(c, sx0, py, sx1 - sx0, 1, color, alpha);
        }
    }
}

/* ---- procedural desktop pictures -----------------------------------------
 * Port of PureDarwin DesktopPictures/gradients.js + render.py.  Layers are
 * listed top first; stops are [colour, position%].  Radial gradients have
 * radii as a percentage of the picture width/height and a centre as a
 * percentage of width/height; the presets only use 135 degree linear
 * gradients, which for CSS's box-diagonal projection simplify to
 * t = (x + y + 1) / (width + height) at pixel centres.  Stops interpolate
 * with premultiplied alpha and the first layer is composited on top.
 */

typedef struct {
    double t, r, g, b, a; /* straight alpha, channels 0..1 */
} wp_stop;

typedef struct {
    int radial;
    double rx, ry, atx, aty; /* percentages for radial layers */
    int n;
    wp_stop stops[5];
} wp_layer;

#define WPS(t_, r_, g_, b_, a_) \
    { (t_) / 100.0, (r_) / 255.0, (g_) / 255.0, (b_) / 255.0, (a_) }

static const wp_layer sunset_layers[] = {
    { 1, 120, 90, 18, 115, 3,
      { WPS(0, 240, 181, 131, 1), WPS(38, 240, 181, 131, 1), WPS(38.3, 0, 0, 0, 0) } },
    { 1, 80, 140, 108, 40, 3,
      { WPS(0, 223, 106, 106, 1), WPS(46, 223, 106, 106, 1), WPS(46.4, 0, 0, 0, 0) } },
    { 1, 90, 60, 70, 52, 3,
      { WPS(0, 255, 235, 230, 0.55), WPS(8, 255, 235, 230, 0.55), WPS(30, 0, 0, 0, 0) } },
    { 0, 0, 0, 0, 0, 4,
      { WPS(0, 224, 138, 92, 1), WPS(40, 231, 154, 108, 1),
        WPS(70, 226, 119, 122, 1), WPS(100, 212, 80, 79, 1) } },
};

static const wp_layer lagoon_layers[] = {
    { 1, 120, 90, 18, 115, 3,
      { WPS(0, 127, 211, 201, 1), WPS(38, 127, 211, 201, 1), WPS(38.3, 0, 0, 0, 0) } },
    { 1, 80, 140, 108, 40, 3,
      { WPS(0, 59, 111, 209, 1), WPS(46, 59, 111, 209, 1), WPS(46.4, 0, 0, 0, 0) } },
    { 0, 0, 0, 0, 0, 3,
      { WPS(0, 63, 167, 181, 1), WPS(50, 75, 154, 214, 1), WPS(100, 47, 79, 174, 1) } },
};

static const wp_layer dusk_layers[] = {
    { 1, 120, 90, 18, 115, 3,
      { WPS(0, 197, 138, 216, 1), WPS(38, 197, 138, 216, 1), WPS(38.3, 0, 0, 0, 0) } },
    { 1, 80, 140, 108, 40, 3,
      { WPS(0, 58, 42, 107, 1), WPS(46, 58, 42, 107, 1), WPS(46.4, 0, 0, 0, 0) } },
    { 0, 0, 0, 0, 0, 3,
      { WPS(0, 139, 95, 191, 1), WPS(50, 106, 74, 168, 1), WPS(100, 43, 31, 85, 1) } },
};

static const wp_layer graphite_layers[] = {
    { 1, 120, 90, 18, 115, 3,
      { WPS(0, 141, 143, 148, 1), WPS(38, 141, 143, 148, 1), WPS(38.3, 0, 0, 0, 0) } },
    { 1, 80, 140, 108, 40, 3,
      { WPS(0, 44, 46, 51, 1), WPS(46, 44, 46, 51, 1), WPS(46.4, 0, 0, 0, 0) } },
    { 0, 0, 0, 0, 0, 3,
      { WPS(0, 108, 111, 117, 1), WPS(50, 74, 77, 83, 1), WPS(100, 34, 36, 40, 1) } },
};

static const wp_layer *const wp_presets[VEL_WP_COUNT] = {
    sunset_layers, lagoon_layers, dusk_layers, graphite_layers
};
static const int wp_preset_counts[VEL_WP_COUNT] = {
    (int)(sizeof(sunset_layers) / sizeof(sunset_layers[0])),
    (int)(sizeof(lagoon_layers) / sizeof(lagoon_layers[0])),
    (int)(sizeof(dusk_layers) / sizeof(dusk_layers[0])),
    (int)(sizeof(graphite_layers) / sizeof(graphite_layers[0]))
};

const char *
vel_wallpaper_name(int preset)
{
    switch (preset) {
    case VEL_WP_LAGOON: return "Lagoon";
    case VEL_WP_DUSK: return "Dusk";
    case VEL_WP_GRAPHITE: return "Graphite";
    default: return "Sunset";
    }
}

static double
wp_sqrt(double x)
{
    double r;
    __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}

static void
wp_ramp(const wp_layer *l, double t, double out[4])
{
    const wp_stop *a, *b;
    double u;

    if (t <= l->stops[0].t) {
        a = b = &l->stops[0];
        u = 0.0;
    } else if (t >= l->stops[l->n - 1].t) {
        a = b = &l->stops[l->n - 1];
        u = 0.0;
    } else {
        int i = 1;
        while (i < l->n - 1 && t > l->stops[i].t) {
            i++;
        }
        a = &l->stops[i - 1];
        b = &l->stops[i];
        double dt = b->t - a->t;
        u = dt > 0.0 ? (t - a->t) / dt : 0.0;
    }
    double ar = a->a, br = b->a;
    double ap[4] = { a->r * ar, a->g * ar, a->b * ar, ar };
    double bp[4] = { b->r * br, b->g * br, b->b * br, br };
    for (int ch = 0; ch < 4; ch++) {
        out[ch] = ap[ch] + (bp[ch] - ap[ch]) * u;
    }
}

/* Evaluate one pixel of a preset (pixel index x, y in a w x h picture). */
static void
wp_eval(int preset, int x, int y, int w, int h, cheater_uint32_t *out)
{
    const wp_layer *layers = wp_presets[preset];
    int n = wp_preset_counts[preset];
    double acc[4] = { 0.0, 0.0, 0.0, 0.0 };

    if (preset < 0 || preset >= VEL_WP_COUNT) {
        layers = wp_presets[0];
        n = wp_preset_counts[0];
    }
    for (int li = n - 1; li >= 0; li--) {
        const wp_layer *l = &layers[li];
        double t;
        if (l->radial) {
            double rx = l->rx / 100.0 * (double)w;
            double ry = l->ry / 100.0 * (double)h;
            double cx = l->atx / 100.0 * (double)w;
            double cy = l->aty / 100.0 * (double)h;
            double dx = ((double)x + 0.5 - cx) / rx;
            double dy = ((double)y + 0.5 - cy) / ry;
            t = wp_sqrt(dx * dx + dy * dy);
        } else {
            /* 135 degree linear gradient over the box diagonal */
            t = ((double)x + (double)y + 1.0) / ((double)w + (double)h);
        }
        double src[4];
        wp_ramp(l, t, src);
        double inv = 1.0 - src[3];
        acc[0] = src[0] + acc[0] * inv;
        acc[1] = src[1] + acc[1] * inv;
        acc[2] = src[2] + acc[2] * inv;
        acc[3] = src[3] + acc[3] * inv;
    }
    int r = (int)(acc[0] * 255.0 + 0.5);
    int g = (int)(acc[1] * 255.0 + 0.5);
    int b = (int)(acc[2] * 255.0 + 0.5);
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    *out = ((cheater_uint32_t)r << 16) | ((cheater_uint32_t)g << 8) |
           (cheater_uint32_t)b;
}

void
vel_wallpaper_generate(velocity_state *s)
{
    int w = s->sw, h = s->sh;
    int preset = s->setting_wallpaper;

    if (preset < 0 || preset >= VEL_WP_COUNT) {
        preset = VEL_WP_SUNSET;
    }
    if (!s->wallpaper_buf || w <= 0 || h <= 0) {
        return;
    }
    for (int y = 0; y < h; y++) {
        cheater_uint32_t *row = s->wallpaper_buf + (long)y * w;
        for (int x = 0; x < w; x++) {
            wp_eval(preset, x, y, w, h, &row[x]);
        }
    }
    s->wallpaper_w = w;
    s->wallpaper_h = h;
    s->wallpaper_preset = preset;
}

/* Small cached thumbnails for the wallpaper picker (all four presets). */
#define WP_THUMB_W 160
#define WP_THUMB_H 96
static cheater_uint32_t wp_thumbs[VEL_WP_COUNT][WP_THUMB_W * WP_THUMB_H];
static int wp_thumbs_ready;

static void
ensure_wp_thumbs(void)
{
    if (wp_thumbs_ready) {
        return;
    }
    for (int p = 0; p < VEL_WP_COUNT; p++) {
        for (int y = 0; y < WP_THUMB_H; y++) {
            for (int x = 0; x < WP_THUMB_W; x++) {
                wp_eval(p, x, y, WP_THUMB_W, WP_THUMB_H,
                        &wp_thumbs[p][y * WP_THUMB_W + x]);
            }
        }
    }
    wp_thumbs_ready = 1;
}

/* Cover-sample a source picture (src, sw x sh) into a dw x dh rect. */
static void
draw_source_cover(cgfx_canvas *c, const cheater_uint32_t *src, int sw, int sh,
                  int dx, int dy, int dw, int dh)
{
    double sx, sy, sc, ox, oy;

    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) {
        return;
    }
    sx = (double)sw / (double)dw;
    sy = (double)sh / (double)dh;
    sc = sx > sy ? sx : sy;
    ox = ((double)sw - (double)dw * sc) / 2.0;
    oy = ((double)sh - (double)dh * sc) / 2.0;
    for (int y = 0; y < dh; y++) {
        int py = (int)(oy + (double)y * sc);
        if (py < 0) py = 0;
        if (py >= sh) py = sh - 1;
        for (int x = 0; x < dw; x++) {
            int px = (int)(ox + (double)x * sc);
            if (px < 0) px = 0;
            if (px >= sw) px = sw - 1;
            cgfx_pixel(c, dx + x, dy + y, src[(long)py * sw + px]);
        }
    }
}

static void
draw_wallpaper_cover(velocity_state *s, cgfx_canvas *c, int x, int y, int w, int h)
{
    if (!s->wallpaper_buf || s->wallpaper_w <= 0 || s->wallpaper_h <= 0) {
        cgfx_fill(c, x, y, w, h, 0x444444);
        return;
    }
    draw_source_cover(c, s->wallpaper_buf, s->wallpaper_w, s->wallpaper_h,
                      x, y, w, h);
}

static void
draw_thumb_cover(cgfx_canvas *c, int preset, int x, int y, int w, int h)
{
    ensure_wp_thumbs();
    if (preset < 0 || preset >= VEL_WP_COUNT) {
        preset = 0;
    }
    draw_source_cover(c, wp_thumbs[preset], WP_THUMB_W, WP_THUMB_H,
                      x, y, w, h);
}

/* ---- tiny controls ---- */

static void
draw_card(cgfx_canvas *c, int x, int y, int w, int h)
{
    /* hairline expanded 1px, offset y+0.5, rgba(80,50,30,.1), then surface */
    cgfx_blend_rounded(c, x - 1, y, w + 2, h + 2, 10, COL_CARD_RING, 26);
    cgfx_fill_rounded(c, x, y, w, h, 9, COL_SURFACE);
}

static void
draw_switch(cgfx_canvas *c, int x, int y, int on)
{
    cgfx_fill_rounded(c, x, y, 32, 19, 9, on ? CGFX_ORANGE : 0xD8D3CE);
    int kx = on ? x + 32 - 17 : x + 2;
    cgfx_blend_rounded(c, kx, y + 3, 16, 16, 8, 0x000000, 46);
    cgfx_fill_rounded(c, kx, y + 2, 15, 15, 7, 0xFFFFFF);
}

static void
draw_chevron(cgfx_canvas *c, int cx, int cy, int dir, cheater_uint32_t color,
             int alpha)
{
    /* PureDarwin: stroke ~1.8, (+2.5,-6) -> (-3.5,0) -> (+2.5,+6), mirrored */
    int x0 = cx + (dir < 0 ? 3 : -3);
    int x1 = cx + (dir < 0 ? -4 : 4);
    for (int t = 0; t < 2; t++) {
        cgfx_line_alpha(c, x0 + t, cy - 6, x1 + t, cy, color, alpha);
        cgfx_line_alpha(c, x1 + t, cy, x0 + t, cy + 6, color, alpha);
    }
}

static void
draw_capsule_button(cgfx_canvas *c, int x, int y, int w, int h,
                    const char *label, int primary, int hot)
{
    int tw = cgfx_text_width(label, 1);
    int tx = x + (w - tw) / 2;
    int ty = y + (h - 16) / 2;
    int r = h / 2;

    if (primary) {
        cgfx_fill_rounded(c, x, y, w, h, r, hot ? CGFX_ORANGE_HI : CGFX_ORANGE);
        cgfx_text(c, tx, ty, label, 0xFFFFFF, 1);
    } else {
        cgfx_blend_rounded(c, x, y, w, h, r, 0xFFFFFF, hot ? 248 : 230);
        cgfx_stroke_rounded(c, x, y, w, h, r, 1,
                            hot ? CGFX_ORANGE : 0x000000, hot ? 255 : 46);
        cgfx_text(c, tx, ty, label, COL_TEXT, 1);
    }
}

/* ---- desktop layer ---- */

static void
draw_about_tile(cgfx_canvas *c, const velocity_state *s, int x, int y, int w, int h)
{
    cgfx_fill_rounded(c, x, y, w, h, w * 11 / 48, CGFX_ORANGE);
    cgfx_blend_rounded(c, x + 1, y + 1, w - 2, h / 3, w * 11 / 48,
                       0xFFFFFF, 28);
    if (s->logo_top.px) {
        int lw = w - w / 5;
        int lh = lw * s->logo_top.h / s->logo_top.w;
        if (lh < 1) {
            lh = 1;
        }
        cgfx_draw_image_tint(c, &s->logo_top, x + (w - lw) / 2,
                             y + (h - lh) / 2, lw, lh, 255, 0xFFFFFF);
    }
}

static void
render_desktop_icons(velocity_state *s, cgfx_canvas *c)
{
    static const char *const labels[VEL_DESK_ICONS] = {
        "Computer", "Terminal", "Cheater OS"
    };

    if (!s->setting_icons) {
        return;
    }
    for (int i = 0; i < VEL_DESK_ICONS; i++) {
        vel_rect tile, cell;
        vel_desktop_tile_rect(s, i, &tile);
        vel_desktop_cell_rect(s, i, &cell);

        if (i == 0) {
            if (s->icon_volume64.px) {
                cgfx_draw_image(c, &s->icon_volume64, tile.x, tile.y,
                                tile.w, tile.h, 255);
            }
        } else if (i == 1) {
            if (s->icon_terminal64.px) {
                cgfx_draw_image(c, &s->icon_terminal64, tile.x, tile.y,
                                tile.w, tile.h, 255);
            }
        } else {
            draw_about_tile(c, s, tile.x, tile.y, tile.w, tile.h);
        }

        int tw = cgfx_text_width(labels[i], 1);
        int lx = cell.x + (cell.w - tw) / 2;
        int ly = cell.y + 4 + VEL_DESK_ICON + 4;
        cgfx_text_alpha(c, lx, ly + 1, labels[i], 0x000000, 1, 190);
        cgfx_text_alpha(c, lx, ly, labels[i], 0xFFFFFF, 1, 255);
    }
}

/* ---- menu bar ---- */

static const char *
app_name_for_kind(vel_win_kind kind)
{
    switch (kind) {
    case VEL_WIN_WELCOME: return "Welcome";
    case VEL_WIN_TERMINAL: return "Terminal";
    case VEL_WIN_FILES: return "Files";
    case VEL_WIN_SETTINGS: return "Settings";
    case VEL_WIN_ABOUT: return "About";
    default: return "Desktop";
    }
}

static void
draw_battery(cgfx_canvas *c, int x, int y, cheater_uint32_t color)
{
    /* 16x16 slot; battery body 15x9 with a 2px nub */
    cgfx_stroke_rounded(c, x, y + 4, 14, 9, 2, 1, color, 210);
    cgfx_blend(c, x + 14, y + 6, 2, 4, color, 210);
    cgfx_fill_rounded(c, x + 2, y + 6, 8, 5, 1, color);
}

static void
render_menubar(velocity_state *s, cgfx_canvas *c)
{
    const int h = VEL_MENUBAR_H;
    char timebuf[24];
    const char *app = "Desktop";
    const char *titles[2];
    int x;

    /* calibrated white(.965,.941,.925) at alpha .72 over the wallpaper */
    cgfx_blend(c, 0, 0, s->sw, h, 0xF6F0EC, 184);
    cgfx_blend(c, 0, h - 1, s->sw, 1, 0xE3DDD9, 255);

    /* Cheater mark in the 28px logo slot (PureDarwin uses a 16px beak) */
    if (s->logo_top.px) {
        int lw = 26;
        int lh = lw * s->logo_top.h / s->logo_top.w;
        if (lh < 1) {
            lh = 1;
        }
        cgfx_draw_image_tint(c, &s->logo_top, 5, (h - lh) / 2, lw, lh,
                             255, CGFX_ORANGE);
    }

    if (s->active_win >= 0 && s->wins[s->active_win].open) {
        app = app_name_for_kind(s->wins[s->active_win].kind);
    }
    titles[0] = "Velocity";
    titles[1] = app;
    x = 4 + 28 + 2;
    for (int i = 0; i < 2; i++) {
        int tw = cgfx_text_width(titles[i], 1);
        int item_w = tw + 2 * 9;
        if (i == 0) {
            text_bold(c, x + 9, (h - 16) / 2, titles[i], 0x1A1A1A, 1);
        } else {
            cgfx_text(c, x + 9, (h - 16) / 2, titles[i], 0x1A1A1A, 1);
        }
        x += item_w;
    }

    vel_format_time(s->now_sec, s->setting_clock24, timebuf, sizeof(timebuf));
    int clock_w = cgfx_text_width(timebuf, 1);
    int clock_x = s->sw - 9 - clock_w;
    cgfx_text(c, clock_x, (h - 16) / 2, timebuf, 0x1A1A1A, 1);

    /* status items drawn right-to-left: search, battery, wifi, volume */
    int ix = clock_x;
    cheater_uint32_t ink = 0x1A1A1A;
    ix -= 16 + 2 * 9;
    if (s->icon_menu_search16.px) {
        cgfx_draw_image_tint(c, &s->icon_menu_search16, ix + 9, (h - 16) / 2,
                             16, 16, 235, ink);
    }
    ix -= 16 + 2 * 9;
    draw_battery(c, ix + 9, (h - 16) / 2, ink);
    ix -= 16 + 2 * 9;
    if (s->icon_menu_wifi16.px) {
        cgfx_draw_image_tint(c, &s->icon_menu_wifi16, ix + 9, (h - 16) / 2,
                             16, 16, 235, ink);
    }
    ix -= 16 + 2 * 9;
    if (s->icon_menu_volume16.px) {
        cgfx_draw_image_tint(c, &s->icon_menu_volume16, ix + 9, (h - 16) / 2,
                             16, 16, 235, ink);
    }
}

/* ---- dock ---- */

static void
render_dock(velocity_state *s, cgfx_canvas *c)
{
    static const char *const names[VEL_DOCK_APPS] = {
        "Files", "Terminal", "Settings", "About"
    };
    vel_rect bar;
    int hover = vel_dock_at(s, s->mouse_x, s->mouse_y);

    vel_dock_rect(s, &bar);

    /* 8 rounded shadow layers, black .018 each, offset down 4px */
    for (int i = 0; i < 8; i++) {
        cgfx_blend_rounded(c, bar.x - i - 1, bar.y - i - 1 + 4,
                           bar.w + 2 * (i + 1), bar.h + 2 * (i + 1),
                           VEL_DOCK_BAR_R + i, 0x000000, 5);
    }
    cgfx_blend_rounded(c, bar.x, bar.y, bar.w, bar.h, VEL_DOCK_BAR_R,
                       0xFFFFFF, 102);
    cgfx_blend_rounded(c, bar.x + 1, bar.y + 1, bar.w - 2, bar.h - 2,
                       VEL_DOCK_BAR_R - 1, 0xFFFFFF, 71);

    for (int p = 0; p < VEL_DOCK_ITEMS; p++) {
        vel_rect item, draw;
        vel_dock_item_rect(s, p, &item);
        if (vel_dock_item_is_sep(p)) {
            int sx = item.x + item.w / 2;
            int sy = bar.y + bar.h * 15 / 100;
            int sh = bar.h * 70 / 100;
            cgfx_blend(c, sx, sy, 1, sh, 0x000000, 38);
            continue;
        }
        int app = p < 3 ? p : 3;
        int hot = (hover == app);
        draw = item;
        if (hot) {
            /* magnify 12% (6% at each side) and lift 6px */
            draw.x -= 3;
            draw.y -= 6;
            draw.w += 6;
            draw.h += 6;
        }
        if (app == 0 && s->icon_files48.px) {
            cgfx_draw_image(c, &s->icon_files48, draw.x, draw.y, draw.w,
                            draw.h, 255);
        } else if (app == 1 && s->icon_terminal48.px) {
            cgfx_draw_image(c, &s->icon_terminal48, draw.x, draw.y, draw.w,
                            draw.h, 255);
        } else if (app == 2 && s->icon_settings48.px) {
            cgfx_draw_image(c, &s->icon_settings48, draw.x, draw.y, draw.w,
                            draw.h, 255);
        } else {
            draw_about_tile(c, s, draw.x, draw.y, draw.w, draw.h);
        }

        if (vel_win_find(s, vel_dock_kind(app)) >= 0) {
            /* 4x4 running dot: (midX - 2, minY - 5), white alpha .65 */
            cgfx_blend_rounded(c, item.x + item.w / 2 - 2, item.y - 5, 4, 4,
                               2, 0xFFFFFF, 166);
        }
    }

    if (hover >= 0) {
        const char *label = names[hover];
        vel_rect item;
        vel_dock_item_rect(s, vel_dock_pos_for_app(hover), &item);
        int tw = cgfx_text_width(label, 1);
        int bw = tw + 26;
        int bh = 30;
        int bx = item.x + item.w / 2 - bw / 2;
        int by = bar.y - 2 - bh;
        if (bx < 4) {
            bx = 4;
        }
        if (bx + bw > s->sw - 4) {
            bx = s->sw - 4 - bw;
        }
        /* shadow black .06, white 0.94 at alpha .92, dark text */
        cgfx_blend_rounded(c, bx, by - 1, bw, bh, 6, 0x000000, 15);
        cgfx_blend_rounded(c, bx, by, bw, bh, 5, 0xFFFFFF, 235);
        cgfx_text(c, bx + 13, by + 7, label, 0x1A1A1A, 1);
    }
}

/* ---- window chrome ---- */

static void
window_title(const vel_window *w, char *buf, int cap)
{
    switch (w->kind) {
    case VEL_WIN_WELCOME:
        cheater_strncpy(buf, "Welcome to Cheater OS", (cheater_size_t)cap);
        break;
    case VEL_WIN_TERMINAL:
        cheater_strncpy(buf, "Terminal - csh-cheater", (cheater_size_t)cap);
        break;
    case VEL_WIN_FILES:
        cheater_strncpy(buf, "Files", (cheater_size_t)cap);
        break;
    case VEL_WIN_SETTINGS:
        cheater_strncpy(buf, "Settings", (cheater_size_t)cap);
        break;
    case VEL_WIN_ABOUT:
        cheater_strncpy(buf, "About Cheater OS", (cheater_size_t)cap);
        break;
    default:
        buf[0] = '\0';
        break;
    }
}

static int
window_is_dark(vel_win_kind kind)
{
    return kind == VEL_WIN_TERMINAL;
}

static cheater_uint32_t
window_base_color(vel_win_kind kind)
{
    switch (kind) {
    case VEL_WIN_TERMINAL: return COL_TERM_BG;
    case VEL_WIN_FILES: return COL_PAPER;
    default: return COL_BG;
    }
}

static void
render_window_frame(velocity_state *s, vel_window *w, int idx,
                    cgfx_canvas *c, int focused)
{
    char title[64];
    int dark = window_is_dark(w->kind);
    cheater_uint32_t base = window_base_color(w->kind);
    cheater_uint32_t top_col, bot_col, line_col, title_col;

    (void)idx;

    cgfx_shadow(c, w->x, w->y, w->w, w->h, 10, focused ? 8 : 6,
                focused ? 90 : 60);
    cgfx_fill_rounded(c, w->x, w->y, w->w, w->h, 10, base);

    if (dark) {
        top_col = focused ? 0x303236 : 0x27292C;
        bot_col = focused ? 0x2A2C2F : 0x232528;
        line_col = 0x17191B;
        title_col = focused ? COL_TERM_FG : 0x8A8A8A;
    } else {
        top_col = focused ? 0xFAF8F6 : 0xECE9E6;
        bot_col = focused ? 0xEDEAE6 : 0xECE9E6;
        line_col = 0xD8D3CE;
        title_col = focused ? COL_TEXT : 0x8A8A8A;
    }

    /* Rounded top, square bottom: fill a rounded cap then per-row gradient. */
    cgfx_fill_rounded(c, w->x, w->y, w->w, 20, 10, top_col);
    for (int row = 10; row < VEL_TITLEBAR_H; row++) {
        cheater_uint32_t col = rgba_mix(top_col, bot_col, row - 10,
                                        VEL_TITLEBAR_H - 1 - 10);
        cgfx_fill(c, w->x, w->y + row, w->w, 1, col);
    }
    cgfx_fill(c, w->x, w->y + VEL_TITLEBAR_H - 1, w->w, 1, line_col);

    /* Traffic lights */
    {
        int cy = w->y + VEL_TITLEBAR_H / 2;
        cheater_uint32_t cr, cyel, cg;
        if (focused) {
            cr = 0xFF5F57;
            cyel = 0xFEBC2E;
            cg = 0x28C840;
        } else {
            cr = cyel = cg = dark ? 0x4A4D52 : 0xC9C6C2;
        }
        cgfx_circle(c, w->x + 22, cy, 6, cr);
        cgfx_circle(c, w->x + 46, cy, 6, cyel);
        cgfx_circle(c, w->x + 70, cy, 6, cg);
        /* Lucide glyphs inside the traffic lights (window controls). */
        cheater_uint32_t gr, gyel, gg;
        if (focused) {
            gr = 0x5A120D;
            gyel = 0x5E3A00;
            gg = 0x0D4A15;
        } else if (dark) {
            gr = gyel = gg = 0x2A2C2F;
        } else {
            gr = gyel = gg = 0x9B9895;
        }
        if (s->icon_window_close12.px) {
            cgfx_draw_image_tint(c, &s->icon_window_close12,
                                 w->x + 22 - 6, cy - 6, 12, 12, 255, gr);
        }
        if (s->icon_window_minimize12.px) {
            cgfx_draw_image_tint(c, &s->icon_window_minimize12,
                                 w->x + 46 - 6, cy - 6, 12, 12, 255, gyel);
        }
        if (s->icon_window_zoom12.px) {
            cgfx_draw_image_tint(c, &s->icon_window_zoom12,
                                 w->x + 70 - 6, cy - 6, 12, 12, 255, gg);
        }
    }

    window_title(w, title, sizeof(title));
    {
        int tw = cgfx_text_width(title, 1);
        int ty = w->y + (VEL_TITLEBAR_H - 16) / 2;
        if (tw <= w->w - 180) {
            text_center_bold(c, w->x + w->w / 2, ty, title, title_col, 1);
        } else {
            text_clip_bold(c, w->x + 90, ty, w->x + 90, w->w - 180, title,
                           title_col, 1);
        }
    }
}

/* ---- Welcome app ---- */

static const char *
welcome_value(int i, char *display_val, int cap)
{
    switch (i) {
    case 0: return "XNU 8020.140.41";
    case 1: return "x86_64 UEFI - QEMU q35";
    case 2:
        cheater_strncpy(display_val, "1280 x 800 - 32-bit XRGB",
                        (cheater_size_t)cap);
        return display_val;
    default: return "Velocity 0.1 - cgfx software renderer";
    }
}

static void
render_welcome(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    static const char *const labels[4] = {
        "Kernel", "Platform", "Display", "Desktop"
    };
    int bx = w->x, by = w->y, cw = w->w;
    int cy = by + VEL_TITLEBAR_H;
    int card_x = bx + 28;
    int card_w = cw - 56;
    int card_y = cy + 158;
    int card_h = 4 * 24 + 12;
    char num_w[16], num_h[16], disp[64];

    cheater_itoa(s->sw, num_w, 10);
    cheater_itoa(s->sh, num_h, 10);
    cheater_strcpy(disp, num_w);
    cheater_strcat(disp, " x ");
    cheater_strcat(disp, num_h);
    cheater_strcat(disp, " - 32-bit XRGB");

    if (s->logo_small.px) {
        int lw = 220;
        int lh = lw * s->logo_small.h / s->logo_small.w;
        cgfx_draw_image_tint(c, &s->logo_small, bx + (cw - lw) / 2, cy + 14,
                             lw, lh, 255, CGFX_ORANGE);
    }
    text_center_bold(c, bx + cw / 2, cy + 86, "Cheater OS", COL_TEXT, 2);
    text_center_bold(c, bx + cw / 2, cy + 126, "Engineered for Speed.",
                     CGFX_ORANGE, 1);

    draw_card(c, card_x, card_y, card_w, card_h);
    for (int i = 0; i < 4; i++) {
        int ry = card_y + 6 + i * 24;
        const char *val = welcome_value(i, disp, sizeof(disp));
        cgfx_text(c, card_x + 14, ry, labels[i], COL_TEXT3, 1);
        cgfx_text_clip(c, card_x + 110, ry, card_x + 110,
                       card_w - 110 - 12, val, COL_TEXT, 1);
        if (i > 0) {
            cgfx_blend(c, card_x + 12, ry - 4, card_w - 24, 1, COL_HAIR, 255);
        }
    }

    static const char *const btn_text[3] = {
        "Open Terminal", "About Cheater OS", "Files"
    };
    for (int b = 0; b < 3; b++) {
        vel_rect r;
        vel_welcome_button_rect(w, b, &r);
        int gx = bx + r.x, gy = by + r.y;
        int hot = (s->mouse_x >= gx && s->mouse_x < gx + r.w &&
                   s->mouse_y >= gy && s->mouse_y < gy + r.h);
        draw_capsule_button(c, gx, gy, r.w, r.h, btn_text[b], b == 0, hot);
    }
}

/* ---- Terminal app ---- */

static cheater_uint32_t
term_line_color(unsigned char style)
{
    switch (style) {
    case VEL_LINE_PROMPT: return CGFX_ORANGE_HI;
    case VEL_LINE_ACCENT: return 0xFFA36B;
    case VEL_LINE_MUTED: return COL_TERM_DIM;
    case VEL_LINE_ERROR: return 0xFF7A6E;
    default: return COL_TERM_FG;
    }
}

static void
render_terminal(velocity_state *s, vel_window *w, cgfx_canvas *c,
                int focused)
{
    int bx = w->x;
    int by = w->y;
    int left = bx + 12;
    int right = bx + w->w - 12;
    int input_y = by + w->h - 24;
    int first_y = by + VEL_TITLEBAR_H + 10;
    int rows = (input_y - 6 - first_y) / 16;
    int start;

    (void)s;
    if (rows < 1) {
        rows = 1;
    }
    start = w->term_line_count - rows;
    if (start < 0) {
        start = 0;
    }
    for (int i = start; i < w->term_line_count; i++) {
        int row = i - start;
        int ty = first_y + row * 16;
        if (ty + 16 > input_y - 4) {
            break;
        }
        cgfx_mono_text_clip(c, left, ty, left, right - left, w->term_lines[i],
                            term_line_color(w->term_style[i]), 1);
    }

    cgfx_blend(c, left, input_y - 5, right - left, 1, 0xFFFFFF, 18);
    cgfx_mono_text(c, left, input_y, VEL_TERM_PROMPT, CGFX_ORANGE_HI, 1);
    int text_x = left + VEL_TERM_PROMPT_LEN * 8;
    cgfx_mono_text(c, text_x, input_y, w->term_input, COL_TERM_FG, 1);
    int cursor_x = text_x + w->term_input_len * 8;
    if (focused) {
        cgfx_fill(c, cursor_x, input_y + 1, 8, 15, CGFX_ORANGE);
    } else {
        cgfx_stroke_rounded(c, cursor_x, input_y + 1, 8, 15, 1, 1,
                            CGFX_ORANGE, 200);
    }
}

/* ---- Files app (PureDarwin Finder layout) ---- */

static const char *const files_sidebar_labels[5] = {
    "Root", "System", "Programs", "Utilities", "Velocity"
};
static const char *const files_sidebar_dirs[5] = {
    "/", "/etc", "/bin", "/usr/bin", "/usr/share/velocity"
};

static void
fit_label(char *out, int cap, const char *s, int max_px)
{
    int maxc = max_px / 8;
    int n = (int)cheater_strlen(s);
    int o = 0;

    if (maxc < 0) {
        maxc = 0;
    }
    if (maxc > cap - 1) {
        maxc = cap - 1;
    }
    if (n <= maxc) {
        cheater_strncpy(out, s, (cheater_size_t)cap);
        out[cap - 1] = '\0';
        return;
    }
    if (maxc >= 2) {
        for (; o < maxc - 2; o++) {
            out[o] = s[o];
        }
        out[o++] = '.';
        out[o++] = '.';
    } else {
        for (; o < maxc; o++) {
            out[o] = s[o];
        }
    }
    out[o] = '\0';
}

static void
draw_doc_page(cgfx_canvas *c, int x, int y, const char *name)
{
    char ext[6];
    int n = 0;
    const char *dot = CHEATER_NULL;

    for (const char *p = name; *p; p++) {
        if (*p == '.') {
            dot = p;
        }
    }
    if (dot && dot[1]) {
        for (const char *p = dot + 1; *p && n < 4; p++) {
            ext[n++] = *p;
        }
    }
    ext[n] = '\0';

    /* page 48x56 centred in the 64px icon box */
    cgfx_fill_rounded(c, x + 8, y + 4, 48, 56, 2, 0xC8C8C8);
    cgfx_fill_rounded(c, x + 9, y + 5, 46, 54, 1, 0xFAFAFA);
    if (n > 0) {
        int tw = n * 8;
        text_bold(c, x + 8 + 24 - tw / 2, y + 4 + 56 - 8 - 16, ext,
                  0x777777, 1);
    }
}

static void
render_files(velocity_state *s, vel_window *w, cgfx_canvas *c, int focused)
{
    int bx = w->x, by = w->y, cw = w->w, ch = w->h;
    int cy = by + VEL_TITLEBAR_H;
    int content_h = ch - VEL_TITLEBAR_H;
    int mainx = bx + vel_files_main_x(w);
    int sidebar_w = VEL_FILES_SIDEBAR_W;

    /* Sidebar (clipped to the window's rounded frame) */
    fill_win_rect(c, w, bx, cy, sidebar_w, content_h, COL_SIDEBAR, 255);
    fill_win_rect(c, w, bx + sidebar_w, cy, 1, content_h, COL_SIDEBAR_BR,
                  255);
    text_bold(c, bx + 16, cy + 10, "PLACES", COL_TEXT3, 1);
    for (int i = 0; i < 5; i++) {
        vel_rect r;
        vel_files_sidebar_rect(w, i, &r);
        int gx = bx + r.x, gy = by + r.y;
        int selected = cheater_strcmp(w->files_dir, files_sidebar_dirs[i]) == 0;
        if (selected) {
            cgfx_blend_rounded(c, gx, gy, r.w, r.h, 6, 0x000000, 26);
        }
        if (i == 0) {
            if (s->icon_volume16.px) {
                cgfx_draw_image_tint(c, &s->icon_volume16, gx + 8, gy + 3,
                                     16, 16, 255, COL_TEXT2);
            }
        } else if (s->icon_folder16.px) {
            cgfx_draw_image_tint(c, &s->icon_folder16, gx + 8, gy + 3,
                                 16, 16, 255, COL_TEXT2);
        }
        cgfx_text(c, gx + 31, gy + 3, files_sidebar_labels[i], COL_TEXT, 1);
    }

    /* Toolbar */
    for (int row = 0; row < VEL_FILES_TB_H; row++) {
        int v = focused ? 0xF9 - (8 * row) / (VEL_FILES_TB_H - 1) : 0xF6;
        cgfx_fill(c, mainx, cy + row, bx + cw - mainx - 1, 1, gray(v));
    }
    cgfx_fill(c, mainx, cy + VEL_FILES_TB_H, bx + cw - mainx - 1, 1,
              COL_LINE);

    {
        vel_rect back, fwd;
        vel_files_back_rect(w, &back);
        vel_files_forward_rect(w, &fwd);
        int can_back = w->files_dir[1] != '\0';
        int gx = bx + back.x, gy = by + back.y;
        draw_chevron(c, gx + back.w / 2, gy + back.h / 2, -1,
                     can_back ? COL_BACK_BTN : COL_BTN_DIS, 255);
        gx = bx + fwd.x;
        gy = by + fwd.y;
        draw_chevron(c, gx + fwd.w / 2, gy + fwd.h / 2, 1, COL_BTN_DIS, 255);

        const char *title = w->files_dir[1] == '\0' ? "Cheater OS" : w->files_dir;
        int tx = bx + back.x + 32 + 26 + 10;
        int ty = by + back.y + (24 - 16) / 2;
        int clipw = bx + cw - 12 - tx;
        if (clipw > 0) {
            text_clip_bold(c, tx, ty, tx, clipw, title, COL_TEXT, 1);
        }
    }

    /* Grid */
    {
        int parent = vel_files_parent_shown(w);
        int capacity = vel_files_capacity(w);
        int total = w->files_count + (parent ? 1 : 0);
        if (total > capacity) {
            total = capacity;
        }
        for (int slot = 0; slot < total; slot++) {
            vel_rect cell, icon;
            int is_parent = parent && slot == 0;
            int idx = slot - (parent ? 1 : 0);
            int selected = !is_parent && idx == w->files_selected;

            vel_files_cell_rect(w, slot, &cell);
            vel_files_icon_rect(w, slot, &icon);
            int gx = bx + cell.x, gy = by + cell.y;
            int ix = bx + icon.x, iy = by + icon.y;

            if (selected) {
                cgfx_blend_rounded(c, ix - 4, iy - 4, VEL_FILES_ICON + 8,
                                   VEL_FILES_ICON + 8, 6, 0x000000, 20);
            }
            if (is_parent) {
                if (s->icon_folder64.px) {
                    cgfx_draw_image(c, &s->icon_folder64, ix, iy, 64, 64,
                                    255);
                }
            } else if (idx >= 0 && idx < w->files_count) {
                if (w->files_is_dir[idx]) {
                    if (s->icon_folder64.px) {
                        cgfx_draw_image(c, &s->icon_folder64, ix, iy, 64, 64,
                                        255);
                    }
                } else {
                    draw_doc_page(c, ix, iy, w->files_entries[idx]);
                }
            }

            char shown[VEL_FILES_NAME_LEN + 4];
            const char *raw = is_parent ? ".." : w->files_entries[idx];
            fit_label(shown, (int)sizeof(shown), raw, cell.w - 4);
            const char *label = shown;
            int tw = cgfx_text_width(label, 1);
            int pill_w = tw + 10;
            if (pill_w > cell.w - 4) {
                pill_w = cell.w - 4;
            }
            int pill_x = gx + (cell.w - pill_w) / 2;
            int pill_y = gy + 4 + VEL_FILES_ICON + 4;
            if (selected) {
                cgfx_fill_rounded(c, pill_x, pill_y, pill_w, 18, 4,
                                  CGFX_ORANGE);
            }
            int tx = gx + (cell.w - tw) / 2;
            cgfx_text_clip(c, tx, pill_y + 1, gx + 2, cell.w - 4, label,
                           selected ? 0xFFFFFF : COL_TEXT, 1);
        }
        if (w->files_count == 0 && !parent) {
            cgfx_text(c, mainx + 24, by + vel_files_grid_top(w) + 24,
                      "(empty)", COL_TEXT3, 1);
        }
    }

    /* Status bar */
    {
        int top = by + ch - VEL_FILES_STATUS_H;
        int area_w = bx + cw - mainx;
        const char *status = w->files_status[0] ? w->files_status : "Ready";
        int tw = cgfx_text_width(status, 1);
        int tx;
        fill_win_rect(c, w, mainx, top, area_w - 1, 1, COL_LINE, 255);
        fill_win_rect(c, w, mainx, top + 1, area_w - 1,
                      VEL_FILES_STATUS_H - 1, 0xFBFBFB, 255);
        if (tw <= area_w - 16) {
            tx = mainx + (area_w - tw) / 2;
        } else {
            tx = mainx + 8;
        }
        cgfx_text_clip(c, tx, top + (VEL_FILES_STATUS_H - 16) / 2, mainx + 4,
                       area_w - 12, status, 0x777777, 1);
    }
}

/* ---- Settings app (PureDarwin SettingsView layout) ---- */

static const char *const settings_pane_names[3] = {
    "Settings", "Appearance", "Desktop & Wallpaper"
};

static void
render_settings_banner(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    int bx = w->x, cw = w->w;
    int y = w->y + VEL_TITLEBAR_H + 39;
    int h = VEL_SET_BANNER_H;

    draw_wallpaper_cover(s, c, bx, y, cw, h);
    cgfx_blend(c, bx, y, cw, h, 0x000000, 41);

    if (s->logo_top.px) {
        int lw = 64;
        int lh = lw * s->logo_top.h / s->logo_top.w;
        if (lh < 1) {
            lh = 1;
        }
        /* white mark, 56px tall slot equivalent: logo is 64x18 here */
        cgfx_draw_image_tint(c, &s->logo_top, bx + 26, y + (h - lh) / 2, lw,
                             lh, 255, 0xFFFFFF);
    }
    if (s->logo_small.px) {
        int fw = 200;
        int fh = fw * s->logo_small.h / s->logo_small.w;
        cgfx_draw_image_tint(c, &s->logo_small, bx + cw - 10 - fw, y + 10,
                             fw, fh, 36, 0xFFFFFF);
    }

    int tx = bx + 26 + 64 + 16;
    text_bold(c, tx, y + 16, "Cheater OS 0.1.0", 0xFFFFFF, 2);
    cgfx_text_alpha(c, tx, y + 54,
                    "XNU 8020.140.41 - x86_64 - QEMU q35 - development",
                    0xFFFFFF, 1, 235);
    {
        const char *host = "cheater - root";
        int hw = cgfx_text_width(host, 1);
        int pw = hw + 18;
        cgfx_blend_rounded(c, tx, y + 76, pw, 22, 11, 0xFFFFFF, 46);
        cgfx_text(c, tx + 9, y + 79, host, 0xFFFFFF, 1);
    }
}

static void
render_settings_switch_rows(velocity_state *s, vel_window *w, cgfx_canvas *c,
                            int card_x, int card_y, int card_w, int card_h)
{
    static const char *const labels[3] = {
        "Dim picture", "Desktop icons", "24-hour clock"
    };
    static const char *const descs[3] = {
        "Darken the wallpaper behind windows",
        "Show shortcuts on the desktop",
        "Show the clock as 00:00 - 23:59"
    };
    int values[3];

    values[0] = s->setting_dim;
    values[1] = s->setting_icons;
    values[2] = s->setting_clock24;

    draw_card(c, card_x, card_y, card_w, card_h);
    for (int row = 0; row < 3; row++) {
        vel_rect r;
        int row_y;
        if (w->settings_pane == VEL_SET_PANE_HOME) {
            row_y = w->y + VEL_TITLEBAR_H + 319 + row * VEL_SET_ROW_SUB;
        } else {
            row_y = w->y + VEL_TITLEBAR_H + 104 + row * VEL_SET_ROW_SUB;
        }
        (void)r;
        if (row > 0) {
            cgfx_blend(c, card_x + 12, row_y - 1, card_w - 24, 1,
                       COL_HAIR, 255);
        }
        cgfx_text(c, card_x + 12, row_y + 8, labels[row], COL_TEXT, 1);
        cgfx_text(c, card_x + 12, row_y + 24, descs[row], COL_TEXT3, 1);
        draw_switch(c, card_x + card_w - 12 - 32,
                    row_y + (VEL_SET_ROW_SUB - 19) / 2, values[row]);
    }
}

static void
render_settings(velocity_state *s, vel_window *w, cgfx_canvas *c, int focused)
{
    int bx = w->x, by = w->y, cw = w->w;
    int cy = by + VEL_TITLEBAR_H;
    int inner_w = cw - 2 * VEL_SET_PAD;
    int card_x = bx + VEL_SET_PAD;
    int card_w = inner_w;

    /* Toolbar */
    for (int row = 0; row < VEL_SET_TB_H; row++) {
        int v = focused ? 0xF7 - (10 * row) / (VEL_SET_TB_H - 1) : 0xF3;
        cgfx_fill(c, bx, cy + row, cw, 1, gray(v));
    }
    cgfx_fill(c, bx, cy + VEL_SET_TB_H, cw, 1, COL_TOOLBAR_LINE);

    /* Back chevron */
    {
        vel_rect back;
        vel_settings_back_rect(w, &back);
        int gx = bx + back.x, gy = by + back.y;
        int enabled = w->settings_pane != VEL_SET_PANE_HOME;
        draw_chevron(c, gx + back.w / 2, gy + back.h / 2, -1,
                     enabled ? COL_BACK_BTN : COL_BTN_DIS, 255);
    }
    /* Breadcrumbs: Back.maxX + 8 */
    {
        int sx = bx + 84 + 24 + 8;
        int sy = cy + (VEL_SET_TB_H - 16) / 2;
        int pane = w->settings_pane;
        text_bold(c, sx, sy, "Settings",
                  pane == VEL_SET_PANE_HOME ? COL_TEXT : 0x8A7D72, 1);
        if (pane != VEL_SET_PANE_HOME) {
            int cx = sx + cgfx_text_width("Settings", 1) + 10;
            draw_chevron(c, cx + 2, cy + VEL_SET_TB_H / 2, 1, 0xB9AEA4, 255);
            text_clip_bold(c, cx + 16, sy, cx + 16,
                           bx + cw - 190 - 10 - (cx + 16),
                           settings_pane_names[pane], COL_TEXT, 1);
        }
    }
    /* Search field (visual only) */
    {
        int sx = bx + cw - 10 - 180;
        int sy = cy + (VEL_SET_TB_H - 24) / 2;
        cgfx_blend_rounded(c, sx, sy, 180, 24, 6, 0xFFFFFF, 230);
        cgfx_stroke_rounded(c, sx - 1, sy - 1, 182, 26, 7, 1, 0x000000, 26);
        if (s->icon_menu_search16.px) {
            cgfx_draw_image_tint(c, &s->icon_menu_search16, sx + 7, sy + 6,
                                 12, 12, 200, COL_TEXT3);
        }
        cgfx_text_clip(c, sx + 26, sy + 4, sx + 26, 180 - 10 - 26,
                       "Search settings", COL_TEXT3, 1);
    }

    if (w->settings_pane == VEL_SET_PANE_HOME) {
        render_settings_banner(s, w, c);

        /* Section: Appearance & Desktop */
        text_bold(c, bx + VEL_SET_PAD + 2, cy + 171,
                  "APPEARANCE & DESKTOP", 0x9A8B7E, 1);
        cgfx_text(c, bx + VEL_SET_PAD, cy + 191,
                  "Choose the theme and what the desktop shows.", COL_TEXT2, 1);

        {
            static const char *const t_title[3] = {
                "Appearance", "Desktop", "About"
            };
            static const char *const t_sub[3] = {
                "Theme & dock", "Wallpaper", "Version info"
            };
            const cgfx_image *icons[3];
            icons[0] = &s->pref_display30;
            icons[1] = &s->pref_locale30;
            icons[2] = &s->pref_software30;
            for (int i = 0; i < 3; i++) {
                vel_rect r;
                vel_settings_tile_rect(w, i, &r);
                int gx = bx + r.x, gy = by + r.y;
                draw_card(c, gx, gy, r.w, r.h);
                if (icons[i]->px) {
                    cgfx_draw_image_tint(c, icons[i], gx + 12, gy + 15,
                                         30, 30, 255, CGFX_ORANGE);
                }
                text_bold(c, gx + 52, gy + 14, t_title[i], COL_TEXT, 1);
                cgfx_text(c, gx + 52, gy + 32, t_sub[i], COL_TEXT3, 1);
            }
        }

        /* Section: System */
        text_bold(c, bx + VEL_SET_PAD + 2, cy + 299, "SYSTEM", 0x9A8B7E, 1);
        render_settings_switch_rows(s, w, c, card_x, cy + 319, card_w, 138);

        /* Footer lines */
        {
            char l1[96];
            char nw[16], nh[16];
            cheater_itoa(s->sw, nw, 10);
            cheater_itoa(s->sh, nh, 10);
            cheater_strcpy(l1, "Display  ");
            cheater_strcat(l1, nw);
            cheater_strcat(l1, " x ");
            cheater_strcat(l1, nh);
            cheater_strcat(l1, " - 32-bit XRGB - /dev/fb0");
            cgfx_text(c, bx + VEL_SET_PAD, cy + 474, l1, COL_TEXT3, 1);
            cgfx_text(c, bx + VEL_SET_PAD, cy + 492,
                      "Input    PS/2 keyboard and mouse - /dev/input0",
                      COL_TEXT3, 1);
        }
    } else if (w->settings_pane == VEL_SET_PANE_APPEARANCE) {
        text_bold(c, bx + VEL_SET_PAD + 2, cy + 64, "APPEARANCE",
                  0x9A8B7E, 1);
        cgfx_text(c, bx + VEL_SET_PAD, cy + 84,
                  "Theme and dock controls. Changes apply immediately.",
                  COL_TEXT2, 1);
        render_settings_switch_rows(s, w, c, card_x, cy + 104, card_w, 138);
        cgfx_text(c, bx + VEL_SET_PAD, cy + 260,
                  "Settings apply immediately; Velocity keeps them for this session.",
                  COL_TEXT3, 1);
    } else {
        text_bold(c, bx + VEL_SET_PAD + 2, cy + 62,
                  "DESKTOP & WALLPAPER", 0x9A8B7E, 1);
        cgfx_text(c, bx + VEL_SET_PAD, cy + 82,
                  "PureDarwin gradients, painted procedurally by Velocity.",
                  COL_TEXT2, 1);
        for (int i = 0; i < VEL_WP_COUNT; i++) {
            vel_rect r;
            vel_settings_swatch_rect(w, i, &r);
            int gx = bx + r.x, gy = by + r.y;
            int selected = (s->setting_wallpaper == i);
            cgfx_fill_rounded(c, gx, gy, r.w, 80, 8, 0xDDDDDD);
            draw_thumb_cover(c, i, gx + 1, gy + 1, r.w - 2, 78);
            cgfx_stroke_rounded(c, gx, gy, r.w, 80, 8, selected ? 2 : 1,
                                selected ? CGFX_ORANGE : 0x000000,
                                selected ? 255 : 38);
            const char *nm = vel_wallpaper_name(i);
            int tw = cgfx_text_width(nm, 1);
            if (selected) {
                text_bold(c, gx + (r.w - tw) / 2, gy + 88, nm, COL_TEXT, 1);
            } else {
                cgfx_text(c, gx + (r.w - tw) / 2, gy + 88, nm, COL_TEXT2, 1);
            }
            if (selected) {
                cgfx_circle(c, gx + r.w / 2, gy + 108, 2, CGFX_ORANGE);
            }
        }
        cgfx_text(c, bx + VEL_SET_PAD, cy + 290,
                  "Sunset is the default picture; Dim picture is on the home pane.",
                  COL_TEXT3, 1);
    }
}

/* ---- About app ---- */

static void
render_about(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    static const char *const labels[5] = {
        "Kernel", "Platform", "Display", "Desktop", "Input"
    };
    int bx = w->x, by = w->y, cw = w->w;
    int cy = by + VEL_TITLEBAR_H;
    int card_x = bx + 28;
    int card_w = cw - 56;
    int card_y = cy + 146;
    int card_h = 5 * 24 + 12;
    char num_w[16], num_h[16], disp[80];

    cheater_itoa(s->sw, num_w, 10);
    cheater_itoa(s->sh, num_h, 10);
    cheater_strcpy(disp, num_w);
    cheater_strcat(disp, " x ");
    cheater_strcat(disp, num_h);
    cheater_strcat(disp, " - 32-bit XRGB framebuffer");

    if (s->logo_small.px) {
        int lw = 220;
        int lh = lw * s->logo_small.h / s->logo_small.w;
        cgfx_draw_image_tint(c, &s->logo_small, bx + (cw - lw) / 2, cy + 14,
                             lw, lh, 255, CGFX_ORANGE);
    }
    text_center_bold(c, bx + cw / 2, cy + 84, "Cheater OS 0.1.0", COL_TEXT, 2);
    text_center_bold(c, bx + cw / 2, cy + 122, "Engineered for Speed.",
                     CGFX_ORANGE, 1);

    draw_card(c, card_x, card_y, card_w, card_h);
    for (int i = 0; i < 5; i++) {
        int ry = card_y + 6 + i * 24;
        const char *val;
        if (i == 0) {
            val = "XNU 8020.140.41 (Mach, BSD, I/O Kit)";
        } else if (i == 1) {
            val = "x86_64 UEFI - QEMU q35";
        } else if (i == 2) {
            val = disp;
        } else if (i == 3) {
            val = "Velocity 0.1 - cgfx software compositor";
        } else {
            val = "PS/2 keyboard and mouse";
        }
        cgfx_text(c, card_x + 14, ry, labels[i], COL_TEXT3, 1);
        cgfx_text_clip(c, card_x + 110, ry, card_x + 110, card_w - 110 - 12,
                       val, COL_TEXT, 1);
        if (i > 0) {
            cgfx_blend(c, card_x + 12, ry - 4, card_w - 24, 1, COL_HAIR, 255);
        }
    }
    cgfx_text_alpha(c, bx + (cw - cgfx_text_width("Real Apple XNU kernel. Independent Cheater userspace.", 1)) / 2,
                    cy + 298,
                    "Real Apple XNU kernel. Independent Cheater userspace.",
                    COL_TEXT3, 1, 255);
}

/* ---- windows and cursor ---- */

static void
render_window(velocity_state *s, int idx, cgfx_canvas *c)
{
    vel_window *w = &s->wins[idx];
    int focused = (idx == s->active_win);
    int dark = window_is_dark(w->kind);
    cheater_uint32_t border;

    render_window_frame(s, w, idx, c, focused);
    switch (w->kind) {
    case VEL_WIN_WELCOME:
        render_welcome(s, w, c);
        break;
    case VEL_WIN_TERMINAL:
        render_terminal(s, w, c, focused);
        break;
    case VEL_WIN_FILES:
        render_files(s, w, c, focused);
        break;
    case VEL_WIN_SETTINGS:
        render_settings(s, w, c, focused);
        break;
    case VEL_WIN_ABOUT:
        render_about(s, w, c);
        break;
    default:
        break;
    }
    border = dark ? 0x141618 : (focused ? 0xBDB7B1 : 0xD2CDC8);
    cgfx_stroke_rounded(c, w->x, w->y, w->w, w->h, 10, 1, border, 255);
}

static void
render_windows(velocity_state *s, cgfx_canvas *c)
{
    int last_z = -1;

    for (;;) {
        int best = -1;
        int best_z = 0x7fffffff;
        for (int i = 0; i < VEL_MAX_WINDOWS; i++) {
            vel_window *w = &s->wins[i];
            if (!w->open || w->minimized) {
                continue;
            }
            if (w->z > last_z && w->z < best_z) {
                best_z = w->z;
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        render_window(s, best, c);
        last_z = best_z;
    }
}

static int
cursor_inside(int px, int py)
{
    /* Arrow polygon, coordinates doubled to stay in integers. */
    static const int pts[7][2] = {
        {0, 0}, {0, 34}, {8, 26}, {13, 37},
        {19, 34}, {14, 23}, {24, 23}
    };
    int xc = 2 * px + 1;
    int yc = 2 * py + 1;
    int inside = 0;

    for (int i = 0, j = 6; i < 7; j = i++) {
        int xi = pts[i][0], yi = pts[i][1];
        int xj = pts[j][0], yj = pts[j][1];
        if (((yi > yc) != (yj > yc))) {
            long lhs = (long)(xc - xi) * (long)(yj - yi);
            long rhs = (long)(xj - xi) * (long)(yc - yi);
            if (yj - yi > 0) {
                if (lhs < rhs) {
                    inside = !inside;
                }
            } else {
                if (lhs > rhs) {
                    inside = !inside;
                }
            }
        }
    }
    return inside;
}

static void
render_cursor(velocity_state *s, cgfx_canvas *c)
{
    int mx = s->mouse_x;
    int my = s->mouse_y;

    for (int y = 0; y <= 20; y++) {
        for (int x = 0; x <= 14; x++) {
            if (cursor_inside(x, y) || cursor_inside(x - 1, y) ||
                cursor_inside(x + 1, y) || cursor_inside(x, y - 1) ||
                cursor_inside(x, y + 1)) {
                cgfx_blend_pixel(c, mx + x + 2, my + y + 2, 0x000000, 70);
            }
        }
    }
    for (int y = -1; y <= 20; y++) {
        for (int x = -1; x <= 14; x++) {
            int in = cursor_inside(x, y);
            if (in) {
                cgfx_pixel(c, mx + x, my + y, 0xFAF8F4);
            } else if (cursor_inside(x - 1, y) || cursor_inside(x + 1, y) ||
                       cursor_inside(x, y - 1) || cursor_inside(x, y + 1) ||
                       cursor_inside(x - 1, y - 1) ||
                       cursor_inside(x + 1, y - 1) ||
                       cursor_inside(x - 1, y + 1) ||
                       cursor_inside(x + 1, y + 1)) {
                cgfx_pixel(c, mx + x, my + y, 0x101216);
            }
        }
    }
}

void
vel_render(velocity_state *s)
{
    cgfx_canvas *c = &s->canvas;
    int stride_px = (int)(s->fb_info.stride / 4);

    cgfx_init(c, s->screen, s->sw, s->sh, stride_px);
    if (s->wallpaper_buf &&
        (s->wallpaper_w != s->sw || s->wallpaper_h != s->sh ||
         s->wallpaper_preset != s->setting_wallpaper)) {
        vel_wallpaper_generate(s);
    }
    if (s->wallpaper_buf && s->wallpaper_w == s->sw && s->wallpaper_h == s->sh) {
        for (int y = 0; y < s->sh; y++) {
            const cheater_uint32_t *src = s->wallpaper_buf + (long)y * s->sw;
            cheater_uint32_t *dst = c->px + (long)y * c->stride;
            for (int x = 0; x < s->sw; x++) {
                dst[x] = src[x];
            }
        }
    } else {
        cgfx_clear(c, 0x000000);
    }
    if (s->setting_dim) {
        cgfx_blend(c, 0, 0, s->sw, s->sh, 0x000000, 72);
    }
    render_desktop_icons(s, c);
    render_windows(s, c);
    render_menubar(s, c);
    render_dock(s, c);
    render_cursor(s, c);
}

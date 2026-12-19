/* Velocity compositor: draws the desktop, windows and cursor with cgfx. */
#include "velocity.h"

/* ---- small drawing helpers ---- */

static void
glow_top(cgfx_canvas *c, int x, int y, int w, int h,
         cheater_uint32_t color, int max_alpha)
{
    if (h <= 1) {
        return;
    }
    for (int i = 0; i < h; i++) {
        int t = h - 1 - i;
        int a = (max_alpha * t * t) / ((h - 1) * (h - 1));
        if (a > 0) {
            cgfx_blend(c, x, y + i, w, 1, color, a);
        }
    }
}

static void
draw_folder_icon(cgfx_canvas *c, int x, int y, cheater_uint32_t color)
{
    cgfx_fill_rounded(c, x, y + 2, 8, 4, 1, color);
    cgfx_fill_rounded(c, x, y + 4, 16, 11, 2, color);
    cgfx_blend_rounded(c, x, y + 4, 16, 4, 2, 0xFFFFFF, 40);
}

static void
draw_file_icon(cgfx_canvas *c, int x, int y)
{
    cgfx_fill_rounded(c, x + 2, y, 11, 16, 2, 0x596273);
    cgfx_fill_rounded(c, x + 2, y, 11, 4, 2, 0x7C8698);
    cgfx_fill(c, x + 4, y + 7, 7, 1, 0xBFC5CF);
    cgfx_fill(c, x + 4, y + 10, 7, 1, 0xBFC5CF);
    cgfx_fill(c, x + 4, y + 13, 5, 1, 0xBFC5CF);
}

static void
draw_centered_text(cgfx_canvas *c, int cx, int y, const char *s,
                   cheater_uint32_t color, int scale)
{
    int w = cgfx_text_width(s, scale);
    cgfx_text(c, cx - w / 2, y, s, color, scale);
}

/* ---- desktop layer ---- */

static void
render_desktop_icons(velocity_state *s, cgfx_canvas *c)
{
    static const char *const labels[3] = {
        "Computer", "Terminal", "Cheater OS"
    };
    int hover = vel_desktop_icon_at(s, s->mouse_x, s->mouse_y);

    if (!s->setting_icons) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        vel_rect t;
        int hot = (i == hover);
        vel_desktop_tile_rect(i, &t);

        cgfx_blend_rounded(c, t.x, t.y, t.w, t.h, 14,
                           hot ? 0x303744 : 0x1A1E26, hot ? 232 : 190);
        cgfx_stroke_rounded(c, t.x, t.y, t.w, t.h, 14, 1,
                            hot ? CGFX_ORANGE : 0x7C8494,
                            hot ? 220 : 70);

        if (i == 0) {
            /* Computer: a tiny monitor with a terminal prompt. */
            cgfx_fill_rounded(c, t.x + 10, t.y + 11, 32, 23, 4, 0xD8D4CC);
            cgfx_fill_rounded(c, t.x + 12, t.y + 13, 28, 19, 2, 0x0D1117);
            cgfx_text(c, t.x + 16, t.y + 15, ">", CGFX_ORANGE, 1);
            cgfx_text(c, t.x + 24, t.y + 15, "_", 0xEDEAE4, 1);
            cgfx_fill(c, t.x + 22, t.y + 35, 8, 4, 0xC9C5BD);
            cgfx_fill_rounded(c, t.x + 16, t.y + 39, 20, 3, 1, 0xC9C5BD);
        } else if (i == 1) {
            /* Terminal: dark tile with >_ */
            cgfx_fill_rounded(c, t.x + 6, t.y + 6, 40, 40, 10, 0x0B0F15);
            cgfx_text(c, t.x + 11, t.y + 10, ">", CGFX_ORANGE, 2);
            cgfx_text(c, t.x + 27, t.y + 10, "_", 0xEDEAE4, 2);
        } else {
            /* Cheater OS: orange tile with a bold C */
            cgfx_fill_rounded(c, t.x, t.y, t.w, t.h, 14, CGFX_ORANGE);
            cgfx_blend_rounded(c, t.x + 1, t.y + 1, t.w - 2, 22, 13,
                               0xFFFFFF, 28);
            draw_centered_text(c, t.x + t.w / 2, t.y + 10, "C", 0xFFFFFF, 2);
        }

        int lw = cgfx_text_width(labels[i], 1);
        int lx = t.x + t.w / 2 - lw / 2;
        cgfx_text(c, lx + 1, t.y + 59, labels[i], 0x000000, 1);
        cgfx_text(c, lx, t.y + 58, labels[i],
                  hot ? 0xFFFFFF : 0xE7E3DB, 1);
    }
}

static void
render_desktop(velocity_state *s, cgfx_canvas *c)
{
    /* Subtle on-desktop watermark above the dock. */
    if (s->logo_small.px) {
        int lx = s->sw - s->logo_small.w - 26;
        int ly = s->sh - 14 - VEL_DOCK_H - 14 - s->logo_small.h;
        cgfx_draw_image_tint(c, &s->logo_small, lx, ly,
                             s->logo_small.w, s->logo_small.h, 28, 0xFFFFFF);
    }
    render_desktop_icons(s, c);
}

/* ---- top bar ---- */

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
render_topbar(velocity_state *s, cgfx_canvas *c)
{
    char timebuf[24];
    char datebuf[32];
    const char *app = "Desktop";
    int x;

    cgfx_vgradient_alpha(c, 0, 0, s->sw, 32, 0x1B1F27, 0x0E1015, 232);
    cgfx_blend(c, 0, 31, s->sw, 1, 0xFFFFFF, 28);

    if (s->logo_top.px) {
        int ly = (32 - s->logo_top.h) / 2;
        cgfx_draw_image_tint(c, &s->logo_top, 12, ly,
                             s->logo_top.w, s->logo_top.h, 255, 0xFFFFFF);
        x = 12 + s->logo_top.w + 12;
    } else {
        x = 14;
    }

    cgfx_text(c, x, 8, "Velocity", 0xF4F1EB, 1);
    x += cgfx_text_width("Velocity", 1) + 8;
    cgfx_text(c, x, 8, "/", 0x6F7784, 1);
    x += cgfx_text_width("/", 1) + 8;
    if (s->active_win >= 0 && s->wins[s->active_win].open) {
        app = app_name_for_kind(s->wins[s->active_win].kind);
    }
    cgfx_text(c, x, 8, app, 0xFFA36B, 1);

    vel_format_time(s->now_sec, s->setting_clock24, timebuf,
                    sizeof(timebuf));
    vel_format_date(s->now_sec, datebuf, sizeof(datebuf));
    int time_w = cgfx_text_width(timebuf, 1);
    int date_w = cgfx_text_width(datebuf, 1);
    int time_x = s->sw - 14 - time_w;
    int date_x = time_x - 16 - date_w;
    cgfx_text(c, date_x, 8, datebuf, 0x9BA2AD, 1);
    cgfx_text(c, time_x, 8, timebuf, 0xF4F1EB, 1);
    /* small orange status pip */
    cgfx_circle(c, date_x - 12, 16, 3, CGFX_ORANGE);
}

/* ---- dock ---- */

static void
draw_terminal_glyph(cgfx_canvas *c, int x, int y, int scale)
{
    cgfx_text(c, x, y, ">", CGFX_ORANGE_HI, scale);
    cgfx_text(c, x + 8 * scale, y, "_", 0xF4F1EB, scale);
}

static void
render_dock_icon(cgfx_canvas *c, int i, int x, int y)
{
    if (i == 0) {
        /* Terminal */
        cgfx_fill_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12,
                          0x10141B);
        cgfx_stroke_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12, 1,
                            0x3C4452, 220);
        draw_terminal_glyph(c, x + 7, y + 7, 2);
    } else if (i == 1) {
        /* Files */
        cgfx_fill_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12,
                          0x1B2029);
        cgfx_stroke_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12, 1,
                            0x3C4452, 220);
        cgfx_fill_rounded(c, x + 10, y + 13, 12, 5, 2, CGFX_EMBER);
        cgfx_fill_rounded(c, x + 10, y + 15, 26, 18, 4, CGFX_ORANGE);
        cgfx_blend_rounded(c, x + 10, y + 15, 26, 7, 4, 0xFFFFFF, 38);
        cgfx_fill_rounded(c, x + 13, y + 26, 20, 2, 1, 0xFFFFFF);
    } else if (i == 2) {
        /* Settings: three sliders */
        cgfx_fill_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12,
                          0x1B2029);
        cgfx_stroke_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12, 1,
                            0x3C4452, 220);
        cgfx_fill_rounded(c, x + 10, y + 14, 26, 2, 1, 0x626C7E);
        cgfx_fill_rounded(c, x + 10, y + 22, 26, 2, 1, 0x626C7E);
        cgfx_fill_rounded(c, x + 10, y + 30, 26, 2, 1, 0x626C7E);
        cgfx_circle(c, x + 19, y + 15, 4, CGFX_ORANGE);
        cgfx_circle(c, x + 30, y + 23, 4, CGFX_ORANGE);
        cgfx_circle(c, x + 16, y + 31, 4, CGFX_ORANGE);
    } else {
        /* About: info glyph on orange */
        cgfx_fill_rounded(c, x, y, VEL_DOCK_ICON, VEL_DOCK_ICON, 12,
                          CGFX_ORANGE);
        cgfx_blend_rounded(c, x + 1, y + 1, VEL_DOCK_ICON - 2, 22, 11,
                           0xFFFFFF, 30);
        cgfx_ring(c, x + 23, y + 23, 12, 2, 0xFFFFFF);
        cgfx_circle(c, x + 23, y + 17, 2, 0xFFFFFF);
        cgfx_fill_rounded(c, x + 21, y + 21, 4, 9, 2, 0xFFFFFF);
    }
}

static void
render_dock(velocity_state *s, cgfx_canvas *c)
{
    static const char *const names[VEL_DOCK_COUNT] = {
        "Terminal", "Files", "Settings", "About"
    };
    static const vel_win_kind kinds[VEL_DOCK_COUNT] = {
        VEL_WIN_TERMINAL, VEL_WIN_FILES, VEL_WIN_SETTINGS, VEL_WIN_ABOUT
    };
    vel_rect d;
    int hover = vel_dock_at(s, s->mouse_x, s->mouse_y);

    vel_dock_rect(s, &d);
    cgfx_shadow(c, d.x, d.y, d.w, d.h, 22, 6, 120);
    cgfx_blend_rounded(c, d.x, d.y, d.w, d.h, 22, 0x1B1F28, 218);
    cgfx_stroke_rounded(c, d.x, d.y, d.w, d.h, 22, 1, 0x505869, 150);

    for (int i = 0; i < VEL_DOCK_COUNT; i++) {
        vel_rect slot, icon;
        vel_dock_slot_rect(s, i, &slot);
        vel_dock_icon_rect(s, i, &icon);

        if (i == hover) {
            cgfx_blend_rounded(c, slot.x + 4, slot.y + 5, slot.w - 8,
                               slot.h - 10, 14, 0xFFFFFF, 26);
        }
        if (i == 0 && s->active_win >= 0 &&
            s->wins[s->active_win].open &&
            s->wins[s->active_win].kind == kinds[i]) {
            cgfx_fill_rounded(c, icon.x - 2, icon.y - 2,
                              icon.w + 4, icon.h + 4, 14, 0x2A303C);
        }
        render_dock_icon(c, i, icon.x, icon.y);

        int app_open = vel_win_find(s, kinds[i]) >= 0;
        if (app_open) {
            int active = (s->active_win >= 0 &&
                          s->wins[s->active_win].open &&
                          s->wins[s->active_win].kind == kinds[i]);
            cgfx_circle(c, slot.x + slot.w / 2, slot.y + slot.h - 9, 2,
                        active ? CGFX_ORANGE_HI : 0x8A909C);
        }
    }

    if (hover >= 0) {
        const char *name = names[hover];
        vel_rect slot;
        vel_dock_slot_rect(s, hover, &slot);
        int label_w = cgfx_text_width(name, 1);
        int bw = label_w + 24;
        int bh = 26;
        int bx = slot.x + slot.w / 2 - bw / 2;
        int by = d.y - bh - 8;
        if (bx < 8) {
            bx = 8;
        }
        if (bx + bw > s->sw - 8) {
            bx = s->sw - 8 - bw;
        }
        cgfx_shadow(c, bx, by, bw, bh, 8, 3, 80);
        cgfx_fill_rounded(c, bx, by, bw, bh, 8, 0x232832);
        cgfx_stroke_rounded(c, bx, by, bw, bh, 8, 1, 0x565E6E, 220);
        cgfx_text(c, bx + 12, by + 5, name, 0xF2EFE9, 1);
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
        cheater_strncpy(buf, "Files - ", (cheater_size_t)cap);
        if (cap > 8) {
            cheater_strncpy(buf + 8, w->files_dir,
                            (cheater_size_t)(cap - 8));
        }
        break;
    case VEL_WIN_SETTINGS:
        cheater_strncpy(buf, "Settings - Velocity", (cheater_size_t)cap);
        break;
    case VEL_WIN_ABOUT:
        cheater_strncpy(buf, "About Cheater OS", (cheater_size_t)cap);
        break;
    default:
        buf[0] = '\0';
        break;
    }
}

static cheater_uint32_t
window_base_color(vel_win_kind kind)
{
    switch (kind) {
    case VEL_WIN_TERMINAL: return 0x0C0F14;
    case VEL_WIN_FILES: return 0x181B22;
    default: return 0x171A21;
    }
}

static void
render_window_frame(velocity_state *s, vel_window *w, int idx,
                    cgfx_canvas *c, int focused)
{
    char title[300];
    cheater_uint32_t base = window_base_color(w->kind);

    cgfx_shadow(c, w->x, w->y, w->w, w->h, 14, 7, focused ? 150 : 110);
    cgfx_fill_rounded(c, w->x, w->y, w->w, w->h, 14, base);

    /* Title bar: rounded top, square bottom, joined to the frame. */
    cgfx_fill_rounded(c, w->x, w->y, w->w, VEL_TITLEBAR_H, 14,
                      focused ? 0x252A36 : 0x1F232C);
    cgfx_fill(c, w->x, w->y + 20, w->w, VEL_TITLEBAR_H - 20,
              focused ? 0x252A36 : 0x1F232C);
    cgfx_blend(c, w->x + 16, w->y + 1, w->w - 32, 1, 0xFFFFFF,
               focused ? 28 : 14);
    cgfx_blend(c, w->x + 1, w->y + VEL_TITLEBAR_H - 1, w->w - 2, 1,
               0x000000, 70);

    cgfx_stroke_rounded(c, w->x, w->y, w->w, w->h, 14, 1,
                        focused ? 0x475064 : 0x333946, focused ? 230 : 180);

    /* Traffic-light controls */
    int cy = w->y + 20;
    cgfx_circle(c, w->x + 22, cy, 6, focused ? 0xFF6259 : 0x505763);
    cgfx_circle(c, w->x + 46, cy, 6, focused ? 0xFEBC3A : 0x505763);
    cgfx_circle(c, w->x + 70, cy, 6, focused ? 0x2ACB4C : 0x505763);

    window_title(w, title, sizeof(title));
    int tw = cgfx_text_width(title, 1);
    if (tw <= w->w - 180) {
        cgfx_text(c, w->x + (w->w - tw) / 2, w->y + 12, title,
                  focused ? 0xF1EEE8 : 0x9AA1AC, 1);
    } else {
        cgfx_text_clip(c, w->x + 90, w->y + 12, w->x + 90, w->w - 180,
                       title, focused ? 0xF1EEE8 : 0x9AA1AC, 1);
    }
    (void)s;
    (void)idx;
}

/* ---- Welcome app ---- */

static void
render_welcome(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    int bx = w->x;
    int by = w->y;
    int cw = w->w;
    int cy = by + VEL_TITLEBAR_H;
    static const char *const labels[4] = {
        "Kernel", "Platform", "Display", "Desktop"
    };
    char display_val[64];
    char num_w[16], num_h[16];
    char line[96];

    glow_top(c, bx + 1, cy, cw - 2, 160, CGFX_ORANGE, 26);

    if (s->logo.px) {
        int lw = s->logo.w;
        int lh = s->logo.h;
        cgfx_draw_image_tint(c, &s->logo, bx + (cw - lw) / 2, cy + 24,
                             lw, lh, 255, CGFX_ORANGE);
    }

    draw_centered_text(c, bx + cw / 2, cy + 150, "Engineered for Speed.",
                       0xF4EFE7, 1);
    draw_centered_text(c, bx + cw / 2, cy + 170,
                       "An independent XNU desktop environment",
                       0x8F96A2, 1);

    cgfx_blend(c, bx + 30, cy + 198, cw - 60, 1, 0xFFFFFF, 24);

    cheater_itoa(s->sw, num_w, 10);
    cheater_itoa(s->sh, num_h, 10);
    cheater_strcpy(display_val, num_w);
    cheater_strcat(display_val, " x ");
    cheater_strcat(display_val, num_h);
    cheater_strcat(display_val, " - 32-bit XRGB");

    for (int i = 0; i < 4; i++) {
        int ry = cy + 212 + i * 20;
        cgfx_text(c, bx + 48, ry, labels[i], 0x8B93A0, 1);
        const char *val;
        if (i == 0) {
            val = "XNU 8020.140.41";
        } else if (i == 1) {
            val = "x86_64 UEFI - QEMU q35";
        } else if (i == 2) {
            val = display_val;
        } else {
            val = "Velocity 0.1 - cgfx software renderer";
        }
        cgfx_text(c, bx + 152, ry, val, 0xE6E3DD, 1);
    }

    (void)line;
    static const char *const btn_text[3] = {
        "Open Terminal", "About Cheater OS", "Files"
    };
    for (int b = 0; b < 3; b++) {
        vel_rect r;
        vel_welcome_button_rect(w, b, &r);
        int gx = bx + r.x;
        int gy = by + r.y;
        int hot = (s->mouse_x >= gx && s->mouse_x < gx + r.w &&
                   s->mouse_y >= gy && s->mouse_y < gy + r.h);
        if (b == 0) {
            cgfx_fill_rounded(c, gx, gy, r.w, r.h, 10,
                              hot ? CGFX_ORANGE_HI : CGFX_ORANGE);
            int tw = cgfx_text_width(btn_text[b], 1);
            cgfx_text(c, gx + (r.w - tw) / 2, gy + 8, btn_text[b],
                      0x1B1109, 1);
        } else {
            cgfx_fill_rounded(c, gx, gy, r.w, r.h, 10,
                              hot ? 0x2F3542 : 0x242934);
            cgfx_stroke_rounded(c, gx, gy, r.w, r.h, 10, 1,
                                hot ? CGFX_ORANGE : 0x444C5B, 220);
            int tw = cgfx_text_width(btn_text[b], 1);
            cgfx_text(c, gx + (r.w - tw) / 2, gy + 8, btn_text[b],
                      0xE9E6E0, 1);
        }
    }
}

/* ---- Terminal app ---- */

static cheater_uint32_t
term_line_color(unsigned char style)
{
    switch (style) {
    case VEL_LINE_PROMPT: return 0xF7A16B;
    case VEL_LINE_ACCENT: return 0xFF9A5C;
    case VEL_LINE_MUTED: return 0x7C8492;
    case VEL_LINE_ERROR: return 0xFF7A6E;
    default: return 0xE4E1DB;
    }
}

static void
render_terminal(velocity_state *s, vel_window *w, cgfx_canvas *c,
                int focused)
{
    int bx = w->x;
    int by = w->y;
    int input_y = by + w->h - 28;
    int first_y = by + VEL_TITLEBAR_H + 10;
    int rows = (input_y - 6 - first_y) / 16;
    int start;
    int idx = (int)(w - s->wins);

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
        cgfx_text_clip(c, bx + 14, ty, bx + 12, w->w - 26,
                       w->term_lines[i], term_line_color(w->term_style[i]),
                       1);
    }

    cgfx_blend(c, bx + 14, input_y - 5, w->w - 28, 1, 0xFFFFFF, 16);

    cgfx_text(c, bx + 14, input_y, VEL_TERM_PROMPT, 0xF7A16B, 1);
    int text_x = bx + 14 + VEL_TERM_PROMPT_LEN * 8;
    cgfx_text(c, text_x, input_y, w->term_input, 0xF4F1EC, 1);
    int cursor_x = text_x + w->term_input_len * 8;
    if (focused) {
        cgfx_fill(c, cursor_x, input_y + 1, 8, 15, CGFX_ORANGE);
    } else {
        cgfx_stroke_rounded(c, cursor_x, input_y + 1, 8, 15, 1, 1,
                            CGFX_ORANGE, 200);
    }
    (void)idx;
}

/* ---- Files app ---- */

static const char *const files_sidebar_labels[5] = {
    "Root", "System", "Programs", "Utilities", "Velocity"
};
static const char *const files_sidebar_dirs[5] = {
    "/", "/etc", "/bin", "/usr/bin", "/usr/share/velocity"
};

static void
render_files(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    int bx = w->x;
    int by = w->y;
    int cy = by + VEL_TITLEBAR_H;
    int hover_dir = -1;

    /* Sidebar panel */
    cgfx_fill_rounded(c, bx + 8, cy + 8, 140, w->h - VEL_TITLEBAR_H - 16,
                      10, 0x13161C);
    cgfx_stroke_rounded(c, bx + 8, cy + 8, 140, w->h - VEL_TITLEBAR_H - 16,
                        10, 1, 0x2A303B, 200);

    for (int i = 0; i < 5; i++) {
        vel_rect r;
        vel_files_sidebar_rect(w, i, &r);
        int gx = bx + r.x;
        int gy = by + r.y;
        int selected = cheater_strcmp(w->files_dir,
                                      files_sidebar_dirs[i]) == 0;
        int hot = (s->mouse_x >= gx && s->mouse_x < gx + r.w &&
                   s->mouse_y >= gy && s->mouse_y < gy + r.h);
        if (hot) {
            hover_dir = i;
        }
        if (selected) {
            cgfx_fill_rounded(c, gx, gy, r.w, r.h, 8, 0x2B303C);
        } else if (hot) {
            cgfx_blend_rounded(c, gx, gy, r.w, r.h, 8, 0xFFFFFF, 14);
        }
        draw_folder_icon(c, gx + 10, gy + 8,
                         selected ? CGFX_ORANGE : 0x737C8C);
        cgfx_text(c, gx + 32, gy + 8, files_sidebar_labels[i],
                  selected ? 0xF4F1EB : 0xB8BEC9, 1);
    }

    /* Main path header */
    cgfx_text_clip(c, bx + 164, cy + 13, bx + 162, w->w - 176,
                   w->files_dir, 0xF1EEE8, 1);
    cgfx_blend(c, bx + 158, cy + 36, w->w - 170, 1, 0xFFFFFF, 22);

    int parent = vel_files_parent_shown(w);
    int max_rows = vel_files_max_rows(w);
    int total = w->files_count + (parent ? 1 : 0);
    if (total > max_rows) {
        total = max_rows;
    }
    for (int row = 0; row < total; row++) {
        vel_rect r;
        vel_files_row_rect(w, row, &r);
        int gx = bx + r.x;
        int gy = by + r.y;
        int hot = (s->mouse_x >= gx && s->mouse_x < gx + r.w &&
                   s->mouse_y >= gy && s->mouse_y < gy + r.h);
        int is_parent = parent && row == 0;
        int idx = row - (parent ? 1 : 0);
        int selected = !is_parent && idx == w->files_selected;

        if (selected) {
            cgfx_blend_rounded(c, gx, gy, r.w, r.h, 7, CGFX_ORANGE, 52);
        } else if (hot) {
            cgfx_blend_rounded(c, gx, gy, r.w, r.h, 7, 0xFFFFFF, 18);
        }

        if (is_parent) {
            draw_folder_icon(c, gx + 10, gy + 5, 0x7C8594);
            cgfx_text(c, gx + 34, gy + 5, "..", 0xC9CED7, 1);
        } else if (idx >= 0 && idx < w->files_count) {
            if (w->files_is_dir[idx]) {
                draw_folder_icon(c, gx + 10, gy + 5, CGFX_ORANGE);
                cgfx_text_clip(c, gx + 34, gy + 5, gx + 32, r.w - 40,
                               w->files_entries[idx], 0xEFECE6, 1);
            } else {
                draw_file_icon(c, gx + 12, gy + 4);
                cgfx_text_clip(c, gx + 34, gy + 5, gx + 32, r.w - 40,
                               w->files_entries[idx], 0xCFD4DC, 1);
            }
        }
    }
    if (w->files_count == 0 && !parent) {
        cgfx_text(c, bx + 168, by + 86, "(empty)", 0x7C8492, 1);
    }
    (void)hover_dir;

    /* Status bar */
    cgfx_blend(c, bx + 14, by + w->h - 29, w->w - 28, 1, 0xFFFFFF, 20);
    const char *status = w->files_status[0] ? w->files_status : "Ready";
    cgfx_text_clip(c, bx + 14, by + w->h - 22, bx + 12, w->w - 26,
                   status, 0x97A0AD, 1);
}

/* ---- Settings app ---- */

static void
render_toggle(cgfx_canvas *c, int x, int y, int on)
{
    cgfx_fill_rounded(c, x, y, 44, 24, 12,
                      on ? CGFX_ORANGE : 0x39404C);
    cgfx_circle(c, on ? x + 32 : x + 12, y + 12, 9, 0xF8F5EF);
}

static void
render_settings(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    static const char *const labels[3] = {
        "Dim wallpaper", "Desktop icons", "24-hour clock"
    };
    static const char *const descs[3] = {
        "Darken the wallpaper behind windows",
        "Show shortcuts on the desktop",
        "Show the clock as 00:00 - 23:59"
    };
    int bx = w->x;
    int by = w->y;
    int cy = by + VEL_TITLEBAR_H;
    int values[3];

    values[0] = s->setting_dim;
    values[1] = s->setting_icons;
    values[2] = s->setting_clock24;

    cgfx_text(c, bx + 28, cy + 14, "Appearance & Desktop", 0xF1EEE8, 1);

    for (int row = 0; row < 3; row++) {
        vel_rect r;
        vel_settings_row_rect(w, row, &r);
        int gx = bx + r.x;
        int gy = by + r.y;
        int hot = (s->mouse_x >= gx && s->mouse_x < gx + r.w &&
                   s->mouse_y >= gy && s->mouse_y < gy + r.h);
        cgfx_fill_rounded(c, gx, gy, r.w, r.h, 10,
                          hot ? 0x272C37 : 0x20242D);
        cgfx_stroke_rounded(c, gx, gy, r.w, r.h, 10, 1, 0x303643, 180);
        cgfx_text(c, gx + 16, gy + 8, labels[row], 0xEFECE6, 1);
        cgfx_text(c, gx + 16, gy + 29, descs[row], 0x858D9A, 1);
        render_toggle(c, gx + r.w - 16 - 44, gy + 15, values[row]);
    }

    char line1[80];
    char num_w[16], num_h[16];
    cheater_itoa(s->sw, num_w, 10);
    cheater_itoa(s->sh, num_h, 10);
    cheater_strcpy(line1, "Display   ");
    cheater_strcat(line1, num_w);
    cheater_strcat(line1, " x ");
    cheater_strcat(line1, num_h);
    cheater_strcat(line1, " - 32-bit XRGB - /dev/fb0");
    cgfx_text(c, bx + 28, by + 282, line1, 0x9AA2AE, 1);
    cgfx_text(c, bx + 28, by + 302,
              "Input     PS/2 keyboard and mouse - /dev/input0",
              0x9AA2AE, 1);
    cgfx_text(c, bx + 28, by + 322,
              "Renderer  cgfx software compositor - Velocity 0.1",
              0x9AA2AE, 1);
}

/* ---- About app ---- */

static void
render_about(velocity_state *s, vel_window *w, cgfx_canvas *c)
{
    static const char *const labels[5] = {
        "Kernel", "Platform", "Display", "Desktop", "Input"
    };
    int bx = w->x;
    int by = w->y;
    int cw = w->w;
    int cy = by + VEL_TITLEBAR_H;
    char display_val[64];
    char num_w[16], num_h[16];

    glow_top(c, bx + 1, cy, cw - 2, 170, CGFX_ORANGE, 28);

    if (s->logo.px) {
        cgfx_draw_image_tint(c, &s->logo, bx + (cw - s->logo.w) / 2,
                             cy + 18, s->logo.w, s->logo.h, 255,
                             CGFX_ORANGE);
    }
    draw_centered_text(c, bx + cw / 2, by + 180, "Cheater OS 0.1.0",
                       0xF5F1EA, 2);
    draw_centered_text(c, bx + cw / 2, by + 216, "Engineered for Speed.",
                       CGFX_ORANGE_HI, 1);
    cgfx_blend(c, bx + 30, by + 242, cw - 60, 1, 0xFFFFFF, 24);

    cheater_itoa(s->sw, num_w, 10);
    cheater_itoa(s->sh, num_h, 10);
    cheater_strcpy(display_val, num_w);
    cheater_strcat(display_val, " x ");
    cheater_strcat(display_val, num_h);
    cheater_strcat(display_val, " - 32-bit XRGB framebuffer");

    for (int i = 0; i < 5; i++) {
        int ry = by + 252 + i * 20;
        cgfx_text(c, bx + 28, ry, labels[i], 0x8B93A0, 1);
        const char *val;
        if (i == 0) {
            val = "XNU 8020.140.41 (Mach, BSD, I/O Kit)";
        } else if (i == 1) {
            val = "x86_64 UEFI - QEMU q35";
        } else if (i == 2) {
            val = display_val;
        } else if (i == 3) {
            val = "Velocity 0.1 - cgfx software compositor";
        } else {
            val = "PS/2 keyboard and mouse";
        }
        cgfx_text(c, bx + 112, ry, val, 0xE6E3DD, 1);
    }

    draw_centered_text(c, bx + cw / 2, by + 364,
                       "Real Apple XNU kernel. Independent Cheater userspace.",
                       0x7F8794, 1);
}

/* ---- windows and cursor ---- */

static void
render_window(velocity_state *s, int idx, cgfx_canvas *c)
{
    vel_window *w = &s->wins[idx];
    int focused = (idx == s->active_win);

    render_window_frame(s, w, idx, c, focused);
    switch (w->kind) {
    case VEL_WIN_WELCOME:
        render_welcome(s, w, c);
        break;
    case VEL_WIN_TERMINAL:
        render_terminal(s, w, c, focused);
        break;
    case VEL_WIN_FILES:
        render_files(s, w, c);
        break;
    case VEL_WIN_SETTINGS:
        render_settings(s, w, c);
        break;
    case VEL_WIN_ABOUT:
        render_about(s, w, c);
        break;
    default:
        break;
    }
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
            /* x intersect > xc without floating point */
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

    /* Soft drop shadow */
    for (int y = 0; y <= 20; y++) {
        for (int x = 0; x <= 14; x++) {
            if (cursor_inside(x, y) || cursor_inside(x - 1, y) ||
                cursor_inside(x + 1, y) || cursor_inside(x, y - 1) ||
                cursor_inside(x, y + 1)) {
                cgfx_blend_pixel(c, mx + x + 2, my + y + 2, 0x000000, 70);
            }
        }
    }
    /* Dark outline, then white fill */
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
    if (s->wallpaper.w == s->sw && s->wallpaper.h == s->sh &&
        stride_px == s->sw) {
        /* The CRI wallpaper is fully opaque and screen-sized: copy words
         * directly instead of alpha-testing every pixel. */
        typedef cheater_uint64_t __attribute__((may_alias)) u64a;
        const u64a *src = (const u64a *)s->wallpaper.px;
        u64a *dst = (u64a *)s->screen;
        long words = ((long)s->sw * s->sh) / 2;
        for (long i = 0; i < words; i++) {
            dst[i] = src[i];
        }
    } else {
        cgfx_draw_image(c, &s->wallpaper, 0, 0, s->sw, s->sh, 255);
    }
    if (s->setting_dim) {
        cgfx_blend(c, 0, 0, s->sw, s->sh, 0x000000, 72);
    }
    render_desktop(s, c);
    render_windows(s, c);
    render_topbar(s, c);
    render_dock(s, c);
    render_cursor(s, c);
}

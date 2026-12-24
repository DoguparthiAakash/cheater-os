/* Velocity: the Cheater OS desktop environment.
 *
 * velocityd is a freestanding Mach-O compositor.  It owns /dev/fb0 and
 * /dev/input0, draws every pixel with the cgfx software renderer, and keeps
 * its state in a small set of windows (Welcome, Terminal, Files, Settings and
 * About).  No libSystem, X11 or Wayland is involved.
 *
 * The interface follows PureDarwin's desktop (menu bar, floating dock,
 * Finder-style Files, Settings home with banner and cards, dark Terminal,
 * right-aligned desktop icons); see assets/puredarwin and docs/DESKTOP.md.
 */
#ifndef VELOCITY_H
#define VELOCITY_H

#include <cheater/types.h>
#include <cheater/syscall.h>
#include <cheater/fb.h>
#include <cheater/input.h>
#include "cgfx.h"

#define VEL_MAX_WINDOWS 6
#define VEL_TITLEBAR_H 34
#define VEL_MENUBAR_H 26

#define VEL_TERM_COLS 80
#define VEL_TERM_MAX_LINES 200
#define VEL_TERM_LINE_LEN 88

#define VEL_TERM_PROMPT "cheater:/$ "
#define VEL_TERM_PROMPT_LEN 11
#define VEL_TERM_INPUT_MAX (VEL_TERM_COLS - VEL_TERM_PROMPT_LEN - 1)

#define VEL_FILES_MAX_ENTRIES 40
#define VEL_FILES_NAME_LEN 48

/* Procedural desktop pictures, ported from PureDarwin's gradients.js. */
#define VEL_WP_COUNT 4
#define VEL_WP_SUNSET 0
#define VEL_WP_LAGOON 1
#define VEL_WP_DUSK 2
#define VEL_WP_GRAPHITE 3

/* PureDarwin dock metrics (Dock/main.m) */
#define VEL_DOCK_TILE 48
#define VEL_DOCK_GAP 6
#define VEL_DOCK_PAD_X 8
#define VEL_DOCK_PAD_TOP 6
#define VEL_DOCK_PAD_BOTTOM 7
#define VEL_DOCK_BAR_R 16
#define VEL_DOCK_SEP_W 5
#define VEL_DOCK_SCREEN_GAP 6
#define VEL_DOCK_ITEMS 5   /* Files, Terminal, Settings, separator, About */
#define VEL_DOCK_APPS 4
#define VEL_DOCK_BAR_H (VEL_DOCK_PAD_TOP + VEL_DOCK_TILE + VEL_DOCK_PAD_BOTTOM + 2)

/* PureDarwin desktop icon metrics */
#define VEL_DESK_CELL_W 100
#define VEL_DESK_CELL_H 104
#define VEL_DESK_ICON 64
#define VEL_DESK_MARGIN 10
#define VEL_DESK_ICONS 3

/* PureDarwin Finder metrics */
#define VEL_FILES_SIDEBAR_W 180
#define VEL_FILES_TB_H 52
#define VEL_FILES_STATUS_H 24
#define VEL_FILES_ICON 64
#define VEL_FILES_CELL_MIN 92
#define VEL_FILES_GRID_PAD 14
#define VEL_FILES_COL_GAP 4
#define VEL_FILES_ROW_GAP 10
#define VEL_FILES_ITEM_H 94

/* PureDarwin Settings metrics */
#define VEL_SET_TB_H 38
#define VEL_SET_PAD 22
#define VEL_SET_TILE_MIN 150
#define VEL_SET_TILE_GAP 10
#define VEL_SET_TILE_H 60
#define VEL_SET_ROW 38
#define VEL_SET_ROW_SUB 46
#define VEL_SET_CARD_R 9
#define VEL_SET_BANNER_H 116

typedef enum {
    VEL_WIN_NONE = 0,
    VEL_WIN_WELCOME,
    VEL_WIN_TERMINAL,
    VEL_WIN_FILES,
    VEL_WIN_SETTINGS,
    VEL_WIN_ABOUT
} vel_win_kind;

typedef enum {
    VEL_LINE_NORMAL = 0,
    VEL_LINE_PROMPT,
    VEL_LINE_ACCENT,
    VEL_LINE_MUTED,
    VEL_LINE_ERROR
} vel_line_style;

typedef enum {
    VEL_SET_PANE_HOME = 0,
    VEL_SET_PANE_APPEARANCE = 1,
    VEL_SET_PANE_WALLPAPER = 2
} vel_settings_pane;

typedef struct {
    int open;
    int minimized;
    int maximized;
    int x, y, w, h;
    int restore_x, restore_y, restore_w, restore_h;
    int z;
    vel_win_kind kind;

    /* Terminal state */
    char term_lines[VEL_TERM_MAX_LINES][VEL_TERM_LINE_LEN];
    unsigned char term_style[VEL_TERM_MAX_LINES];
    int term_line_count;
    char term_input[VEL_TERM_LINE_LEN];
    int term_input_len;

    /* Files state */
    char files_dir[256];
    char files_entries[VEL_FILES_MAX_ENTRIES][VEL_FILES_NAME_LEN];
    unsigned char files_is_dir[VEL_FILES_MAX_ENTRIES];
    int files_count;
    int files_selected;
    char files_status[192];

    /* Settings state */
    int settings_pane;
} vel_window;

typedef struct {
    cgfx_canvas canvas;
    int sw, sh;
    cheater_uint32_t *screen; /* framebuffer-sized XRGB buffer */
    int fb_fd;
    int input_fd;
    struct cheater_fb_info fb_info;

    /* Procedural wallpaper cache (owned by main.c / preview harness). */
    cheater_uint32_t *wallpaper_buf;
    int wallpaper_w, wallpaper_h;
    int wallpaper_preset;

    /* CRI images */
    cgfx_image logo;        /* 420px wide */
    cgfx_image logo_small;  /* 220px wide */
    cgfx_image logo_top;    /* 86px wide */
    cgfx_image icon_files48, icon_terminal48, icon_settings48;
    cgfx_image icon_terminal64;
    cgfx_image icon_menu_search16, icon_menu_volume16, icon_menu_wifi16;
    cgfx_image icon_folder16, icon_volume16;
    cgfx_image icon_folder64, icon_volume64;
    cgfx_image pref_display30, pref_locale30, pref_software30;
    cgfx_image icon_window_close12, icon_window_minimize12, icon_window_zoom12;

    vel_window wins[VEL_MAX_WINDOWS];
    int top_z;
    int active_win;

    int mouse_x, mouse_y;
    int mouse_left;
    int dragging;
    int drag_win;
    int drag_off_x, drag_off_y;

    int setting_dim;
    int setting_icons;
    int setting_clock24;
    int setting_wallpaper; /* VEL_WP_* */

    int dirty;
    int running;
    long now_sec;
    long last_minute;

    int shift_down;
    int caps_on;
    int e0_prefix;
} velocity_state;

typedef struct {
    int x, y, w, h;
} vel_rect;

static inline int
vel_inside(int x, int y, const vel_rect *r)
{
    return x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h;
}

/* ---- dock geometry (screen coordinates) ---- */

static inline int
vel_dock_item_width(int pos)
{
    return pos == 3 ? VEL_DOCK_SEP_W : VEL_DOCK_TILE;
}

static inline int
vel_dock_item_is_sep(int pos)
{
    return pos == 3;
}

static inline vel_win_kind
vel_dock_kind(int app)
{
    switch (app) {
    case 0: return VEL_WIN_FILES;
    case 1: return VEL_WIN_TERMINAL;
    case 2: return VEL_WIN_SETTINGS;
    default: return VEL_WIN_ABOUT;
    }
}

static inline int
vel_dock_pos_for_app(int app)
{
    return app == 3 ? 4 : app;
}

static inline void
vel_dock_rect(const velocity_state *s, vel_rect *r)
{
    int w = 2 * VEL_DOCK_PAD_X + 2;
    for (int p = 0; p < VEL_DOCK_ITEMS; p++) {
        w += vel_dock_item_width(p);
        if (p > 0) {
            w += VEL_DOCK_GAP;
        }
    }
    r->w = w;
    r->h = VEL_DOCK_BAR_H;
    r->x = (s->sw - w) / 2;
    r->y = s->sh - VEL_DOCK_SCREEN_GAP - r->h;
}

static inline void
vel_dock_item_rect(const velocity_state *s, int pos, vel_rect *r)
{
    vel_rect d;
    int x;

    vel_dock_rect(s, &d);
    x = d.x + 1 + VEL_DOCK_PAD_X;
    for (int p = 0; p < pos; p++) {
        x += vel_dock_item_width(p) + VEL_DOCK_GAP;
    }
    r->x = x;
    r->y = d.y + 1 + VEL_DOCK_PAD_TOP;
    r->w = vel_dock_item_width(pos);
    r->h = VEL_DOCK_TILE;
}

/* Returns the app index (0 Files, 1 Terminal, 2 Settings, 3 About) or -1. */
static inline int
vel_dock_at(const velocity_state *s, int x, int y)
{
    vel_rect d;

    vel_dock_rect(s, &d);
    if (!vel_inside(x, y, &d)) {
        return -1;
    }
    for (int p = 0; p < VEL_DOCK_ITEMS; p++) {
        vel_rect r;
        if (vel_dock_item_is_sep(p)) {
            continue;
        }
        vel_dock_item_rect(s, p, &r);
        /* PureDarwin hit test: item x +- GAP/2 inside the bar. */
        if (x >= r.x - VEL_DOCK_GAP / 2 && x < r.x + r.w + VEL_DOCK_GAP / 2) {
            return p < 3 ? p : 3;
        }
    }
    return -1;
}

/* ---- desktop icon geometry (screen coordinates) ---- */

static inline void
vel_desktop_grid(const velocity_state *s, vel_rect *g)
{
    int top = VEL_MENUBAR_H;
    int bottom = VEL_DOCK_BAR_H + VEL_DOCK_SCREEN_GAP;
    int gh = s->sh - top - 4 - bottom - 10;
    if (gh < VEL_DESK_CELL_H) {
        gh = VEL_DESK_CELL_H;
    }
    g->x = VEL_DESK_MARGIN;
    g->y = top + 4;
    g->w = s->sw - 2 * VEL_DESK_MARGIN;
    g->h = gh;
}

/* Cell rect for a desktop slot (right-to-left, top-to-bottom). */
static inline void
vel_desktop_cell_rect(const velocity_state *s, int slot, vel_rect *r)
{
    vel_rect g;
    int rows, cols, col, row, cells_x;

    vel_desktop_grid(s, &g);
    rows = g.h / VEL_DESK_CELL_H;
    if (rows < 1) {
        rows = 1;
    }
    col = slot / rows;
    row = slot % rows;
    /* gridMaxX - (col + 1) * CELL_W */
    r->x = g.x + g.w - (col + 1) * VEL_DESK_CELL_W;
    r->y = g.y + row * VEL_DESK_CELL_H;
    r->w = VEL_DESK_CELL_W;
    r->h = VEL_DESK_CELL_H;
    (void)cols;
    (void)cells_x;
}

static inline void
vel_desktop_tile_rect(const velocity_state *s, int i, vel_rect *r)
{
    vel_rect cell;
    vel_desktop_cell_rect(s, i, &cell);
    r->x = cell.x + (cell.w - VEL_DESK_ICON) / 2;
    r->y = cell.y + 4;
    r->w = VEL_DESK_ICON;
    r->h = VEL_DESK_ICON;
}

static inline void
vel_desktop_hit_rect(const velocity_state *s, int i, vel_rect *r)
{
    vel_desktop_cell_rect(s, i, r);
}

static inline int
vel_desktop_icon_at(const velocity_state *s, int x, int y)
{
    if (!s->setting_icons) {
        return -1;
    }
    for (int i = 0; i < VEL_DESK_ICONS; i++) {
        vel_rect r;
        vel_desktop_hit_rect(s, i, &r);
        if (vel_inside(x, y, &r)) {
            return i;
        }
    }
    return -1;
}

/* ---- window content geometry (window-relative coordinates) ---- */

/* Welcome window buttons: 0 = Open Terminal, 1 = About Cheater OS, 2 = Files */
static inline int
vel_welcome_button_rect(const vel_window *w, int b, vel_rect *r)
{
    int start = (w->w - 412) / 2;
    if (start < 16) {
        start = 16;
    }
    r->y = w->h - 44;
    r->h = 30;
    if (b == 0) {
        r->x = start;
        r->w = 152;
    } else if (b == 1) {
        r->x = start + 162;
        r->w = 152;
    } else if (b == 2) {
        r->x = start + 324;
        r->w = 88;
    } else {
        return 0;
    }
    return 1;
}

static inline int
vel_welcome_button_at(const vel_window *w, int rx, int ry)
{
    for (int b = 0; b < 3; b++) {
        vel_rect r;
        vel_welcome_button_rect(w, b, &r);
        if (vel_inside(rx, ry, &r)) {
            return b;
        }
    }
    return -1;
}

/* Settings geometry: 0 = Dim wallpaper, 1 = Desktop icons, 2 = 24-hour clock */
static inline void
vel_settings_metrics(const vel_window *w, int *cols, int *tw)
{
    int inner = w->w - 2 * VEL_SET_PAD;
    int c = (inner + VEL_SET_TILE_GAP) / (VEL_SET_TILE_MIN + VEL_SET_TILE_GAP);
    if (c < 1) {
        c = 1;
    }
    *cols = c;
    *tw = (inner - (c - 1) * VEL_SET_TILE_GAP) / c;
}

static inline void
vel_settings_back_rect(const vel_window *w, vel_rect *r)
{
    (void)w;
    r->x = 84;
    r->y = VEL_TITLEBAR_H + (VEL_SET_TB_H - 22) / 2;
    r->w = 24;
    r->h = 22;
}

/* Home tiles (row of pane tiles below the banner). */
static inline void
vel_settings_tile_rect(const vel_window *w, int i, vel_rect *r)
{
    int cols, tw;
    vel_settings_metrics(w, &cols, &tw);
    r->x = VEL_SET_PAD + (i % cols) * (tw + VEL_SET_TILE_GAP);
    r->y = VEL_TITLEBAR_H + 219;
    r->w = tw;
    r->h = VEL_SET_TILE_H;
}

/* Switch row rect (row 0..2), in the home card or the Appearance pane. */
static inline int
vel_settings_switch_row_rect(const vel_window *w, int row, vel_rect *r)
{
    int y;

    if (row < 0 || row > 2) {
        return 0;
    }
    if (w->settings_pane == VEL_SET_PANE_HOME) {
        y = VEL_TITLEBAR_H + 319;
    } else if (w->settings_pane == VEL_SET_PANE_APPEARANCE) {
        y = VEL_TITLEBAR_H + 104;
    } else {
        return 0;
    }
    r->x = VEL_SET_PAD;
    r->y = y + row * VEL_SET_ROW_SUB;
    r->w = w->w - 2 * VEL_SET_PAD;
    r->h = VEL_SET_ROW_SUB;
    return 1;
}

static inline int
vel_settings_switch_at(const vel_window *w, int rx, int ry)
{
    for (int row = 0; row < 3; row++) {
        vel_rect r;
        if (!vel_settings_switch_row_rect(w, row, &r)) {
            continue;
        }
        if (vel_inside(rx, ry, &r)) {
            return row;
        }
    }
    return -1;
}

/* Wallpaper swatches in the Desktop & Wallpaper pane. */
static inline void
vel_settings_swatch_rect(const vel_window *w, int i, vel_rect *r)
{
    int inner = w->w - 2 * VEL_SET_PAD;
    int sw = (inner - (VEL_WP_COUNT - 1) * VEL_SET_TILE_GAP) / VEL_WP_COUNT;
    r->x = VEL_SET_PAD + i * (sw + VEL_SET_TILE_GAP);
    r->y = VEL_TITLEBAR_H + 152;
    r->w = sw;
    r->h = 110;
}

/* ---- Files geometry (window-relative) ---- */

static inline int
vel_files_main_x(const vel_window *w)
{
    (void)w;
    return VEL_FILES_SIDEBAR_W + 1;
}

static inline int
vel_files_grid_top(const vel_window *w)
{
    (void)w;
    return VEL_TITLEBAR_H + VEL_FILES_TB_H + 1;
}

static inline int
vel_files_cols(const vel_window *w)
{
    int gw = w->w - vel_files_main_x(w);
    int cols = (gw - 2 * VEL_FILES_GRID_PAD + VEL_FILES_COL_GAP) /
               (VEL_FILES_CELL_MIN + VEL_FILES_COL_GAP);
    return cols > 0 ? cols : 1;
}

static inline int
vel_files_rows(const vel_window *w)
{
    int grid_h = w->h - vel_files_grid_top(w) - VEL_FILES_STATUS_H - 1;
    int rows = (grid_h - 2 * VEL_FILES_GRID_PAD + VEL_FILES_ROW_GAP) /
               (VEL_FILES_ITEM_H + VEL_FILES_ROW_GAP);
    return rows > 0 ? rows : 1;
}

static inline int
vel_files_cell_w(const vel_window *w)
{
    int gw = w->w - vel_files_main_x(w);
    int cols = vel_files_cols(w);
    int cw = ((gw - 2 * VEL_FILES_GRID_PAD) - (cols - 1) * VEL_FILES_COL_GAP) / cols;
    return cw > 8 ? cw : 8;
}

static inline int
vel_files_capacity(const vel_window *w)
{
    return vel_files_cols(w) * vel_files_rows(w);
}

static inline int
vel_files_max_rows(const vel_window *w)
{
    /* retained name: maximum number of grid entries that can be shown */
    return vel_files_capacity(w);
}

static inline int
vel_files_parent_shown(const vel_window *w)
{
    return w->files_dir[0] == '/' && w->files_dir[1] != '\0';
}

static inline int
vel_files_sidebar_shown(const vel_window *w)
{
    return w->w > VEL_FILES_SIDEBAR_W + 240;
}

static inline int
vel_files_sidebar_rect(const vel_window *w, int i, vel_rect *r)
{
    (void)w;
    if (i < 0 || i > 4) {
        return 0;
    }
    r->x = 12;
    r->y = VEL_TITLEBAR_H + 34 + i * 24;
    r->w = 156;
    r->h = 22;
    return 1;
}

static inline void
vel_files_back_rect(const vel_window *w, vel_rect *r)
{
    r->x = vel_files_main_x(w) + 12;
    r->y = VEL_TITLEBAR_H + (VEL_FILES_TB_H - 24) / 2;
    r->w = 26;
    r->h = 24;
}

static inline void
vel_files_forward_rect(const vel_window *w, vel_rect *r)
{
    vel_files_back_rect(w, r);
    r->x += 32;
}

/* Grid cell rect for a displayed item slot (0-based including ".."). */
static inline void
vel_files_cell_rect(const vel_window *w, int slot, vel_rect *r)
{
    int cols = vel_files_cols(w);
    int cw = vel_files_cell_w(w);
    int col = slot % cols;
    int row = slot / cols;
    r->x = vel_files_main_x(w) + VEL_FILES_GRID_PAD + col * (cw + VEL_FILES_COL_GAP);
    r->y = vel_files_grid_top(w) + VEL_FILES_GRID_PAD +
           row * (VEL_FILES_ITEM_H + VEL_FILES_ROW_GAP);
    r->w = cw;
    r->h = VEL_FILES_ITEM_H;
}

static inline void
vel_files_icon_rect(const vel_window *w, int slot, vel_rect *r)
{
    vel_rect cell;
    vel_files_cell_rect(w, slot, &cell);
    r->x = cell.x + (cell.w - VEL_FILES_ICON) / 2;
    r->y = cell.y + 4;
    r->w = VEL_FILES_ICON;
    r->h = VEL_FILES_ICON;
}

/* ---- modules ---- */

/* format.c */
void vel_civil_from_days(long days, int *year, int *month, int *day);
void vel_format_time(long epoch, int clock24, char *out, int cap);
void vel_format_date(long epoch, char *out, int cap);
void vel_format_datetime(long epoch, char *out, int cap);
long vel_minute_of(long epoch);

/* window.c */
int vel_win_find(velocity_state *s, vel_win_kind kind);
void vel_win_focus(velocity_state *s, int idx);
void vel_win_open(velocity_state *s, vel_win_kind kind);
void vel_win_close(velocity_state *s, int idx);
void vel_win_minimize(velocity_state *s, int idx);
void vel_win_toggle_maximize(velocity_state *s, int idx);
void vel_content_click(velocity_state *s, int idx, int rx, int ry);
void vel_mouse_move(velocity_state *s, int dx, int dy);
void vel_mouse_button(velocity_state *s, int left);
void vel_mouse_event(velocity_state *s, const struct cheater_input_event *ev);
void vel_update_active(velocity_state *s);

/* terminal.c */
void vel_term_init(velocity_state *s, vel_window *w);
void vel_term_print(velocity_state *s, vel_window *w, const char *text, int style);
void vel_term_enter(velocity_state *s, vel_window *w);
void vel_term_key(velocity_state *s, vel_window *w, char ch);

/* apps.c */
void vel_files_refresh(velocity_state *s, vel_window *w);
void vel_files_open_dir(velocity_state *s, vel_window *w, const char *dir);
void vel_files_status_size(velocity_state *s, vel_window *w, const char *name);
void vel_files_reset_status(vel_window *w);
void vel_files_click(velocity_state *s, vel_window *w, int rx, int ry);
void vel_settings_click(velocity_state *s, vel_window *w, int rx, int ry);

/* render.c */
void vel_wallpaper_generate(velocity_state *s);
const char *vel_wallpaper_name(int preset);
void vel_render(velocity_state *s);

/* main.c */
long vel_now_seconds(void);
int vel_host_open_fb(velocity_state *s);
int vel_load_assets(velocity_state *s);

#endif

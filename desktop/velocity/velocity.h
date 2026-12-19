/* Velocity: the Cheater OS desktop environment.
 *
 * velocityd is a freestanding Mach-O compositor.  It owns /dev/fb0 and
 * /dev/input0, draws every pixel with the cgfx software renderer, and keeps
 * its state in a small set of windows (Welcome, Terminal, Files, Settings and
 * About).  No libSystem, X11 or Wayland is involved.
 */
#ifndef VELOCITY_H
#define VELOCITY_H

#include <cheater/types.h>
#include <cheater/syscall.h>
#include <cheater/fb.h>
#include <cheater/input.h>
#include "cgfx.h"

#define VEL_MAX_WINDOWS 6
#define VEL_TITLEBAR_H 40

#define VEL_TERM_COLS 62
#define VEL_TERM_MAX_LINES 200
#define VEL_TERM_LINE_LEN 72

#define VEL_TERM_PROMPT "cheater:/$ "
#define VEL_TERM_PROMPT_LEN 11
#define VEL_TERM_INPUT_MAX (VEL_TERM_COLS - VEL_TERM_PROMPT_LEN - 1)

#define VEL_FILES_MAX_ENTRIES 40
#define VEL_FILES_NAME_LEN 48

#define VEL_DOCK_COUNT 4
#define VEL_DOCK_SLOT 58
#define VEL_DOCK_ICON 46
#define VEL_DOCK_H 68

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
} vel_window;

typedef struct {
    cgfx_canvas canvas;
    int sw, sh;
    cheater_uint32_t *screen; /* framebuffer-sized XRGB buffer */
    int fb_fd;
    int input_fd;
    struct cheater_fb_info fb_info;

    cgfx_image wallpaper;
    cgfx_image logo;       /* 420px wide */
    cgfx_image logo_small; /* 220px wide */
    cgfx_image logo_top;   /* 86px wide, for the menu bar */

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

/* ---- shared layout geometry (used by both hit testing and rendering) ---- */

static inline void
vel_dock_rect(const velocity_state *s, vel_rect *r)
{
    r->w = VEL_DOCK_COUNT * VEL_DOCK_SLOT + 24;
    r->h = VEL_DOCK_H;
    r->x = (s->sw - r->w) / 2;
    r->y = s->sh - r->h - 14;
}

static inline void
vel_dock_slot_rect(const velocity_state *s, int i, vel_rect *r)
{
    vel_rect d;
    vel_dock_rect(s, &d);
    r->x = d.x + 12 + i * VEL_DOCK_SLOT;
    r->y = d.y;
    r->w = VEL_DOCK_SLOT;
    r->h = d.h;
}

static inline void
vel_dock_icon_rect(const velocity_state *s, int i, vel_rect *r)
{
    vel_rect slot;
    vel_dock_slot_rect(s, i, &slot);
    r->x = slot.x + (VEL_DOCK_SLOT - VEL_DOCK_ICON) / 2;
    r->y = slot.y + 9;
    r->w = VEL_DOCK_ICON;
    r->h = VEL_DOCK_ICON;
}

static inline int
vel_dock_at(const velocity_state *s, int x, int y)
{
    for (int i = 0; i < VEL_DOCK_COUNT; i++) {
        vel_rect r;
        vel_dock_slot_rect(s, i, &r);
        if (vel_inside(x, y, &r)) {
            return i;
        }
    }
    return -1;
}

/* Desktop icons, column on the left */
static inline void
vel_desktop_tile_rect(int i, vel_rect *r)
{
    r->x = 24;
    r->y = 62 + i * 96;
    r->w = 52;
    r->h = 52;
}

static inline void
vel_desktop_hit_rect(int i, vel_rect *r)
{
    r->x = 12;
    r->y = 62 + i * 96;
    r->w = 76;
    r->h = 82;
}

static inline int
vel_desktop_icon_at(const velocity_state *s, int x, int y)
{
    if (!s->setting_icons) {
        return -1;
    }
    for (int i = 0; i < 3; i++) {
        vel_rect r;
        vel_desktop_hit_rect(i, &r);
        if (vel_inside(x, y, &r)) {
            return i;
        }
    }
    return -1;
}

/* Welcome window buttons: 0 = Open Terminal, 1 = About Cheater OS, 2 = Files */
static inline int
vel_welcome_button_rect(const vel_window *w, int b, vel_rect *r)
{
    r->y = w->h - 48;
    r->h = 32;
    if (b == 0) {
        r->x = 28;
        r->w = 160;
    } else if (b == 1) {
        r->x = 200;
        r->w = 176;
    } else if (b == 2) {
        r->x = 388;
        r->w = 144;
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

/* Settings rows: 0 = Dim wallpaper, 1 = Desktop icons, 2 = 24-hour clock */
static inline int
vel_settings_row_rect(const vel_window *w, int row, vel_rect *r)
{
    if (row < 0 || row > 2) {
        return 0;
    }
    r->x = 20;
    r->y = 80 + row * 64;
    r->w = w->w - 40;
    r->h = 54;
    return 1;
}

static inline int
vel_settings_row_at(const vel_window *w, int rx, int ry)
{
    for (int row = 0; row < 3; row++) {
        vel_rect r;
        vel_settings_row_rect(w, row, &r);
        if (vel_inside(rx, ry, &r)) {
            return row;
        }
    }
    return -1;
}

/* Files window layout */
#define VEL_FILES_SIDEBAR_W 150

static inline int
vel_files_max_rows(const vel_window *w)
{
    int rows = (w->h - 26 - 80) / 28;
    return rows > 0 ? rows : 1;
}

static inline int
vel_files_parent_shown(const vel_window *w)
{
    return w->files_dir[0] == '/' && w->files_dir[1] != '\0';
}

static inline int
vel_files_sidebar_rect(const vel_window *w, int i, vel_rect *r)
{
    (void)w;
    if (i < 0 || i > 4) {
        return 0;
    }
    r->x = 10;
    r->y = 52 + i * 36;
    r->w = 132;
    r->h = 32;
    return 1;
}

static inline int
vel_files_row_rect(const vel_window *w, int row, vel_rect *r)
{
    if (row < 0 || row >= vel_files_max_rows(w)) {
        return 0;
    }
    r->x = 158;
    r->y = 80 + row * 28;
    r->w = w->w - 170;
    r->h = 26;
    return 1;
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
void vel_files_click(velocity_state *s, vel_window *w, int rx, int ry);

/* render.c */
void vel_render(velocity_state *s);

/* main.c */
long vel_now_seconds(void);
int vel_host_open_fb(velocity_state *s);
int vel_load_assets(velocity_state *s);

#endif

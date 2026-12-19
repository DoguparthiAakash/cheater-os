/* Velocity window manager and mouse dispatch. */
#include "velocity.h"

static void
default_bounds(velocity_state *s, vel_win_kind kind, int *x, int *y,
               int *w, int *h)
{
    int ox = 0, oy = 0, ow = 0, oh = 0;

    switch (kind) {
    case VEL_WIN_WELCOME:
        ow = 560; oh = 392;
        ox = (s->sw - 1148) / 2 + 30;
        oy = 104;
        break;
    case VEL_WIN_TERMINAL:
        ow = 560; oh = 400;
        ox = (s->sw - 1148) / 2 + 30 + 588;
        oy = 96;
        break;
    case VEL_WIN_FILES:
        ow = 580; oh = 400;
        ox = (s->sw - ow) / 2;
        oy = 170;
        break;
    case VEL_WIN_SETTINGS:
        ow = 480; oh = 360;
        ox = (s->sw - ow) / 2;
        oy = 192;
        break;
    case VEL_WIN_ABOUT:
        ow = 500; oh = 400;
        ox = (s->sw - ow) / 2;
        oy = 144;
        break;
    default:
        break;
    }
    if (s->sw < 1180 && kind == VEL_WIN_TERMINAL) {
        ox = (s->sw - ow) / 2 + 60;
    }
    if (s->sw < 1180 && kind == VEL_WIN_WELCOME) {
        ox = (s->sw - ow) / 2 - 40;
    }
    if (ox < 4) {
        ox = 4;
    }
    if (ox + ow > s->sw - 4) {
        ox = s->sw - ow - 4;
    }
    if (oy < 36) {
        oy = 36;
    }
    if (oy + oh > s->sh - 88) {
        oy = s->sh - 88 - oh;
        if (oy < 36) {
            oy = 36;
        }
    }
    *x = ox;
    *y = oy;
    *w = ow;
    *h = oh;
}

int
vel_win_find(velocity_state *s, vel_win_kind kind)
{
    for (int i = 0; i < VEL_MAX_WINDOWS; i++) {
        if (s->wins[i].open && s->wins[i].kind == kind) {
            return i;
        }
    }
    return -1;
}

void
vel_update_active(velocity_state *s)
{
    int best = -1;
    int best_z = -1;

    for (int i = 0; i < VEL_MAX_WINDOWS; i++) {
        vel_window *w = &s->wins[i];
        if (w->open && !w->minimized && w->z > best_z) {
            best_z = w->z;
            best = i;
        }
    }
    s->active_win = best;
}

void
vel_win_focus(velocity_state *s, int idx)
{
    if (idx < 0 || idx >= VEL_MAX_WINDOWS) {
        return;
    }
    vel_window *w = &s->wins[idx];
    if (!w->open) {
        return;
    }
    w->minimized = 0;
    w->z = ++s->top_z;
    s->active_win = idx;
    s->dirty = 1;
}

void
vel_win_open(velocity_state *s, vel_win_kind kind)
{
    int idx = vel_win_find(s, kind);
    if (idx >= 0) {
        vel_win_focus(s, idx);
        return;
    }
    for (int i = 0; i < VEL_MAX_WINDOWS; i++) {
        if (!s->wins[i].open) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return;
    }
    vel_window *w = &s->wins[idx];
    cheater_memset(w, 0, sizeof(*w));
    w->open = 1;
    w->kind = kind;
    default_bounds(s, kind, &w->x, &w->y, &w->w, &w->h);
    w->restore_x = w->x;
    w->restore_y = w->y;
    w->restore_w = w->w;
    w->restore_h = w->h;
    w->z = ++s->top_z;
    s->active_win = idx;

    if (kind == VEL_WIN_TERMINAL) {
        vel_term_init(s, w);
    } else if (kind == VEL_WIN_FILES) {
        vel_files_open_dir(s, w, "/");
    }
    s->dirty = 1;
}

void
vel_win_close(velocity_state *s, int idx)
{
    if (idx < 0 || idx >= VEL_MAX_WINDOWS) {
        return;
    }
    s->wins[idx].open = 0;
    s->wins[idx].minimized = 0;
    if (s->drag_win == idx) {
        s->drag_win = -1;
        s->dragging = 0;
    }
    if (s->active_win == idx) {
        vel_update_active(s);
    }
    s->dirty = 1;
}

void
vel_win_minimize(velocity_state *s, int idx)
{
    if (idx < 0 || idx >= VEL_MAX_WINDOWS || !s->wins[idx].open) {
        return;
    }
    s->wins[idx].minimized = 1;
    if (s->drag_win == idx) {
        s->drag_win = -1;
        s->dragging = 0;
    }
    if (s->active_win == idx) {
        vel_update_active(s);
    }
    s->dirty = 1;
}

void
vel_win_toggle_maximize(velocity_state *s, int idx)
{
    vel_window *w;

    if (idx < 0 || idx >= VEL_MAX_WINDOWS || !s->wins[idx].open) {
        return;
    }
    w = &s->wins[idx];
    if (!w->maximized) {
        w->restore_x = w->x;
        w->restore_y = w->y;
        w->restore_w = w->w;
        w->restore_h = w->h;
        w->x = 8;
        w->y = 36;
        w->w = s->sw - 16;
        w->h = s->sh - 36 - 14 - VEL_DOCK_H - 10;
        w->maximized = 1;
    } else {
        w->x = w->restore_x;
        w->y = w->restore_y;
        w->w = w->restore_w;
        w->h = w->restore_h;
        w->maximized = 0;
    }
    if (s->drag_win == idx) {
        s->drag_win = -1;
        s->dragging = 0;
    }
    s->dirty = 1;
}

void
vel_content_click(velocity_state *s, int idx, int rx, int ry)
{
    vel_window *w = &s->wins[idx];

    switch (w->kind) {
    case VEL_WIN_WELCOME: {
        int b = vel_welcome_button_at(w, rx, ry);
        if (b == 0) {
            vel_win_open(s, VEL_WIN_TERMINAL);
        } else if (b == 1) {
            vel_win_open(s, VEL_WIN_ABOUT);
        } else if (b == 2) {
            vel_win_open(s, VEL_WIN_FILES);
        }
        break;
    }
    case VEL_WIN_SETTINGS: {
        int row = vel_settings_row_at(w, rx, ry);
        if (row == 0) {
            s->setting_dim = !s->setting_dim;
        } else if (row == 1) {
            s->setting_icons = !s->setting_icons;
        } else if (row == 2) {
            s->setting_clock24 = !s->setting_clock24;
        }
        break;
    }
    case VEL_WIN_FILES:
        vel_files_click(s, w, rx, ry);
        break;
    default:
        break;
    }
    s->dirty = 1;
}

static int
win_top_at(velocity_state *s, int mx, int my)
{
    int best = -1;
    int best_z = -1;

    for (int i = 0; i < VEL_MAX_WINDOWS; i++) {
        vel_window *w = &s->wins[i];
        if (!w->open || w->minimized) {
            continue;
        }
        if (mx >= w->x && my >= w->y && mx < w->x + w->w &&
            my < w->y + w->h && w->z > best_z) {
            best_z = w->z;
            best = i;
        }
    }
    return best;
}

void
vel_mouse_move(velocity_state *s, int dx, int dy)
{
    int nx = s->mouse_x + dx;
    int ny = s->mouse_y - dy; /* PS/2 Y is positive upwards */

    if (nx < 0) {
        nx = 0;
    }
    if (nx > s->sw - 1) {
        nx = s->sw - 1;
    }
    if (ny < 0) {
        ny = 0;
    }
    if (ny > s->sh - 1) {
        ny = s->sh - 1;
    }
    if (s->dragging && s->drag_win >= 0) {
        vel_window *w = &s->wins[s->drag_win];
        if (w->open && !w->maximized) {
            int x = nx - s->drag_off_x;
            int y = ny - s->drag_off_y;
            if (x < -w->w + 120) {
                x = -w->w + 120;
            }
            if (x > s->sw - 120) {
                x = s->sw - 120;
            }
            if (y < 34) {
                y = 34;
            }
            if (y > s->sh - 48) {
                y = s->sh - 48;
            }
            w->x = x;
            w->y = y;
        }
    }
    s->mouse_x = nx;
    s->mouse_y = ny;
    s->dirty = 1;
}

void
vel_mouse_button(velocity_state *s, int left)
{
    if (!left) {
        s->dragging = 0;
        s->drag_win = -1;
        s->dirty = 1;
        return;
    }

    int mx = s->mouse_x;
    int my = s->mouse_y;
    int idx = win_top_at(s, mx, my);
    if (idx >= 0) {
        vel_window *w = &s->wins[idx];
        int rx = mx - w->x;
        int ry = my - w->y;
        if (ry >= 8 && ry <= 34) {
            if (rx >= 10 && rx < 34) {
                vel_win_close(s, idx);
                return;
            }
            if (rx >= 34 && rx < 58) {
                vel_win_minimize(s, idx);
                return;
            }
            if (rx >= 58 && rx < 82) {
                vel_win_focus(s, idx);
                vel_win_toggle_maximize(s, idx);
                return;
            }
        }
        if (ry < VEL_TITLEBAR_H) {
            vel_win_focus(s, idx);
            if (!w->maximized) {
                s->dragging = 1;
                s->drag_win = idx;
                s->drag_off_x = rx;
                s->drag_off_y = ry;
            }
            return;
        }
        vel_win_focus(s, idx);
        vel_content_click(s, idx, rx, ry);
        return;
    }

    int dock = vel_dock_at(s, mx, my);
    if (dock >= 0) {
        switch (dock) {
        case 0:
            vel_win_open(s, VEL_WIN_TERMINAL);
            break;
        case 1:
            vel_win_open(s, VEL_WIN_FILES);
            break;
        case 2:
            vel_win_open(s, VEL_WIN_SETTINGS);
            break;
        case 3:
            vel_win_open(s, VEL_WIN_ABOUT);
            break;
        default:
            break;
        }
        return;
    }

    int icon = vel_desktop_icon_at(s, mx, my);
    if (icon >= 0) {
        if (icon == 0) {
            int f = vel_win_find(s, VEL_WIN_FILES);
            if (f >= 0) {
                vel_win_focus(s, f);
                vel_files_open_dir(s, &s->wins[f], "/");
            } else {
                vel_win_open(s, VEL_WIN_FILES);
            }
        } else if (icon == 1) {
            vel_win_open(s, VEL_WIN_TERMINAL);
        } else {
            vel_win_open(s, VEL_WIN_ABOUT);
        }
        return;
    }

    /* Click on empty desktop: no active window. */
    s->active_win = -1;
    s->dirty = 1;
}

void
vel_mouse_event(velocity_state *s, const struct cheater_input_event *ev)
{
    int left;

    if (ev->type != CHEATER_INPUT_MOUSE) {
        return;
    }
    if (ev->dx || ev->dy) {
        vel_mouse_move(s, ev->dx, ev->dy);
    }
    left = (int)(ev->code & 1);
    if (left && !s->mouse_left) {
        s->mouse_left = 1;
        vel_mouse_button(s, 1);
    } else if (!left && s->mouse_left) {
        s->mouse_left = 0;
        vel_mouse_button(s, 0);
    } else if (ev->dx || ev->dy || ev->code) {
        s->dirty = 1;
    }
}

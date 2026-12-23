/* Files application: a read-only browser for the CheaterFS root. */
#include "velocity.h"

static void
append_str(char *dst, int cap, const char *src)
{
    int n = (int)cheater_strlen(dst);
    while (*src && n + 1 < cap) {
        dst[n++] = *src++;
    }
    dst[n] = '\0';
}

static void
join_path(const char *dir, const char *name, char *out, int cap)
{
    int n = 0;
    if (cheater_strcmp(dir, "/") == 0) {
        out[n++] = '/';
    } else {
        for (const char *p = dir; *p && n + 2 < cap; p++) {
            out[n++] = *p;
        }
        out[n++] = '/';
    }
    for (const char *p = name; *p && n + 1 < cap; p++) {
        out[n++] = *p;
    }
    out[n] = '\0';
}

void
vel_files_open_dir(velocity_state *s, vel_window *w, const char *dir)
{
    char clean[256];
    int n = 0;

    (void)s;
    if (!dir || !dir[0]) {
        dir = "/";
    }
    while (dir[n] && n < 254) {
        clean[n] = dir[n];
        n++;
    }
    clean[n] = '\0';
    if (clean[0] != '/') {
        /* All callers pass absolute paths; repair just in case. */
        char tmp[256];
        tmp[0] = '/';
        cheater_strncpy(tmp + 1, clean, sizeof(tmp) - 1);
        cheater_strncpy(clean, tmp, sizeof(clean));
    }
    while (n > 1 && clean[n - 1] == '/') {
        clean[--n] = '\0';
    }
    cheater_strncpy(w->files_dir, clean, sizeof(w->files_dir));
    w->files_selected = -1;
    vel_files_refresh(s, w);
}

void
vel_files_refresh(velocity_state *s, vel_window *w)
{
    int fd;
    char buf[4096];
    cheater_off_t base = 0;

    (void)s;
    w->files_count = 0;
    w->files_selected = -1;
    w->files_status[0] = '\0';
    fd = cheater_open(w->files_dir, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        append_str(w->files_status, sizeof(w->files_status), "Cannot open ");
        append_str(w->files_status, sizeof(w->files_status), w->files_dir);
        return;
    }
    for (;;) {
        long n = cheater_getdirentries64(fd, buf, sizeof(buf), &base);
        long off = 0;
        if (n <= 0) {
            break;
        }
        while (off < n) {
            struct cheater_dirent64 *d =
                (struct cheater_dirent64 *)(buf + off);
            if (d->d_reclen == 0) {
                break;
            }
            const char *name = d->d_name;
            if (!(name[0] == '.' && name[1] == '\0') &&
                !(name[0] == '.' && name[1] == '.' && name[2] == '\0') &&
                w->files_count < VEL_FILES_MAX_ENTRIES) {
                int idx = w->files_count++;
                cheater_strncpy(w->files_entries[idx], name,
                                VEL_FILES_NAME_LEN);
                w->files_entries[idx][VEL_FILES_NAME_LEN - 1] = '\0';
                w->files_is_dir[idx] =
                    (d->d_type == CHEATER_DT_DIR) ? 1 : 0;
            }
            off += d->d_reclen;
        }
    }
    cheater_close(fd);

    /* Insertion sort: directories first, then names alphabetically. */
    for (int i = 1; i < w->files_count; i++) {
        char name[VEL_FILES_NAME_LEN];
        unsigned char isdir = w->files_is_dir[i];
        int j = i - 1;
        cheater_strncpy(name, w->files_entries[i], sizeof(name));
        while (j >= 0) {
            int before;
            if (w->files_is_dir[j] != isdir) {
                before = w->files_is_dir[j] > isdir;
            } else {
                before = cheater_strcmp(w->files_entries[j], name) > 0;
            }
            if (!before) {
                break;
            }
            cheater_strncpy(w->files_entries[j + 1], w->files_entries[j],
                            VEL_FILES_NAME_LEN);
            w->files_is_dir[j + 1] = w->files_is_dir[j];
            j--;
        }
        cheater_strncpy(w->files_entries[j + 1], name, VEL_FILES_NAME_LEN);
        w->files_is_dir[j + 1] = isdir;
    }

    cheater_itoa(w->files_count, w->files_status, 10);
    append_str(w->files_status, sizeof(w->files_status), " items in ");
    append_str(w->files_status, sizeof(w->files_status), w->files_dir);
}

void
vel_files_status_size(velocity_state *s, vel_window *w, const char *name)
{
    char path[320];
    int fd;
    char buf[512];
    long total = 0;
    long n;

    (void)s;
    join_path(w->files_dir, name, path, sizeof(path));
    fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    w->files_status[0] = '\0';
    if (fd < 0) {
        append_str(w->files_status, sizeof(w->files_status), name);
        append_str(w->files_status, sizeof(w->files_status), " - unreadable");
        return;
    }
    while ((n = cheater_read(fd, buf, sizeof(buf))) > 0) {
        total += n;
    }
    cheater_close(fd);
    append_str(w->files_status, sizeof(w->files_status), name);
    append_str(w->files_status, sizeof(w->files_status), " - ");
    append_str(w->files_status, sizeof(w->files_status),
               cheater_itoa(total, buf, 10));
    append_str(w->files_status, sizeof(w->files_status), " bytes");
}

static const char *const sidebar_dirs[5] = {
    "/", "/etc", "/bin", "/usr/bin", "/usr/share/velocity"
};

static void
go_parent(velocity_state *s, vel_window *w)
{
    char parent[256];
    int n = (int)cheater_strlen(w->files_dir);

    while (n > 1 && w->files_dir[n - 1] == '/') {
        n--;
    }
    while (n > 1 && w->files_dir[n - 1] != '/') {
        n--;
    }
    if (n > 1) {
        n--;
    }
    if (n <= 0) {
        n = 1;
    }
    if (n >= (int)sizeof(parent)) {
        n = (int)sizeof(parent) - 1;
    }
    cheater_memcpy(parent, w->files_dir, (cheater_size_t)n);
    parent[n] = '\0';
    if (parent[0] != '/') {
        parent[0] = '/';
        parent[1] = '\0';
    }
    vel_files_open_dir(s, w, parent);
}

void
vel_files_click(velocity_state *s, vel_window *w, int rx, int ry)
{
    /* Toolbar back button navigates to the parent directory. */
    if (w->files_dir[1] != '\0') {
        vel_rect back;
        vel_files_back_rect(w, &back);
        if (vel_inside(rx, ry, &back)) {
            go_parent(s, w);
            return;
        }
    }

    if (vel_files_sidebar_shown(w)) {
        for (int i = 0; i < 5; i++) {
            vel_rect r;
            if (!vel_files_sidebar_rect(w, i, &r)) {
                continue;
            }
            if (vel_inside(rx, ry, &r)) {
                vel_files_open_dir(s, w, sidebar_dirs[i]);
                return;
            }
        }
    }

    int parent = vel_files_parent_shown(w);
    int capacity = vel_files_capacity(w);
    int total = w->files_count + (parent ? 1 : 0);
    if (total > capacity) {
        total = capacity;
    }
    for (int slot = 0; slot < total; slot++) {
        vel_rect r;
        vel_files_cell_rect(w, slot, &r);
        if (!vel_inside(rx, ry, &r)) {
            continue;
        }
        if (parent && slot == 0) {
            go_parent(s, w);
            return;
        }
        int idx = slot - (parent ? 1 : 0);
        if (idx < 0 || idx >= w->files_count) {
            return;
        }
        if (w->files_is_dir[idx]) {
            char next[320];
            join_path(w->files_dir, w->files_entries[idx], next,
                      sizeof(next));
            vel_files_open_dir(s, w, next);
            return;
        }
        w->files_selected = idx;
        vel_files_status_size(s, w, w->files_entries[idx]);
        return;
    }
}

void
vel_settings_click(velocity_state *s, vel_window *w, int rx, int ry)
{
    if (w->settings_pane != VEL_SET_PANE_HOME) {
        vel_rect back;
        vel_settings_back_rect(w, &back);
        if (vel_inside(rx, ry, &back)) {
            w->settings_pane = VEL_SET_PANE_HOME;
            return;
        }
    }

    if (w->settings_pane == VEL_SET_PANE_HOME) {
        for (int i = 0; i < 3; i++) {
            vel_rect r;
            vel_settings_tile_rect(w, i, &r);
            if (!vel_inside(rx, ry, &r)) {
                continue;
            }
            if (i == 0) {
                w->settings_pane = VEL_SET_PANE_APPEARANCE;
            } else if (i == 1) {
                w->settings_pane = VEL_SET_PANE_WALLPAPER;
            } else {
                vel_win_open(s, VEL_WIN_ABOUT);
            }
            return;
        }
    } else if (w->settings_pane == VEL_SET_PANE_WALLPAPER) {
        for (int i = 0; i < VEL_WP_COUNT; i++) {
            vel_rect r;
            vel_settings_swatch_rect(w, i, &r);
            if (vel_inside(rx, ry, &r)) {
                s->setting_wallpaper = i;
                return;
            }
        }
    }

    int row = vel_settings_switch_at(w, rx, ry);
    if (row == 0) {
        s->setting_dim = !s->setting_dim;
    } else if (row == 1) {
        s->setting_icons = !s->setting_icons;
    } else if (row == 2) {
        s->setting_clock24 = !s->setting_clock24;
    }
}

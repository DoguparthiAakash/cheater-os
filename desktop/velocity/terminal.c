/* Velocity Terminal: an in-desktop shell backed by the real Cheater OS VFS. */
#include "velocity.h"

static void
term_add_line(vel_window *w, const char *text, int len, int style)
{
    if (len > VEL_TERM_COLS) {
        len = VEL_TERM_COLS;
    }
    if (w->term_line_count >= VEL_TERM_MAX_LINES) {
        for (int i = 1; i < VEL_TERM_MAX_LINES; i++) {
            cheater_memcpy(w->term_lines[i - 1], w->term_lines[i],
                           VEL_TERM_LINE_LEN);
            w->term_style[i - 1] = w->term_style[i];
        }
        w->term_line_count = VEL_TERM_MAX_LINES - 1;
    }
    int idx = w->term_line_count++;
    for (int i = 0; i < len; i++) {
        w->term_lines[idx][i] = text[i];
    }
    w->term_lines[idx][len] = '\0';
    w->term_style[idx] = (unsigned char)style;
}

void
vel_term_print(velocity_state *s, vel_window *w, const char *text, int style)
{
    const char *p = text;
    (void)s;

    if (!text) {
        return;
    }
    if (!*p) {
        term_add_line(w, "", 0, style);
        return;
    }
    while (*p) {
        const char *nl = cheater_strchr(p, '\n');
        int len = nl ? (int)(nl - p) : (int)cheater_strlen(p);
        int off = 0;
        if (len == 0) {
            term_add_line(w, "", 0, style);
        }
        while (len > 0) {
            int chunk = len > VEL_TERM_COLS ? VEL_TERM_COLS : len;
            term_add_line(w, p + off, chunk, style);
            off += chunk;
            len -= chunk;
        }
        if (!nl) {
            break;
        }
        p = nl + 1;
    }
}

void
vel_term_init(velocity_state *s, vel_window *w)
{
    w->term_line_count = 0;
    w->term_input_len = 0;
    w->term_input[0] = '\0';
    vel_term_print(s, w, "Cheater OS 0.1.0 - Velocity Terminal", VEL_LINE_ACCENT);
    vel_term_print(s, w, "Type 'help' for commands, or click the dock to switch apps.",
                   VEL_LINE_MUTED);
    vel_term_print(s, w, "", VEL_LINE_NORMAL);
}

static void
build_path(const char *arg, char *out, int cap)
{
    int n = 0;
    if (arg[0] != '/') {
        out[n++] = '/';
    }
    for (const char *p = arg; *p && n + 1 < cap; p++) {
        out[n++] = *p;
    }
    if (n == 0) {
        out[n++] = '/';
    }
    out[n] = '\0';
}

static void
append_limited(char *dst, int cap, const char *src)
{
    int n = (int)cheater_strlen(dst);
    while (*src && n + 1 < cap) {
        dst[n++] = *src++;
    }
    dst[n] = '\0';
}

static void
cmd_ls(velocity_state *s, vel_window *w, const char *arg)
{
    char path[256];
    char buf[4096];
    char line[80];
    cheater_off_t base = 0;
    int fd;

    if (!arg || !arg[0]) {
        cheater_strncpy(path, "/", sizeof(path));
    } else {
        build_path(arg, path, sizeof(path));
    }
    fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        char msg[300];
        cheater_strcpy(msg, "ls: cannot open ");
        append_limited(msg, sizeof(msg), path);
        vel_term_print(s, w, msg, VEL_LINE_ERROR);
        return;
    }
    line[0] = '\0';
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
                !(name[0] == '.' && name[1] == '.' && name[2] == '\0')) {
                char item[80];
                int ilen = 0;
                for (const char *p = name; *p && ilen < 60; p++) {
                    item[ilen++] = *p;
                }
                if (d->d_type == CHEATER_DT_DIR && ilen < 78) {
                    item[ilen++] = '/';
                }
                item[ilen] = '\0';
                if ((int)cheater_strlen(line) + ilen + 2 > VEL_TERM_COLS) {
                    vel_term_print(s, w, line, VEL_LINE_NORMAL);
                    line[0] = '\0';
                }
                if (line[0]) {
                    append_limited(line, sizeof(line), "  ");
                }
                append_limited(line, sizeof(line), item);
            }
            off += d->d_reclen;
        }
    }
    if (line[0]) {
        vel_term_print(s, w, line, VEL_LINE_NORMAL);
    }
    cheater_close(fd);
}

static void
cmd_cat(velocity_state *s, vel_window *w, const char *arg)
{
    char path[256];
    char buf[4097];
    int fd;
    long total = 0;
    long n;

    if (!arg || !arg[0]) {
        vel_term_print(s, w, "usage: cat FILE", VEL_LINE_ERROR);
        return;
    }
    build_path(arg, path, sizeof(path));
    fd = cheater_open(path, CHEATER_O_RDONLY, 0);
    if (fd < 0) {
        char msg[300];
        cheater_strcpy(msg, "cat: ");
        append_limited(msg, sizeof(msg), path);
        append_limited(msg, sizeof(msg), ": not found");
        vel_term_print(s, w, msg, VEL_LINE_ERROR);
        return;
    }
    while (total < 4096 && (n = cheater_read(fd, buf + total,
                                             (cheater_size_t)(4096 - total))) > 0) {
        total += n;
    }
    cheater_close(fd);
    buf[total] = '\0';
    if (total > 0) {
        vel_term_print(s, w, buf, VEL_LINE_NORMAL);
    }
}

static void
cmd_help(velocity_state *s, vel_window *w)
{
    vel_term_print(s, w,
        "Velocity Terminal commands:\n"
        "  help                 show this help\n"
        "  echo ARG...          print arguments\n"
        "  pwd                  print working directory\n"
        "  ls [DIR]             list a directory\n"
        "  cat FILE             print a file\n"
        "  date                 show the current date and time\n"
        "  whoami               print the current user\n"
        "  uname                print system identity\n"
        "  cheaterfetch         show system information\n"
        "  clear                clear the terminal\n"
        "  open APP             open terminal, files, settings, about, welcome\n"
        "  exit                 close the terminal window",
        VEL_LINE_NORMAL);
}

static void
cmd_fetch(velocity_state *s, vel_window *w)
{
    vel_term_print(s, w, "  /\\_/\\     Cheater OS 0.1.0", VEL_LINE_ACCENT);
    vel_term_print(s, w, " ( o.o )    Engineered for Speed.", VEL_LINE_ACCENT);
    vel_term_print(s, w, "  > ^ <     Kernel  XNU 8020.140.41", VEL_LINE_NORMAL);
    vel_term_print(s, w, "            Platform  x86_64 UEFI (QEMU)", VEL_LINE_NORMAL);
    vel_term_print(s, w, "            Desktop   Velocity 0.1", VEL_LINE_NORMAL);
    vel_term_print(s, w, "            Display   1280 x 800 XRGB", VEL_LINE_NORMAL);
    vel_term_print(s, w, "            Input     PS/2 keyboard + mouse", VEL_LINE_NORMAL);
}

static void
vel_term_exec(velocity_state *s, vel_window *w, const char *line)
{
    char copy[160];
    char *argv[16];
    int argc = 0;
    char *p = copy;

    cheater_strncpy(copy, line, sizeof(copy) - 1);
    copy[sizeof(copy) - 1] = '\0';
    while (*p && argc < 15) {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (!*p) {
            break;
        }
        argv[argc++] = p;
        while (*p && *p != ' ' && *p != '\t') {
            p++;
        }
        if (*p) {
            *p++ = '\0';
        }
    }
    argv[argc] = CHEATER_NULL;
    if (argc == 0) {
        return;
    }

    const char *cmd = argv[0];
    if (cheater_strcmp(cmd, "help") == 0) {
        cmd_help(s, w);
    } else if (cheater_strcmp(cmd, "echo") == 0) {
        char out[256];
        out[0] = '\0';
        for (int i = 1; i < argc; i++) {
            if (i > 1) {
                append_limited(out, sizeof(out), " ");
            }
            append_limited(out, sizeof(out), argv[i]);
        }
        vel_term_print(s, w, out, VEL_LINE_NORMAL);
    } else if (cheater_strcmp(cmd, "pwd") == 0) {
        vel_term_print(s, w, "/", VEL_LINE_NORMAL);
    } else if (cheater_strcmp(cmd, "ls") == 0) {
        cmd_ls(s, w, argc > 1 ? argv[1] : CHEATER_NULL);
    } else if (cheater_strcmp(cmd, "cat") == 0) {
        cmd_cat(s, w, argc > 1 ? argv[1] : CHEATER_NULL);
    } else if (cheater_strcmp(cmd, "clear") == 0) {
        w->term_line_count = 0;
    } else if (cheater_strcmp(cmd, "date") == 0) {
        char buf[80];
        vel_format_datetime(vel_now_seconds(), buf, sizeof(buf));
        vel_term_print(s, w, buf, VEL_LINE_NORMAL);
    } else if (cheater_strcmp(cmd, "whoami") == 0) {
        vel_term_print(s, w, "root", VEL_LINE_NORMAL);
    } else if (cheater_strcmp(cmd, "uname") == 0) {
        vel_term_print(s, w,
            "Cheater OS 0.1.0 cheater x86_64 XNU 8020.140.41",
            VEL_LINE_NORMAL);
    } else if (cheater_strcmp(cmd, "cheaterfetch") == 0) {
        cmd_fetch(s, w);
    } else if (cheater_strcmp(cmd, "open") == 0) {
        const char *what = argc > 1 ? argv[1] : "";
        if (cheater_strcmp(what, "terminal") == 0) {
            vel_win_open(s, VEL_WIN_TERMINAL);
        } else if (cheater_strcmp(what, "files") == 0) {
            vel_win_open(s, VEL_WIN_FILES);
        } else if (cheater_strcmp(what, "settings") == 0) {
            vel_win_open(s, VEL_WIN_SETTINGS);
        } else if (cheater_strcmp(what, "about") == 0) {
            vel_win_open(s, VEL_WIN_ABOUT);
        } else if (cheater_strcmp(what, "welcome") == 0) {
            vel_win_open(s, VEL_WIN_WELCOME);
        } else {
            vel_term_print(s, w,
                "usage: open terminal|files|settings|about|welcome",
                VEL_LINE_ERROR);
        }
    } else if (cheater_strcmp(cmd, "about") == 0) {
        vel_win_open(s, VEL_WIN_ABOUT);
    } else if (cheater_strcmp(cmd, "files") == 0) {
        vel_win_open(s, VEL_WIN_FILES);
    } else if (cheater_strcmp(cmd, "settings") == 0) {
        vel_win_open(s, VEL_WIN_SETTINGS);
    } else if (cheater_strcmp(cmd, "terminal") == 0) {
        vel_win_open(s, VEL_WIN_TERMINAL);
    } else if (cheater_strcmp(cmd, "exit") == 0) {
        vel_win_close(s, (int)(w - s->wins));
    } else {
        char msg[200];
        cheater_strcpy(msg, "csh-cheater: ");
        append_limited(msg, sizeof(msg), cmd);
        append_limited(msg, sizeof(msg), ": command not found");
        vel_term_print(s, w, msg, VEL_LINE_ERROR);
    }
}

void
vel_term_enter(velocity_state *s, vel_window *w)
{
    char echo[VEL_TERM_LINE_LEN];
    char cmd[VEL_TERM_LINE_LEN];
    int n = 0;

    for (int i = 0; i < VEL_TERM_PROMPT_LEN && n < VEL_TERM_LINE_LEN - 1; i++) {
        echo[n++] = VEL_TERM_PROMPT[i];
    }
    int clen = w->term_input_len;
    if (clen > VEL_TERM_LINE_LEN - 1 - n) {
        clen = VEL_TERM_LINE_LEN - 1 - n;
    }
    for (int i = 0; i < clen; i++) {
        echo[n++] = w->term_input[i];
        cmd[i] = w->term_input[i];
    }
    echo[n] = '\0';
    cmd[clen] = '\0';
    vel_term_print(s, w, echo, VEL_LINE_PROMPT);
    w->term_input_len = 0;
    w->term_input[0] = '\0';
    vel_term_exec(s, w, cmd);
}

void
vel_term_key(velocity_state *s, vel_window *w, char ch)
{
    if (ch == '\n' || ch == '\r') {
        vel_term_enter(s, w);
    } else if (ch == '\b' || ch == 0x7f) {
        if (w->term_input_len > 0) {
            w->term_input_len--;
            w->term_input[w->term_input_len] = '\0';
        }
    } else if (ch >= 32 && ch < 127) {
        if (w->term_input_len < VEL_TERM_INPUT_MAX) {
            w->term_input[w->term_input_len++] = ch;
            w->term_input[w->term_input_len] = '\0';
        }
    }
}

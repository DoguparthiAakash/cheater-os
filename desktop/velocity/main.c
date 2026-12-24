/* velocityd: Velocity desktop compositor for Cheater OS.
 *
 * Owns /dev/fb0 and /dev/input0, paints the desktop and pumps PS/2 events.
 * It is a static Mach-O binary using only raw XNU BSD syscalls.
 */
#include "velocity.h"

#define VEL_MAX_PIXELS (1280 * 800)

static cheater_uint32_t screen_buffer[VEL_MAX_PIXELS];
static cheater_uint32_t wallpaper_buffer[VEL_MAX_PIXELS];
static cheater_uint32_t logo_buffer[420 * 140];
static cheater_uint32_t logo_small_buffer[220 * 80];
static cheater_uint32_t logo_top_buffer[110 * 44];
static cheater_uint32_t icon_files48_buf[48 * 48];
static cheater_uint32_t icon_terminal48_buf[48 * 48];
static cheater_uint32_t icon_settings48_buf[48 * 48];
static cheater_uint32_t icon_terminal64_buf[64 * 64];
static cheater_uint32_t icon_folder64_buf[64 * 64];
static cheater_uint32_t icon_volume64_buf[64 * 64];
static cheater_uint32_t icon_search16_buf[16 * 16];
static cheater_uint32_t icon_volume16_buf[16 * 16];
static cheater_uint32_t icon_wifi16_buf[16 * 16];
static cheater_uint32_t icon_folder16_buf[16 * 16];
static cheater_uint32_t icon_menu_volume16_buf[16 * 16];
static cheater_uint32_t pref_display30_buf[30 * 30];
static cheater_uint32_t pref_locale30_buf[30 * 30];
static cheater_uint32_t pref_software30_buf[30 * 30];
static cheater_uint32_t icon_window_close12_buf[12 * 12];
static cheater_uint32_t icon_window_minimize12_buf[12 * 12];
static cheater_uint32_t icon_window_zoom12_buf[12 * 12];

static void
err(const char *s)
{
    cheater_write(2, s, cheater_strlen(s));
}

long
vel_now_seconds(void)
{
    struct cheater_timeval tv;

    cheater_memset(&tv, 0, sizeof(tv));
    if (cheater_gettimeofday(&tv, CHEATER_NULL) < 0) {
        return 0;
    }
    return tv.tv_sec;
}

int
vel_host_open_fb(velocity_state *s)
{
    int fd = cheater_open("/dev/fb0", CHEATER_O_RDWR, 0);
    if (fd < 0) {
        err("velocityd: /dev/fb0 not available (run a kernel with patch 0019)\n");
        return -1;
    }
    if (cheater_fb_get_info(fd, &s->fb_info) < 0) {
        err("velocityd: FB_GET_INFO ioctl failed\n");
        cheater_close(fd);
        return -1;
    }
    if (s->fb_info.bpp != 32 || s->fb_info.format != CHEATER_FB_FORMAT_XRGB8888) {
        err("velocityd: framebuffer is not 32-bit XRGB\n");
        cheater_close(fd);
        return -1;
    }
    if (s->fb_info.width == 0 || s->fb_info.height == 0 ||
        s->fb_info.width > 1280 || s->fb_info.height > 800 ||
        s->fb_info.stride < s->fb_info.width * 4 ||
        (cheater_uint64_t)s->fb_info.stride * s->fb_info.height >
            (cheater_uint64_t)s->fb_info.size ||
        s->fb_info.size > sizeof(screen_buffer)) {
        err("velocityd: unsupported framebuffer geometry\n");
        cheater_close(fd);
        return -1;
    }
    s->fb_fd = fd;
    s->sw = (int)s->fb_info.width;
    s->sh = (int)s->fb_info.height;
    s->screen = screen_buffer;
    return 0;
}

static int
load_asset(const char *name, cheater_uint32_t *storage, int max_pixels,
           cgfx_image *out)
{
    char path[96];
    char msg[160];

    cheater_strcpy(path, "/usr/share/velocity/");
    cheater_strcat(path, name);
    if (cgfx_load_cri(path, storage, max_pixels, out) == 0) {
        return 0;
    }
    cheater_strcpy(msg, "velocityd: failed to load ");
    cheater_strcat(msg, path);
    cheater_strcat(msg, "\n");
    err(msg);
    return -1;
}

int
vel_load_assets(velocity_state *s)
{
    struct {
        const char *name;
        cheater_uint32_t *storage;
        int pixels;
        cgfx_image *out;
    } assets[] = {
        { "logo.cri", logo_buffer, 420 * 140, &s->logo },
        { "logo-220.cri", logo_small_buffer, 220 * 80, &s->logo_small },
        { "logo-86.cri", logo_top_buffer, 110 * 44, &s->logo_top },
        { "icon-files-48.cri", icon_files48_buf, 48 * 48, &s->icon_files48 },
        { "icon-terminal-48.cri", icon_terminal48_buf, 48 * 48, &s->icon_terminal48 },
        { "icon-settings-48.cri", icon_settings48_buf, 48 * 48, &s->icon_settings48 },
        { "icon-terminal-64.cri", icon_terminal64_buf, 64 * 64, &s->icon_terminal64 },
        { "icon-folder-64.cri", icon_folder64_buf, 64 * 64, &s->icon_folder64 },
        { "icon-volume-64.cri", icon_volume64_buf, 64 * 64, &s->icon_volume64 },
        { "icon-menu-search-16.cri", icon_search16_buf, 16 * 16, &s->icon_menu_search16 },
        { "icon-volume-16.cri", icon_volume16_buf, 16 * 16, &s->icon_volume16 },
        { "icon-menu-wifi-16.cri", icon_wifi16_buf, 16 * 16, &s->icon_menu_wifi16 },
        { "icon-folder-16.cri", icon_folder16_buf, 16 * 16, &s->icon_folder16 },
        { "icon-menu-volume-16.cri", icon_menu_volume16_buf, 16 * 16, &s->icon_menu_volume16 },
        { "icon-pref-display-30.cri", pref_display30_buf, 30 * 30, &s->pref_display30 },
        { "icon-pref-locale-30.cri", pref_locale30_buf, 30 * 30, &s->pref_locale30 },
        { "icon-pref-software-30.cri", pref_software30_buf, 30 * 30, &s->pref_software30 },
        { "icon-window-close-12.cri", icon_window_close12_buf, 12 * 12, &s->icon_window_close12 },
        { "icon-window-minimize-12.cri", icon_window_minimize12_buf, 12 * 12, &s->icon_window_minimize12 },
        { "icon-window-zoom-12.cri", icon_window_zoom12_buf, 12 * 12, &s->icon_window_zoom12 },
    };

    for (unsigned i = 0; i < sizeof(assets) / sizeof(assets[0]); i++) {
        if (load_asset(assets[i].name, assets[i].storage, assets[i].pixels,
                       assets[i].out) != 0) {
            return -1;
        }
    }
    return 0;
}

/* PS/2 set-1 make code to ASCII (unshifted and shifted). */
static const char keymap[128] = {
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
    [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
    [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
    [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd', [0x21] = 'f',
    [0x22] = 'g', [0x23] = 'h', [0x24] = 'j', [0x25] = 'k',
    [0x26] = 'l', [0x27] = ';', [0x28] = '\'', [0x29] = '`',
    [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c',
    [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n', [0x32] = 'm',
    [0x33] = ',', [0x34] = '.', [0x35] = '/', [0x39] = ' '
};

static const char keymap_shift[128] = {
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
    [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
    [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
    [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
    [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
    [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}',
    [0x1E] = 'A', [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F',
    [0x22] = 'G', [0x23] = 'H', [0x24] = 'J', [0x25] = 'K',
    [0x26] = 'L', [0x27] = ':', [0x28] = '"', [0x29] = '~',
    [0x2B] = '|', [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C',
    [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N', [0x32] = 'M',
    [0x33] = '<', [0x34] = '>', [0x35] = '?', [0x39] = ' '
};

static void
handle_key(velocity_state *s, unsigned char sc)
{
    char ch = 0;
    int idx;
    vel_window *w;

    if (sc == 0xE0) {
        s->e0_prefix = 1;
        return;
    }
    if (s->e0_prefix) {
        s->e0_prefix = 0;
        return;
    }
    if (sc & 0x80) {
        unsigned char make = sc & 0x7f;
        if (make == 0x2A || make == 0x36) {
            s->shift_down = 0;
        }
        return;
    }
    if (sc == 0x2A || sc == 0x36) {
        s->shift_down = 1;
        return;
    }
    if (sc == 0x3A) {
        s->caps_on = !s->caps_on;
        return;
    }
    if (sc == 0x1C) {
        ch = '\n';
    } else if (sc == 0x0E) {
        ch = '\b';
    } else if (sc < 128) {
        ch = s->shift_down ? keymap_shift[sc] : keymap[sc];
        if (s->caps_on && ((ch >= 'a' && ch <= 'z') ||
                           (ch >= 'A' && ch <= 'Z'))) {
            ch = (char)(ch ^ 0x20);
        }
    }
    if (!ch) {
        return;
    }
    idx = s->active_win;
    if (idx < 0 || idx >= VEL_MAX_WINDOWS) {
        return;
    }
    w = &s->wins[idx];
    if (!w->open || w->kind != VEL_WIN_TERMINAL) {
        return;
    }
    vel_term_key(s, w, ch);
    s->dirty = 1;
}

static int
present(velocity_state *s)
{
    long n = cheater_write(s->fb_fd, s->screen,
                           (cheater_size_t)s->fb_info.size);
    if (n != (long)s->fb_info.size) {
        static int reported;
        if (!reported) {
            err("velocityd: framebuffer write failed\n");
            reported = 1;
        }
        return -1;
    }
    return 0;
}

int
main(long argc, char **argv, char **envp)
{
    static velocity_state state;
    velocity_state *s = &state;

    (void)argc;
    (void)argv;
    (void)envp;

    cheater_memset(s, 0, sizeof(*s));
    s->setting_dim = 0;
    s->setting_icons = 1;
    s->setting_clock24 = 1;
    s->active_win = -1;

    if (vel_host_open_fb(s) < 0) {
        return 1;
    }
    s->input_fd = cheater_open("/dev/input0", CHEATER_O_RDONLY, 0);
    if (s->input_fd < 0) {
        err("velocityd: /dev/input0 not available\n");
        return 1;
    }
    if (vel_load_assets(s) < 0) {
        return 1;
    }

    s->wallpaper_buf = wallpaper_buffer;
    s->mouse_x = s->sw / 2;
    s->mouse_y = s->sh / 2;
    s->now_sec = vel_now_seconds();
    s->last_minute = vel_minute_of(s->now_sec);

    vel_win_open(s, VEL_WIN_WELCOME);
    vel_win_open(s, VEL_WIN_TERMINAL);
    s->dirty = 1;
    s->running = 1;

    /* Paint and present the first full frame before announcing readiness so
     * smoke tests that wait for the marker always see the desktop. */
    vel_render(s);
    present(s);
    s->dirty = 0;
    {
        char msg[128];
        char num[16];
        cheater_strcpy(msg, "velocityd: Velocity desktop ready (");
        cheater_itoa(s->sw, num, 10);
        cheater_strcat(msg, num);
        cheater_strcat(msg, "x");
        cheater_itoa(s->sh, num, 10);
        cheater_strcat(msg, num);
        cheater_strcat(msg, " XRGB, /dev/fb0 + /dev/input0)\n");
        cheater_write(1, msg, cheater_strlen(msg));
    }

    while (s->running) {
        /* Drain every queued PS/2 event before repainting: a burst of mouse
         * movements becomes one frame instead of one full-screen repaint per
         * packet.  read(2) returns 0 once the device queue is empty. */
        for (;;) {
            struct cheater_input_event ev;
            long n = cheater_read(s->input_fd, &ev, sizeof(ev));
            if (n < 0) {
                err("velocityd: input read failed\n");
                s->running = 0;
                break;
            }
            if (n != (long)sizeof(ev)) {
                break;
            }
            if (ev.type == CHEATER_INPUT_KEY) {
                handle_key(s, (unsigned char)ev.code);
            } else if (ev.type == CHEATER_INPUT_MOUSE) {
                vel_mouse_event(s, &ev);
            }
        }
        if (!s->running) {
            break;
        }
        long now = vel_now_seconds();
        s->now_sec = now;
        if (vel_minute_of(now) != s->last_minute) {
            s->last_minute = vel_minute_of(now);
            s->dirty = 1;
        }
        if (s->dirty) {
            vel_render(s);
            present(s);
            s->dirty = 0;
        }
    }
    return 0;
}

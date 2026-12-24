/* Host-side preview renderer for the Velocity desktop.
 * Not part of the OS build; used to iterate on pixels before QEMU boots.
 */
#include "velocity.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static velocity_state st;
static cheater_uint32_t screen_px[1280 * 800];
static cheater_uint32_t wall_px[1280 * 800];
static cheater_uint32_t logo_px[420 * 140];
static cheater_uint32_t logo_sm_px[220 * 80];
static cheater_uint32_t logo_top_px[110 * 44];
static cheater_uint32_t files48_px[48 * 48];
static cheater_uint32_t terminal48_px[48 * 48];
static cheater_uint32_t settings48_px[48 * 48];
static cheater_uint32_t terminal64_px[64 * 64];
static cheater_uint32_t folder64_px[64 * 64];
static cheater_uint32_t volume64_px[64 * 64];
static cheater_uint32_t search16_px[16 * 16];
static cheater_uint32_t volume16_px[16 * 16];
static cheater_uint32_t wifi16_px[16 * 16];
static cheater_uint32_t folder16_px[16 * 16];
static cheater_uint32_t menu_volume16_px[16 * 16];
static cheater_uint32_t display30_px[30 * 30];
static cheater_uint32_t locale30_px[30 * 30];
static cheater_uint32_t software30_px[30 * 30];
static cheater_uint32_t window_close12_px[12 * 12];
static cheater_uint32_t window_minimize12_px[12 * 12];
static cheater_uint32_t window_zoom12_px[12 * 12];

static void
load_asset(const char *name, cheater_uint32_t *storage, int pixels,
           cgfx_image *out)
{
    char path[256];
    snprintf(path, sizeof(path), "build/assets/%s", name);
    if (cgfx_load_cri(path, storage, pixels, out) != 0) {
        fprintf(stderr, "asset load failed: %s (run scripts/build-desktop.sh)\n",
                path);
        exit(1);
    }
}

static void
load_assets(void)
{
    load_asset("logo.cri", logo_px, 420 * 140, &st.logo);
    load_asset("logo-220.cri", logo_sm_px, 220 * 80, &st.logo_small);
    load_asset("logo-86.cri", logo_top_px, 110 * 44, &st.logo_top);
    load_asset("icon-files-48.cri", files48_px, 48 * 48, &st.icon_files48);
    load_asset("icon-terminal-48.cri", terminal48_px, 48 * 48,
               &st.icon_terminal48);
    load_asset("icon-settings-48.cri", settings48_px, 48 * 48,
               &st.icon_settings48);
    load_asset("icon-terminal-64.cri", terminal64_px, 64 * 64,
               &st.icon_terminal64);
    load_asset("icon-folder-64.cri", folder64_px, 64 * 64, &st.icon_folder64);
    load_asset("icon-volume-64.cri", volume64_px, 64 * 64, &st.icon_volume64);
    load_asset("icon-menu-search-16.cri", search16_px, 16 * 16,
               &st.icon_menu_search16);
    load_asset("icon-volume-16.cri", volume16_px, 16 * 16, &st.icon_volume16);
    load_asset("icon-menu-wifi-16.cri", wifi16_px, 16 * 16,
               &st.icon_menu_wifi16);
    load_asset("icon-folder-16.cri", folder16_px, 16 * 16, &st.icon_folder16);
    load_asset("icon-menu-volume-16.cri", menu_volume16_px, 16 * 16,
               &st.icon_menu_volume16);
    load_asset("icon-pref-display-30.cri", display30_px, 30 * 30,
               &st.pref_display30);
    load_asset("icon-pref-locale-30.cri", locale30_px, 30 * 30,
               &st.pref_locale30);
    load_asset("icon-pref-software-30.cri", software30_px, 30 * 30,
               &st.pref_software30);
    load_asset("icon-window-close-12.cri", window_close12_px, 12 * 12,
               &st.icon_window_close12);
    load_asset("icon-window-minimize-12.cri", window_minimize12_px, 12 * 12,
               &st.icon_window_minimize12);
    load_asset("icon-window-zoom-12.cri", window_zoom12_px, 12 * 12,
               &st.icon_window_zoom12);
}

long
vel_now_seconds(void)
{
    return (long)time(NULL);
}

static void
init_state(void)
{
    memset(&st, 0, sizeof(st));
    st.sw = 1280;
    st.sh = 800;
    st.screen = screen_px;
    st.wallpaper_buf = wall_px;
    st.fb_info.width = 1280;
    st.fb_info.height = 800;
    st.fb_info.stride = 5120;
    st.fb_info.bpp = 32;
    st.fb_info.format = 1;
    st.fb_info.size = 5120 * 800;
    st.setting_dim = 0;
    st.setting_icons = 1;
    st.setting_clock24 = 1;
    st.setting_wallpaper = VEL_WP_SUNSET;
    st.active_win = -1;
    st.mouse_x = 930;
    st.mouse_y = 290;
    st.now_sec = (long)time(NULL);
    load_assets();
}

static void
fake_files(vel_window *w)
{
    static const char *names[] = {
        "Applications", "bin", "dev", "etc", "proc", "root", "sbin",
        "system", "tmp", "usr", "var", "cheater-release", "motd"
    };
    w->files_count = (int)(sizeof(names) / sizeof(names[0]));
    for (int i = 0; i < w->files_count; i++) {
        snprintf(w->files_entries[i], VEL_FILES_NAME_LEN, "%s", names[i]);
        w->files_is_dir[i] = i < 10 ? 1 : 0;
    }
    snprintf(w->files_status, sizeof(w->files_status), "13 items in /");
}

static void
run_cmd(vel_window *w, const char *cmd)
{
    snprintf(w->term_input, sizeof(w->term_input), "%s", cmd);
    w->term_input_len = (int)strlen(w->term_input);
    vel_term_enter(&st, w);
}

static void
write_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(1);
    }
    fprintf(f, "P6\n%d %d\n255\n", st.sw, st.sh);
    for (int y = 0; y < st.sh; y++) {
        for (int x = 0; x < st.sw; x++) {
            cheater_uint32_t v = st.screen[y * (st.fb_info.stride / 4) + x];
            unsigned char rgb[3] = {
                (unsigned char)((v >> 16) & 255),
                (unsigned char)((v >> 8) & 255),
                (unsigned char)(v & 255)
            };
            fwrite(rgb, 1, 3, f);
        }
    }
    fclose(f);
}

int
main(int argc, char **argv)
{
    const char *scenario = argc > 1 ? argv[1] : "start";
    const char *out = argc > 2 ? argv[2] : "/tmp/velocity-preview.ppm";

    init_state();

    if (strcmp(scenario, "files") == 0) {
        vel_win_open(&st, VEL_WIN_FILES);
        fake_files(&st.wins[vel_win_find(&st, VEL_WIN_FILES)]);
    } else if (strcmp(scenario, "settings") == 0) {
        vel_win_open(&st, VEL_WIN_SETTINGS);
    } else if (strcmp(scenario, "settings_appearance") == 0) {
        vel_win_open(&st, VEL_WIN_SETTINGS);
        st.wins[vel_win_find(&st, VEL_WIN_SETTINGS)].settings_pane =
            VEL_SET_PANE_APPEARANCE;
        st.setting_dim = 1;
    } else if (strcmp(scenario, "settings_wallpaper") == 0) {
        vel_win_open(&st, VEL_WIN_SETTINGS);
        st.wins[vel_win_find(&st, VEL_WIN_SETTINGS)].settings_pane =
            VEL_SET_PANE_WALLPAPER;
        st.setting_wallpaper = VEL_WP_LAGOON;
    } else if (strcmp(scenario, "about") == 0) {
        vel_win_open(&st, VEL_WIN_ABOUT);
    } else if (strcmp(scenario, "terminal") == 0) {
        vel_win_open(&st, VEL_WIN_TERMINAL);
        int t = vel_win_find(&st, VEL_WIN_TERMINAL);
        run_cmd(&st.wins[t], "cheaterfetch");
        run_cmd(&st.wins[t], "ls /");
        snprintf(st.wins[t].term_input, sizeof(st.wins[t].term_input),
                 "uname");
        st.wins[t].term_input_len = 5;
    } else if (strcmp(scenario, "welcome") == 0) {
        vel_win_open(&st, VEL_WIN_WELCOME);
    } else if (strcmp(scenario, "wallpaper_lagoon") == 0) {
        st.setting_wallpaper = VEL_WP_LAGOON;
    } else if (strcmp(scenario, "wallpaper_dusk") == 0) {
        st.setting_wallpaper = VEL_WP_DUSK;
    } else if (strcmp(scenario, "wallpaper_graphite") == 0) {
        st.setting_wallpaper = VEL_WP_GRAPHITE;
    } else if (strcmp(scenario, "start_dock") == 0) {
        vel_win_open(&st, VEL_WIN_WELCOME);
        vel_win_open(&st, VEL_WIN_TERMINAL);
        /* hover the Terminal tile in the floating dock */
        st.mouse_x = 607;
        st.mouse_y = 762;
    } else {
        vel_win_open(&st, VEL_WIN_WELCOME);
        vel_win_open(&st, VEL_WIN_TERMINAL);
    }

    vel_render(&st);
    write_ppm(out);
    printf("wrote %s (%s)\n", out, scenario);
    return 0;
}

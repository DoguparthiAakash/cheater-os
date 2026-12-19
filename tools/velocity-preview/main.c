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

static void
load_assets(void)
{
    if (cgfx_load_cri("build/assets/wallpaper.cri", wall_px, 1280 * 800,
                      &st.wallpaper) != 0 ||
        cgfx_load_cri("build/assets/logo.cri", logo_px, 420 * 140,
                      &st.logo) != 0 ||
        cgfx_load_cri("build/assets/logo-220.cri", logo_sm_px, 220 * 80,
                      &st.logo_small) != 0 ||
        cgfx_load_cri("build/assets/logo-86.cri", logo_top_px, 110 * 44,
                      &st.logo_top) != 0) {
        fprintf(stderr, "asset load failed (run scripts/build-desktop.sh)\n");
        exit(1);
    }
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
    st.fb_info.width = 1280;
    st.fb_info.height = 800;
    st.fb_info.stride = 5120;
    st.fb_info.bpp = 32;
    st.fb_info.format = 1;
    st.fb_info.size = 5120 * 800;
    st.setting_dim = 0;
    st.setting_icons = 1;
    st.setting_clock24 = 1;
    st.active_win = -1;
    st.mouse_x = 930;
    st.mouse_y = 548;
    st.now_sec = (long)time(NULL);
    load_assets();
}

static void
fake_files(vel_window *w)
{
    static const char *names[] = {
        "bin", "dev", "etc", "proc", "root", "sbin", "system", "tmp",
        "usr", "var"
    };
    w->files_count = 10;
    for (int i = 0; i < 10; i++) {
        snprintf(w->files_entries[i], VEL_FILES_NAME_LEN, "%s", names[i]);
        w->files_is_dir[i] = 1;
    }
    snprintf(w->files_status, sizeof(w->files_status), "10 items in /");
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
        st.setting_dim = 1;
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
    } else {
        vel_win_open(&st, VEL_WIN_WELCOME);
        vel_win_open(&st, VEL_WIN_TERMINAL);
        if (strcmp(scenario, "start_dock") == 0) {
            st.mouse_x = 640;
            st.mouse_y = 750;
        }
    }

    vel_render(&st);
    write_ppm(out);
    printf("wrote %s (%s)\n", out, scenario);
    return 0;
}

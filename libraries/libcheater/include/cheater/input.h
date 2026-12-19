/* Cheater input device ABI (/dev/input0).
 *
 * Keep in sync with upstream/xnu-8020/bsd/dev/cheater/cheater_gfx.c.
 */
#ifndef CHEATER_INPUT_H
#define CHEATER_INPUT_H

#include <cheater/types.h>

#define CHEATER_INPUT_KEY   1
#define CHEATER_INPUT_MOUSE 2

struct cheater_input_event {
    cheater_uint32_t type;
    cheater_uint32_t code;  /* key: PS/2 set-1 byte; mouse: button mask */
    cheater_int32_t  dx;    /* mouse: relative X (unused for keys) */
    cheater_int32_t  dy;    /* mouse: relative Y, positive = up */
};

#endif

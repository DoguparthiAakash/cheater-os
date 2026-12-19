/* SPDX-License-Identifier: Apache-2.0 */
#ifndef VELOCITY_H
#define VELOCITY_H
#include <stdint.h>
#include <stddef.h>

/* GOP BLT uses BGRA bytes. Same renderer works with host-side pixel buffers. */
typedef struct { uint8_t b, g, r, reserved; } VPixel;
typedef struct { VPixel *pixels; int width, height, stride; } VCanvas;
typedef enum { V_HOME, V_SYSTEM, V_APPEARANCE, V_SESSION, V_PAGE_COUNT } VPage;
typedef enum { V_NONE, V_PREV, V_NEXT, V_SELECT, V_THEME, V_EXIT } VKey;
typedef struct {
    VPage page;
    int light, cursor_x, cursor_y, pointer_present, leave;
    int display_width, display_height;
    unsigned firmware_major, firmware_minor;
} VState;

void velocity_init(VState *s, int width, int height, unsigned major, unsigned minor, int pointer);
void velocity_key(VState *s, VKey key);
void velocity_click(VState *s, int x, int y);
void velocity_render(VCanvas *c, const VState *s);
/* Low-level primitive is also exposed for future XNU framebuffer backends. */
void velocity_rect(VCanvas *c, int x, int y, int w, int h, uint32_t rgb);
#endif

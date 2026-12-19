/* Cheater framebuffer device ABI (/dev/fb0).
 *
 * Keep struct cheater_fb_info and the ioctl numbers in sync with
 * upstream/xnu-8020/bsd/dev/cheater/cheater_gfx.c (kernel patch 0019).
 */
#ifndef CHEATER_FB_H
#define CHEATER_FB_H

#include <cheater/types.h>
#include <cheater/syscall.h>

struct cheater_fb_info {
    cheater_uint32_t width;
    cheater_uint32_t height;
    cheater_uint32_t stride;   /* bytes per row */
    cheater_uint32_t bpp;      /* bits per pixel (32) */
    cheater_uint32_t format;   /* CHEATER_FB_FORMAT_XRGB8888 */
    cheater_uint32_t size;     /* total bytes of framebuffer */
    cheater_uint32_t reserved[2];
};

#define CHEATER_FB_FORMAT_XRGB8888 1

/* ioctl encoding from XNU bsd/sys/ioccom.h */
#define CHEATER_IOC_INOUT 0xC0000000U
#define CHEATER_IOC_IN    0x80000000U
#define CHEATER_IOC_OUT   0x40000000U
#define CHEATER_IOC(group, num, len, dir) \
    ((dir) | ((((len) & 0x1fffU)) << 16) | (((group) & 0xffU) << 8) | ((num) & 0xffU))

#define CHEATER_FB_GET_INFO \
    CHEATER_IOC('F', 1, sizeof(struct cheater_fb_info), CHEATER_IOC_INOUT)
#define CHEATER_FB_CLEAR \
    CHEATER_IOC('F', 2, sizeof(cheater_uint32_t), CHEATER_IOC_IN)

static inline int cheater_fb_get_info(int fd, struct cheater_fb_info *info)
{
    return cheater_ioctl(fd, CHEATER_FB_GET_INFO, info);
}

static inline int cheater_fb_clear(int fd, cheater_uint32_t argb)
{
    cheater_uint32_t color = argb;
    return cheater_ioctl(fd, CHEATER_FB_CLEAR, &color);
}

#endif

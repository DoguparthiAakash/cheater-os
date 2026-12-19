/* Host preview shim for <cheater/syscall.h>: maps the handful of raw
 * Cheater OS syscalls used by Velocity onto the macOS host libc so the
 * desktop can be rendered to a PPM for layout review without booting QEMU.
 */
#ifndef CHEATER_SYSCALL_H
#define CHEATER_SYSCALL_H

#include <cheater/types.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/time.h>
#include <string.h>

#define CHEATER_NULL ((void *)0)
#define CHEATER_O_RDONLY 0
#define CHEATER_O_RDWR 2
#define CHEATER_SEEK_SET 0

struct cheater_timeval {
    long tv_sec;
    int tv_usec;
    int tv_pad;
};

static inline long cheater_write(int fd, const void *buf, cheater_size_t n)
{ return (long)write(fd, buf, n); }
static inline long cheater_read(int fd, void *buf, cheater_size_t n)
{ return (long)read(fd, buf, n); }
static inline int cheater_open(const char *path, int flags, int mode)
{ return open(path, flags, mode); }
static inline int cheater_close(int fd)
{ return close(fd); }
static inline int cheater_gettimeofday(struct cheater_timeval *tv, void *tz)
{
    struct timeval t;
    int r = gettimeofday(&t, tz);
    tv->tv_sec = t.tv_sec;
    tv->tv_usec = (int)t.tv_usec;
    tv->tv_pad = 0;
    return r;
}
#define CHEATER_DT_DIR 4
struct cheater_dirent64 {
    cheater_uint64_t d_ino;
    cheater_uint64_t d_seekoff;
    cheater_uint16_t d_reclen;
    cheater_uint16_t d_namlen;
    cheater_uint8_t  d_type;
    char             d_name[1024];
};

static inline int cheater_ioctl(int fd, unsigned long req, void *arg)
{ (void)fd; (void)req; (void)arg; return -1; }
static inline long cheater_getdirentries64(int fd, void *buf, cheater_size_t n,
                                           cheater_off_t *basep)
{ (void)fd; (void)buf; (void)n; (void)basep; return 0; }

#endif

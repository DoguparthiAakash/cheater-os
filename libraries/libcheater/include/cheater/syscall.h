/* Raw XNU syscall interface for Cheater OS userspace.
 *
 * Darwin encodes the syscall class in the high bits of the number passed to
 * the `syscall` instruction: BSD syscalls are 0x2000000 | number.  The values
 * below are taken from the generated bsd/sys/syscall.h of xnu-8020.140.41.
 *
 * On error the kernel sets the carry flag and returns an errno value; these
 * wrappers convert that into a negative return value, matching the usual
 * "negative errno" convention.  No libSystem is involved.
 */
#ifndef CHEATER_SYSCALL_H
#define CHEATER_SYSCALL_H

#include <cheater/types.h>

#define CHEATER_SYS_exit             1
#define CHEATER_SYS_fork             2
#define CHEATER_SYS_read             3
#define CHEATER_SYS_write            4
#define CHEATER_SYS_open             5
#define CHEATER_SYS_close            6
#define CHEATER_SYS_wait4            7
#define CHEATER_SYS_unlink           10
#define CHEATER_SYS_chdir            12
#define CHEATER_SYS_chmod            15
#define CHEATER_SYS_chown            16
#define CHEATER_SYS_getpid           20
#define CHEATER_SYS_getuid           24
#define CHEATER_SYS_geteuid          25
#define CHEATER_SYS_getgid           47
#define CHEATER_SYS_getegid          43
#define CHEATER_SYS_kill             37
#define CHEATER_SYS_getppid          39
#define CHEATER_SYS_dup              41
#define CHEATER_SYS_pipe             42
#define CHEATER_SYS_sigaction        46
#define CHEATER_SYS_sigprocmask      48
#define CHEATER_SYS_ioctl            54
#define CHEATER_SYS_reboot           55
#define CHEATER_SYS_symlink          57
#define CHEATER_SYS_readlink         58
#define CHEATER_SYS_execve           59
#define CHEATER_SYS_dup2             90
#define CHEATER_SYS_fcntl            92
#define CHEATER_SYS_fsync            95
#define CHEATER_SYS_gettimeofday     116
#define CHEATER_SYS_rename           128
#define CHEATER_SYS_mkdir            136
#define CHEATER_SYS_rmdir            137
#define CHEATER_SYS_pread            153
#define CHEATER_SYS_pwrite           154
#define CHEATER_SYS_mount            167
#define CHEATER_SYS_lseek            199
#define CHEATER_SYS_ftruncate        201
#define CHEATER_SYS_sysctl           202
#define CHEATER_SYS_proc_info        336
#define CHEATER_SYS_stat64           338
#define CHEATER_SYS_fstat64          339
#define CHEATER_SYS_lstat64          340
#define CHEATER_SYS_getdirentries64  344
#define CHEATER_SYS_getfsstat64      347
#define CHEATER_SYS_openat           463
#define CHEATER_SYS_faccessat        466
#define CHEATER_SYS_getentropy       500

#define CHEATER_BSD_SYSCALL(n) ((long)(n) | 0x2000000L)

#define CHEATER_O_RDONLY 0x0000
#define CHEATER_O_WRONLY 0x0001
#define CHEATER_O_RDWR   0x0002
#define CHEATER_O_CREAT  0x0200
#define CHEATER_O_TRUNC  0x0400
#define CHEATER_O_APPEND 0x0008

#define CHEATER_SEEK_SET 0
#define CHEATER_SEEK_CUR 1
#define CHEATER_SEEK_END 2

#define CHEATER_F_GETFL 3
#define CHEATER_F_SETFL 4
#define CHEATER_O_NONBLOCK 0x0004

#define CHEATER_WNOHANG 1

/* XNU's 64-bit struct timeval is 16 bytes: time_t + suseconds_t + padding. */
struct cheater_timeval {
    long tv_sec;
    int  tv_usec;
    int  tv_pad;
};

#define CHEATER_DT_UNKNOWN 0
#define CHEATER_DT_FIFO    1
#define CHEATER_DT_CHR     2
#define CHEATER_DT_DIR     4
#define CHEATER_DT_BLK     6
#define CHEATER_DT_REG     8
#define CHEATER_DT_LNK     10
#define CHEATER_DT_SOCK    12
#define CHEATER_DT_WHT     14

struct cheater_dirent64 {
    cheater_uint64_t d_ino;
    cheater_uint64_t d_seekoff;
    cheater_uint16_t d_reclen;
    cheater_uint16_t d_namlen;
    cheater_uint8_t  d_type;
    char             d_name[1024];
};

static inline long cheater_syscall6(long n, long a, long b, long c,
                                    long d, long e, long f)
{
    register long r10 __asm__("r10") = d;
    register long r8  __asm__("r8")  = e;
    register long r9  __asm__("r9")  = f;
    long ret;
    unsigned long err;
    /*
     * XNU's syscall return path uses rdx as the second return register
     * (unix_syscall64 writes regs->rdx, usually zero, on success), so rdx
     * is clobbered across the syscall.  Move the third argument into rdx
     * inside the asm so the compiler never keeps a live value there.
     */
    __asm__ volatile("movq %5, %%rdx\n\tsyscall\n\tsetc %b1"
                     : "=a"(ret), "=r"(err)
                     : "a"(CHEATER_BSD_SYSCALL(n)), "D"(a), "S"(b),
                       "r"(c), "r"(r10), "r"(r8), "r"(r9)
                     : "rdx", "rcx", "r11", "memory");
    return (err & 0xff) ? -ret : ret;
}

static inline long cheater_syscall0(long n)
{ return cheater_syscall6(n, 0, 0, 0, 0, 0, 0); }
static inline long cheater_syscall1(long n, long a)
{ return cheater_syscall6(n, a, 0, 0, 0, 0, 0); }
static inline long cheater_syscall2(long n, long a, long b)
{ return cheater_syscall6(n, a, b, 0, 0, 0, 0); }
static inline long cheater_syscall3(long n, long a, long b, long c)
{ return cheater_syscall6(n, a, b, c, 0, 0, 0); }
static inline long cheater_syscall4(long n, long a, long b, long c, long d)
{ return cheater_syscall6(n, a, b, c, d, 0, 0); }
static inline long cheater_syscall5(long n, long a, long b, long c, long d, long e)
{ return cheater_syscall6(n, a, b, c, d, e, 0); }

static inline long cheater_write(int fd, const void *buf, cheater_size_t n)
{ return cheater_syscall3(CHEATER_SYS_write, fd, (long)buf, (long)n); }
static inline long cheater_read(int fd, void *buf, cheater_size_t n)
{ return cheater_syscall3(CHEATER_SYS_read, fd, (long)buf, (long)n); }
static inline int cheater_open(const char *path, int flags, int mode)
{ return (int)cheater_syscall3(CHEATER_SYS_open, (long)path, flags, mode); }
static inline int cheater_close(int fd)
{ return (int)cheater_syscall1(CHEATER_SYS_close, fd); }
static inline int cheater_chdir(const char *path)
{ return (int)cheater_syscall1(CHEATER_SYS_chdir, (long)path); }
static inline int cheater_getpid(void)
{ return (int)cheater_syscall0(CHEATER_SYS_getpid); }
static inline int cheater_getppid(void)
{ return (int)cheater_syscall0(CHEATER_SYS_getppid); }
static inline int cheater_getuid(void)
{ return (int)cheater_syscall0(CHEATER_SYS_getuid); }
static inline int cheater_geteuid(void)
{ return (int)cheater_syscall0(CHEATER_SYS_geteuid); }
static inline int cheater_getgid(void)
{ return (int)cheater_syscall0(CHEATER_SYS_getgid); }
static inline int cheater_getegid(void)
{ return (int)cheater_syscall0(CHEATER_SYS_getegid); }
/*
 * XNU's raw fork syscall returns the child pid in rax to both processes and
 * distinguishes the child with rdx == 1 (rdx == 0 in the parent).  libsyscall's
 * __fork stub converts that to the POSIX 0-in-child result; do the same here.
 */
static inline int cheater_fork(void)
{
    register long rax __asm__("rax") = CHEATER_BSD_SYSCALL(CHEATER_SYS_fork);
    register unsigned long childflag __asm__("rdx") = 0;
    unsigned long err;

    __asm__ volatile("syscall\n\tsetc %b2"
                     : "+a"(rax), "+d"(childflag), "=r"(err)
                     :
                     : "rcx", "r11", "memory");
    if (err & 0xff) {
        return -(int)rax;
    }
    return childflag ? 0 : (int)rax;
}
static inline int cheater_execve(const char *path, char *const argv[], char *const envp[])
{ return (int)cheater_syscall3(CHEATER_SYS_execve, (long)path, (long)argv, (long)envp); }
static inline int cheater_wait4(int pid, int *status, int options, void *rusage)
{ return (int)cheater_syscall4(CHEATER_SYS_wait4, pid, (long)status, options, (long)rusage); }
static inline int cheater_dup2(int from, int to)
{ return (int)cheater_syscall2(CHEATER_SYS_dup2, from, to); }
static inline int cheater_dup(int fd)
{ return (int)cheater_syscall1(CHEATER_SYS_dup, fd); }
static inline int cheater_ioctl(int fd, unsigned long req, void *arg)
{ return (int)cheater_syscall3(CHEATER_SYS_ioctl, fd, (long)req, (long)arg); }
static inline int cheater_fcntl(int fd, int cmd, long arg)
{ return (int)cheater_syscall3(CHEATER_SYS_fcntl, fd, cmd, arg); }
static inline int cheater_gettimeofday(struct cheater_timeval *tv, void *tz)
{ return (int)cheater_syscall2(CHEATER_SYS_gettimeofday, (long)tv, (long)tz); }
static inline int cheater_pipe(int fds[2])
{ return (int)cheater_syscall1(CHEATER_SYS_pipe, (long)fds); }
static inline int cheater_kill(int pid, int sig)
{ return (int)cheater_syscall2(CHEATER_SYS_kill, pid, sig); }
static inline long cheater_lseek(int fd, cheater_off_t off, int whence)
{ return cheater_syscall3(CHEATER_SYS_lseek, fd, off, whence); }
static inline int cheater_unlink(const char *path)
{ return (int)cheater_syscall1(CHEATER_SYS_unlink, (long)path); }
static inline int cheater_mkdir(const char *path, int mode)
{ return (int)cheater_syscall2(CHEATER_SYS_mkdir, (long)path, mode); }
static inline int cheater_rmdir(const char *path)
{ return (int)cheater_syscall1(CHEATER_SYS_rmdir, (long)path); }
static inline int cheater_rename(const char *from, const char *to)
{ return (int)cheater_syscall2(CHEATER_SYS_rename, (long)from, (long)to); }

static inline long cheater_getdirentries64(int fd, void *buf, cheater_size_t n, cheater_off_t *basep)
{ return cheater_syscall4(CHEATER_SYS_getdirentries64, fd, (long)buf, (long)n, (long)basep); }

/* The reboot(2) "howto" values are stable Darwin ABI. */
#define CHEATER_RB_AUTOBOOT 0x01234567
#define CHEATER_RB_HALT     0x00000001
#define CHEATER_RB_POWEROFF 0x00001000

static inline int cheater_reboot(int howto)
{ return (int)cheater_syscall1(CHEATER_SYS_reboot, howto); }

static inline void cheater_exit(int code)
{
    cheater_syscall1(CHEATER_SYS_exit, code);
    for (;;) { }
}

#endif

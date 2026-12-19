/* Cheater Graphics: minimal freestanding runtime support.
 *
 * The compiler may emit calls to these symbols for structure copies, array
 * zeroing or loop idiom recognition.  There is no libSystem in Cheater OS, so
 * the raw-syscall userspace supplies them here.
 */
#include <cheater/types.h>

void *
memset(void *dst, int c, unsigned long n)
{
    unsigned char *d = (unsigned char *)dst;
    while (n--) {
        *d++ = (unsigned char)c;
    }
    return dst;
}

void *
memcpy(void *dst, const void *src, unsigned long n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

void *
memmove(void *dst, const void *src, unsigned long n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d < s) {
        while (n--) {
            *d++ = *s++;
        }
    } else if (d > s) {
        d += n;
        s += n;
        while (n--) {
            *--d = *--s;
        }
    }
    return dst;
}

int
memcmp(const void *a, const void *b, unsigned long n)
{
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    while (n--) {
        if (*x != *y) {
            return (int)*x - (int)*y;
        }
        x++;
        y++;
    }
    return 0;
}

void
bzero(void *dst, unsigned long n)
{
    memset(dst, 0, n);
}

unsigned long
strlen(const char *s)
{
    const char *p = s;
    while (*p) {
        p++;
    }
    return (unsigned long)(p - s);
}

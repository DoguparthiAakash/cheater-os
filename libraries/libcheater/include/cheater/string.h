/* Small freestanding string and memory helpers for Cheater OS userspace. */
#ifndef CHEATER_STRING_H
#define CHEATER_STRING_H

#include <cheater/types.h>

static inline cheater_size_t cheater_strlen(const char *s)
{
    const char *p = s;
    while (*p) p++;
    return (cheater_size_t)(p - s);
}

static inline int cheater_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static inline int cheater_strncmp(const char *a, const char *b, cheater_size_t n)
{
    while (n && *a && *a == *b) { a++; b++; n--; }
    return n ? (unsigned char)*a - (unsigned char)*b : 0;
}

static inline char *cheater_strcpy(char *dst, const char *src)
{
    char *d = dst;
    while ((*d++ = *src++)) { }
    return dst;
}

static inline char *cheater_strncpy(char *dst, const char *src, cheater_size_t n)
{
    char *d = dst;
    while (n && *src) { *d++ = *src++; n--; }
    while (n--) { *d++ = '\0'; }
    return dst;
}

static inline char *cheater_strcat(char *dst, const char *src)
{
    char *d = dst + cheater_strlen(dst);
    while ((*d++ = *src++)) { }
    return dst;
}

static inline void *cheater_memset(void *dst, int c, cheater_size_t n)
{
    unsigned char *d = dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}

static inline void *cheater_memcpy(void *dst, const void *src, cheater_size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    while (n--) *d++ = *s++;
    return dst;
}

static inline int cheater_memcmp(const void *a, const void *b, cheater_size_t n)
{
    const unsigned char *x = a, *y = b;
    while (n--) {
        if (*x != *y) return *x - *y;
        x++; y++;
    }
    return 0;
}

static inline char *cheater_strchr(const char *s, int c)
{
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return c == '\0' ? (char *)s : CHEATER_NULL;
}

/* Convert a signed integer to decimal without libc. */
static inline char *cheater_itoa(long value, char *buf, int base)
{
    static const char digits[] = "0123456789abcdef";
    char tmp[64];
    int i = 0, neg = 0;
    unsigned long v;

    if (base < 2 || base > 16) { buf[0] = '\0'; return buf; }
    if (value < 0 && base == 10) { neg = 1; v = (unsigned long)(-value); }
    else { v = (unsigned long)value; }

    do {
        tmp[i++] = digits[v % (unsigned)base];
        v /= (unsigned)base;
    } while (v);
    if (neg) tmp[i++] = '-';
    for (int j = 0; j < i; j++) buf[j] = tmp[i - 1 - j];
    buf[i] = '\0';
    return buf;
}

#endif

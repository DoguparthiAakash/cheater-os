/* Minimal <string.h> for freestanding UEFI builds.
 *
 * C only requires a handful of headers in a freestanding implementation, and
 * <string.h> is not one of them.  xnu-loader includes it but does not call
 * libc string functions; GNU-EFI supplies memcpy/memset.  Declare those so
 * accidental use still type-checks, without pulling in a hosted libc.
 */
#ifndef CHEATER_FREESTANDING_STRING_H
#define CHEATER_FREESTANDING_STRING_H

#include <stddef.h>

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);

#endif

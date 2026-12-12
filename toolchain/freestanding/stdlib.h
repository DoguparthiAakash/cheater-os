/* Minimal <stdlib.h> for freestanding UEFI builds.
 *
 * xnu-loader includes <stdlib.h> through its SMBIOS header but performs no
 * allocations with libc; all memory comes from EFI boot services.
 */
#ifndef CHEATER_FREESTANDING_STDLIB_H
#define CHEATER_FREESTANDING_STDLIB_H

#include <stddef.h>

void *malloc(size_t n);
void *calloc(size_t n, size_t size);
void *realloc(void *p, size_t n);
void free(void *p);
void abort(void);
void exit(int status);

#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1

#endif

/* Freestanding host-simulator shim for the P2-B follow module's <string.h> include.
 * Only prototypes: the x86_64 host build is -nostdlib and resolves these from the Python
 * process (same as the main module's own extern declarations). The Android build uses the
 * NDK's real <string.h>; this directory is added with -isystem for the host compile only. */
#ifndef XC2_HOSTSHIM_STRING_H
#define XC2_HOSTSHIM_STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
size_t strlen(const char *s);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);

#ifdef __cplusplus
}
#endif

#endif

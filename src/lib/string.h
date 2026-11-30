// string.h - the handful of C library string/memory functions we need.
//
// With -nostdlib there is no C library at all, but GCC still assumes memcpy,
// memset, memmove and memcmp exist (it emits calls to them for struct copies
// and large initialisers), so we must provide at least those four.
#ifndef LIB_STRING_H
#define LIB_STRING_H

#include <stddef.h>

void  *memcpy(void *dst, const void *src, size_t n);
void  *memmove(void *dst, const void *src, size_t n);
void  *memset(void *dst, int c, size_t n);
int    memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strncpy_safe(char *dst, const char *src, size_t n); // always NUL-terminates

#endif

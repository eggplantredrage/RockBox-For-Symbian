/*
 * Rockbox for Symbian S60
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * Included by apps/codecs.c right before the codec API table.
 *
 * Symbian's loader can only patch the addresses of DLL functions into an
 * image's code segment. The codec API table (ci) is writable data, so
 * pointers to Open C's memcpy & co. can't live in it. These wrappers are
 * part of rockbox.exe's own code; their addresses are ordinary
 * relocations, and the calls inside them are normal imports.
 */
#ifndef S60_CI_LIBC_H
#define S60_CI_LIBC_H

#include <string.h>
#include <stdlib.h>

static char *s60_ci_strcpy(char *d, const char *s)          { return strcpy(d, s); }
static size_t s60_ci_strlen(const char *s)                  { return strlen(s); }
static int s60_ci_strcmp(const char *a, const char *b)      { return strcmp(a, b); }
static char *s60_ci_strcat(char *d, const char *s)          { return strcat(d, s); }
static void *s60_ci_memset(void *d, int c, size_t n)        { return memset(d, c, n); }
static void *s60_ci_memcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
static void *s60_ci_memmove(void *d, const void *s, size_t n) { return memmove(d, s, n); }
static int s60_ci_memcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
static void *s60_ci_memchr(const void *s, int c, size_t n)  { return memchr(s, c, n); }
static void s60_ci_qsort(void *base, size_t nmemb, size_t size,
                         int (*compar)(const void *, const void *))
{
    qsort(base, nmemb, size, compar);
}

#define strcpy  s60_ci_strcpy
#define strlen  s60_ci_strlen
#define strcmp  s60_ci_strcmp
#define strcat  s60_ci_strcat
#define memset  s60_ci_memset
#define memcpy  s60_ci_memcpy
#define memmove s60_ci_memmove
#define memcmp  s60_ci_memcmp
#define memchr  s60_ci_memchr
#define qsort   s60_ci_qsort

#endif /* S60_CI_LIBC_H */

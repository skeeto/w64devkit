// iconv(3) for the w64devkit toolchain build (see libiconv.c)
// This is free and unencumbered software released into the public domain.
#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// GDB uses its own stand-in unless this says GNU libiconv 1.8 or later,
// by which it means that "wchar_t" names an encoding.
#define _LIBICONV_VERSION 0x0108

typedef void *iconv_t;

iconv_t iconv_open(const char *tocode, const char *fromcode);
size_t  iconv(iconv_t, char **in, size_t *inlen, char **out, size_t *outlen);
int     iconv_close(iconv_t);

// Call the function with each supported name, until it returns non-zero.
typedef int iconvlist_t(unsigned count, const char *const *names, void *);
void iconvlist(iconvlist_t *, void *);

#ifdef __cplusplus
}
#endif

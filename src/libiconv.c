#if 0
# Minimal iconv(3) for GCC and GDB, built on the Windows code page tables
# Execute this source with a shell to build libiconv.a.
# This is free and unencumbered software released into the public domain.
set -e
CFLAGS="-O2 -fno-asynchronous-unwind-tables -fno-ident"
(set -x; ${CC:-cc} -c $CFLAGS -o iconv.o $0)
rm -f "${DESTDIR}libiconv.a"
${AR:-ar} r "${DESTDIR}libiconv.a" iconv.o
rm iconv.o
exit 0
#endif

// GCC uses iconv for -finput-charset, -fexec-charset, and
// -fwide-exec-charset, and GDB to print and parse strings. GNU libiconv
// carries its own tables for every character set, and a static build
// links a copy into each executable. Windows already has those tables,
// so this implementation borrows them through MultiByteToWideChar and
// WideCharToMultiByte. Only the Unicode encodings are done by hand.
//
// Supported: UTF-8, UTF-16, UTF-32, ASCII, and any stateless single- or
// double-byte code page installed in Windows, plus GB18030. A code page
// is named by number (CP936, WINDOWS-1252, IBM850) or by one of the
// aliases below. Names are case-insensitive, and "-" and "_" are ignored.
// The empty name and "char" are the process ANSI code page.
//
// Differences from GNU libiconv:
// * Conversions are strict. There is no //TRANSLIT nor //IGNORE, and
//   nothing is dropped or replaced with U+FFFD.
// * No stateful encodings (ISO-2022-*, UTF-7, HZ).
// * Mappings are those of Windows. SHIFT_JIS is CP932, BIG5 is CP950,
//   GBK and GB2312 are CP936, EUC-KR is CP949, and GB18030 is the 2000
//   edition. Unlike in those standards, 0x5C is always a backslash.
// * Unmarked UTF-16 and UTF-32 are little endian with a byte order mark,
//   UCS-2 is little endian, and UCS-4 is big endian, like glibc on x86.
//   The mark is recognized only at the beginning.

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "iconv.h"

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned       u32;

// A charset is a Windows code page number, perhaps with flags. Those
// listed here are implemented by hand. The rest go through Windows.
enum {
    UTF16LE = 1200,
    UTF16BE = 1201,
    UTF32LE = 12000,
    UTF32BE = 12001,
    ASCII   = 20127,
    GB18030 = 54936,
    UTF8    = 65001,

    PAGE    = 0xffff,   // mask: code page number
    BOM     = 1<<16,    // flag: byte order mark
    BMP     = 1<<17,    // flag: no surrogate pairs (UCS-2)
};

static const struct {
    char name[12];
    int  charset;
} names[] = {
    {"ascii",     ASCII},
    {"usascii",   ASCII},
    {"utf8",      UTF8},
    {"utf16",     UTF16LE | BOM},
    {"utf16le",   UTF16LE},
    {"utf16be",   UTF16BE},
    {"ucs2",      UTF16LE | BMP},
    {"ucs2le",    UTF16LE | BMP},
    {"ucs2be",    UTF16BE | BMP},
    {"utf32",     UTF32LE | BOM},
    {"utf32le",   UTF32LE},
    {"utf32be",   UTF32BE},
    {"ucs4",      UTF32BE},
    {"ucs4le",    UTF32LE},
    {"ucs4be",    UTF32BE},
    {"wchart",    UTF16LE},
    {"latin1",    28591},
    {"koi8r",     20866},
    {"koi8u",     21866},
    {"gbk",       936},
    {"gb2312",    936},
    {"euccn",     936},
    {"gb18030",   GB18030},
    {"big5",      950},
    {"shiftjis",  932},
    {"sjis",      932},
    {"euckr",     949},
    {"johab",     1361},
};

enum { LEAD = 0xfffe, INVALID = 0xffff };

struct iconv {
    int from, to;       // charsets
    int ibom, obom;     // byte order mark still pending?
    int ibe;            // input is big endian?
    u16 single[2][256]; // code page from/to: what each lone byte decodes to
};

static int unicode(int charset)
{
    switch (charset & PAGE) {
    case UTF16LE: case UTF16BE: case UTF32LE: case UTF32BE:
    case ASCII: case UTF8:
        return 1;
    }
    return 0;
}

// Returns the charset by that name, or negative if unsupported.
static int lookup(const char *name)
{
    char s[16], *d = s;
    int  len = 0, iso = 0, page = 0;

    for (; *name; name++) {
        char c = *name;
        if (c=='-' || c=='_') continue;
        if (c>='A' && c<='Z') c += 'a' - 'A';
        if (len == sizeof(s)-1) return -1;
        s[len++] = c;
    }
    s[len] = 0;

    for (int i = 0; i < (int)(sizeof(names)/sizeof(*names)); i++) {
        if (!strcmp(s, names[i].name)) {
            page = names[i].charset;
        }
    }

    if (!len || !strcmp(s, "char")) {
        page = GetACP();
    } else if (!page) {
        if (!strncmp(s, "iso8859", 7)) {
            d += 7;
            iso = 28590;
        } else if (!strncmp(s, "windows", 7)) {
            d += 7;
        } else if (!strncmp(s, "ibm", 3)) {
            d += 3;
        } else if (!strncmp(s, "cp", 2)) {
            d += 2;
        }
        if (!*d || strlen(d) > 5) return -1;
        for (; *d; d++) {
            if (*d<'0' || *d>'9') return -1;
            page = page*10 + *d - '0';
        }
        if (page<1 || page>(iso ? 16 : PAGE)) return -1;
        if (iso) {
            page += iso;
        } else if (page == 367) {
            page = ASCII;
        } else if (page == 819) {
            page = 28591;
        }
    }

    if (!unicode(page)) {
        // Is it installed, and is it plain single- or double-byte? That
        // excludes the stateful and escape-based (ISO-2022, GSM, etc.).
        CPINFO info;
        if (!IsValidCodePage(page) || !GetCPInfo(page, &info)) {
            return -1;
        }
        if (page != GB18030) {
            if (info.MaxCharSize > 2) return -1;
            if (info.MaxCharSize==2 && !info.LeadByte[0]) return -1;
        }
    }
    return page;
}

static void reset(struct iconv *cd)
{
    int page = cd->from & PAGE;
    cd->ibom = !!(cd->from & BOM);
    cd->obom = !!(cd->to   & BOM);
    cd->ibe  = page==UTF16BE || page==UTF32BE;
}

static void loadpage(int page, u16 *single)
{
    for (int i = 0; i < 256; i++) {
        char  b = i, r[4];
        WCHAR w;
        single[i] = INVALID;
        if (page==GB18030 ? i-0x81u<0x7e : IsDBCSLeadByteEx(page, i)) {
            single[i] = LEAD;
        } else if (
            // Some code pages decode junk to U+0000, or ignore the high
            // bit. Trust a byte only if its character encodes back to it.
            MultiByteToWideChar(
                page, MB_ERR_INVALID_CHARS, &b, 1, &w, 1
            ) == 1 &&
            WideCharToMultiByte(page, 0, &w, 1, r, 4, 0, 0) == 1 &&
            r[0] == b
        ) {
            single[i] = w;
        }
    }
}

iconv_t iconv_open(const char *tocode, const char *fromcode)
{
    int to   = lookup(tocode);
    int from = lookup(fromcode);
    if (to<0 || from<0) {
        errno = EINVAL;
        return (iconv_t)-1;
    }

    struct iconv *cd = calloc(1, sizeof(*cd));
    if (!cd) {
        errno = ENOMEM;
        return (iconv_t)-1;
    }
    cd->from = from;
    cd->to   = to;
    reset(cd);
    if (!unicode(from)) loadpage(from, cd->single[0]);
    if (!unicode(to))   loadpage(to,   cd->single[1]);
    return cd;
}

int iconv_close(iconv_t cd)
{
    free(cd);
    return 0;
}

static u32 load(u8 *s, int len, int be)
{
    u32 r = 0;
    for (int i = 0; i < len; i++) {
        r = r<<8 | s[be ? i : len-i-1];
    }
    return r;
}

static void store(u8 *s, u32 c, int len, int be)
{
    for (int i = 0; i < len; i++) {
        s[be ? len-i-1 : i] = c >> (i*8);
    }
}

// Decode one character from the non-empty input. Returns its length,
// zero if the input is truncated, or negative if it is invalid.
static int pagedecode(int page, u16 *single, u8 *s, size_t n, u32 *c)
{
    *c = single[s[0]];
    if (*c != LEAD) {
        return *c==INVALID ? -1 : 1;
    }
    if (n < 2) return 0;
    int len = page==GB18030 && s[1]-0x30u<10 ? 4 : 2;
    if (n < (size_t)len) return 0;

    WCHAR w[2];
    switch (MultiByteToWideChar(
        page, MB_ERR_INVALID_CHARS, (char *)s, len, w, 2
    )) {
    case 1:
        // No multi-byte sequence is ASCII. Windows decodes unassigned
        // GB18030 to "?" despite MB_ERR_INVALID_CHARS.
        *c = w[0];
        return w[0]<0x80 || w[0]-0xd800u<0x800 ? -1 : len;
    case 2:
        if (w[0]-0xd800u>=0x400 || w[1]-0xdc00u>=0x400) return -1;
        *c = 0x10000 + ((w[0] - 0xd800)<<10) + (w[1] - 0xdc00);
        return len;
    }
    return -1;
}

static int decode(struct iconv *cd, u8 *s, size_t n, u32 *c)
{
    int page = cd->from & PAGE;
    int len;
    u32 lo = 0x80, hi = 0xbf;
    u32 v;

    switch (page) {
    case ASCII:
        *c = s[0];
        return s[0]<0x80 ? 1 : -1;

    case UTF8:
        v = s[0];
        if (v < 0x80) {
            *c = v;
            return 1;
        } else if (v < 0xc2) {
            return -1;
        } else if (v < 0xe0) {
            len = 2;
            v &= 0x1f;
        } else if (v < 0xf0) {
            len = 3;
            lo = v==0xe0 ? 0xa0 : lo;  // overlong
            hi = v==0xed ? 0x9f : hi;  // surrogate
            v &= 0x0f;
        } else if (v < 0xf5) {
            len = 4;
            lo = v==0xf0 ? 0x90 : lo;  // overlong
            hi = v==0xf4 ? 0x8f : hi;  // out of range
            v &= 0x07;
        } else {
            return -1;
        }
        for (int i = 1; i < len; i++) {
            if ((size_t)i == n) return 0;
            if (s[i]<lo || s[i]>hi) return -1;
            v = v<<6 | (s[i] & 0x3f);
            lo = 0x80;
            hi = 0xbf;
        }
        *c = v;
        return len;

    case UTF16LE:
    case UTF16BE:
        if (n < 2) return 0;
        *c = v = load(s, 2, cd->ibe);
        if (v-0xd800 >= 0x800) return 2;
        if (v>=0xdc00 || (cd->from & BMP)) return -1;
        if (n < 4) return 0;
        lo = load(s+2, 2, cd->ibe);
        if (lo-0xdc00 >= 0x400) return -1;
        *c = 0x10000 + ((v - 0xd800)<<10) + (lo - 0xdc00);
        return 4;

    case UTF32LE:
    case UTF32BE:
        if (n < 4) return 0;
        *c = v = load(s, 4, cd->ibe);
        return v-0xd800<0x800 || v>0x10ffff ? -1 : 4;
    }

    return pagedecode(page, cd->single[0], s, n, c);
}

// Encode one character into a buffer with room for any character.
// Returns its length, or negative if the charset lacks the character.
static int encode(struct iconv *cd, u32 c, u8 *s)
{
    int page = cd->to & PAGE;

    switch (page) {
    case ASCII:
        s[0] = c;
        return c<0x80 ? 1 : -1;

    case UTF8:
        if (c < 0x80) {
            s[0] = c;
            return 1;
        } else if (c < 0x800) {
            s[0] = 0xc0 | (c >>  6);
            s[1] = 0x80 | (c       & 0x3f);
            return 2;
        } else if (c < 0x10000) {
            s[0] = 0xe0 | (c >> 12);
            s[1] = 0x80 | (c >>  6 & 0x3f);
            s[2] = 0x80 | (c       & 0x3f);
            return 3;
        }
        s[0] = 0xf0 | (c >> 18);
        s[1] = 0x80 | (c >> 12 & 0x3f);
        s[2] = 0x80 | (c >>  6 & 0x3f);
        s[3] = 0x80 | (c       & 0x3f);
        return 4;

    case UTF16LE:
    case UTF16BE:
        if (c < 0x10000) {
            store(s, c, 2, page==UTF16BE);
            return 2;
        }
        if (cd->to & BMP) return -1;
        c -= 0x10000;
        store(s+0, 0xd800 | (c >> 10),   2, page==UTF16BE);
        store(s+2, 0xdc00 | (c & 0x3ff), 2, page==UTF16BE);
        return 4;

    case UTF32LE:
    case UTF32BE:
        store(s, c, 4, page==UTF32BE);
        return 4;
    }

    u16 *single = cd->single[1];
    if (c<0x80 && single[c]==c) {
        s[0] = c;
        return 1;
    }

    if (page == 932) {
        // Windows and JIS X 0208 disagree on six characters of Shift JIS,
        // so text written elsewhere has the other six. Accept both.
        static const u16 jis[][2] = {
            {0x00a2, 0xffe0}, {0x00a3, 0xffe1}, {0x00ac, 0xffe2},
            {0x2016, 0x2225}, {0x2212, 0xff0d}, {0x301c, 0xff5e},
        };
        for (int i = 0; i < 6; i++) {
            if (c == jis[i][0]) c = jis[i][1];
        }
    }

    WCHAR w[2] = {c};
    int   wlen = 1;
    if (c >= 0x10000) {
        w[0] = 0xd800 | ((c - 0x10000) >> 10);
        w[1] = 0xdc00 | ((c - 0x10000) & 0x3ff);
        wlen = 2;
    }

    // If the code page lacks the character then Windows quietly picks a
    // lookalike or a placeholder. Detect it by decoding the result.
    u32 r;
    int len = WideCharToMultiByte(page, 0, w, wlen, (char *)s, 4, 0, 0);
    return len>0 && pagedecode(page, single, s, len, &r)==len && r==c
        ? len : -1;
}

size_t iconv(
    iconv_t arg, char **inp, size_t *inlen, char **outp, size_t *outlen
)
{
    struct iconv *cd = arg;
    if (!inp || !*inp) {
        reset(cd);  // no shift sequences, so nothing to flush
        return 0;
    }

    u8    *in   = (u8 *)*inp;
    u8    *out  = (u8 *)*outp;
    size_t ni   = *inlen;
    size_t no   = *outlen;
    int    err  = 0;

    while (ni) {
        u32 c;
        int len = decode(cd, in, ni, &c);
        if (cd->ibom && len) {
            // Unmarked: a byte order mark, if any, selects the order
            cd->ibom = 0;
            if (len<0 || c!=0xfeff) {
                cd->ibe = 1;
                len = decode(cd, in, ni, &c);
                if (len<=0 || c!=0xfeff) {
                    cd->ibe = 0;
                    continue;
                }
            }
            in += len;
            ni -= len;
            continue;
        }
        if (len <= 0) {
            err = len ? EILSEQ : EINVAL;
            break;
        }

        u8  buf[8], *p = buf;
        if (cd->obom) {
            p += encode(cd, 0xfeff, p);
        }
        int n = encode(cd, c, p);
        if (n < 0) {
            err = EILSEQ;
            break;
        }
        n += p - buf;
        if ((size_t)n > no) {
            err = E2BIG;
            break;
        }
        memcpy(out, buf, n);
        cd->obom = 0;

        in  += len;
        ni  -= len;
        out += n;
        no  -= n;
    }

    *inp    = (char *)in;
    *inlen  = ni;
    *outp   = (char *)out;
    *outlen = no;
    if (err) {
        errno = err;
        return -1;
    }
    return 0;
}

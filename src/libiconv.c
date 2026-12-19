#if 0
# Minimal iconv(3) for GCC and GDB, built on the Windows code page tables
# Execute this source with a shell to build libiconv.a, or with the
# argument "test" to build and run its tests instead.
# This is free and unencumbered software released into the public domain.
set -e
if [ "$1" = test ]; then
    CFLAGS="-DTEST -g3 -O1 -Wall -Wextra -fsanitize=undefined -fsanitize-trap"
    (set -x; ${CC:-cc} $CFLAGS -o iconv-test.exe $0)
    ./iconv-test.exe
    rm iconv-test.exe
    exit 0
fi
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
    {"ASCII",     ASCII},
    {"US-ASCII",  ASCII},
    {"UTF-8",     UTF8},
    {"UTF-16",    UTF16LE | BOM},
    {"UTF-16LE",  UTF16LE},
    {"UTF-16BE",  UTF16BE},
    {"UCS-2",     UTF16LE | BMP},
    {"UCS-2LE",   UTF16LE | BMP},
    {"UCS-2BE",   UTF16BE | BMP},
    {"UTF-32",    UTF32LE | BOM},
    {"UTF-32LE",  UTF32LE},
    {"UTF-32BE",  UTF32BE},
    {"UCS-4",     UTF32BE},
    {"UCS-4LE",   UTF32LE},
    {"UCS-4BE",   UTF32BE},
    {"WCHAR_T",   UTF16LE},
    {"LATIN1",    28591},
    {"KOI8-R",    20866},
    {"KOI8-U",    21866},
    {"GBK",       936},
    {"GB2312",    936},
    {"EUC-CN",    936},
    {"GB18030",   GB18030},
    {"BIG5",      950},
    {"SHIFT_JIS", 932},
    {"SJIS",      932},
    {"EUC-KR",    949},
    {"JOHAB",     1361},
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

// Is it installed, and is it plain single- or double-byte? That excludes
// the stateful and the escape-based (ISO-2022, GSM, etc.).
static int supported(int charset)
{
    CPINFO info;
    int    page = charset & PAGE;
    if (unicode(page)) {
        return 1;
    } else if (!IsValidCodePage(page) || !GetCPInfo(page, &info)) {
        return 0;
    } else if (page == GB18030) {
        return 1;
    }
    return info.MaxCharSize==1 || (info.MaxCharSize==2 && info.LeadByte[0]);
}

// Lowercase the name without its "-" and "_" into a buffer of 16 bytes.
// Returns its new length, or negative if it does not fit.
static int fold(char *dst, const char *name)
{
    int len = 0;
    for (; *name; name++) {
        char c = *name;
        if (c=='-' || c=='_') continue;
        if (c>='A' && c<='Z') c += 'a' - 'A';
        if (len == 15) return -1;
        dst[len++] = c;
    }
    dst[len] = 0;
    return len;
}

// Returns the charset by that name, or negative if unsupported.
static int lookup(const char *name)
{
    char s[16], t[16], *d = s;
    int  iso = 0, page = 0;
    int  len = fold(s, name);
    if (len < 0) return -1;

    for (int i = 0; i < (int)(sizeof(names)/sizeof(*names)); i++) {
        fold(t, names[i].name);
        if (!strcmp(s, t)) {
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

    return supported(page) ? page : -1;
}

// Call the function with the name made of the prefix and the number,
// which has at least that many digits.
static int number(
    iconvlist_t *func, void *arg, const char *prefix, int n, int digits
)
{
    char buf[16], *name = buf + sizeof(buf) - 1;
    int  len = strlen(prefix);
    *name = 0;
    for (; n || digits>0; n /= 10, digits--) {
        *--name = '0' + n%10;
    }
    name -= len;
    memcpy(name, prefix, len);
    return func(1, (const char *[]){name}, arg);
}

// Testing each code page number in turn takes Windows a fifth of a
// second, so ask it which are installed. The callback gets no context,
// hence the global, but it only ever stores the same ones in it.
static u8 installed[PAGE+1];

static BOOL CALLBACK install(char *s)
{
    int page = 0;
    while (*s>='0' && *s<='9' && page<=PAGE) {
        page = page*10 + *s++ - '0';
    }
    if (page <= PAGE) installed[page] = 1;
    return 1;
}

// Like GNU libiconv, but each name is reported on its own. GDB offers
// these names for its character set settings.
void iconvlist(iconvlist_t *func, void *arg)
{
    for (int i = 0; i < (int)(sizeof(names)/sizeof(*names)); i++) {
        const char *name = names[i].name;
        if (supported(names[i].charset) && func(1, &name, arg)) return;
    }
    for (int i = 1; i <= 16; i++) {
        if (!supported(28590 + i)) continue;
        if (number(func, arg, "ISO-8859-", i, 1)) return;
    }
    EnumSystemCodePagesA(install, CP_INSTALLED);
    for (int i = 1; i <= PAGE; i++) {
        if (!installed[i] || !supported(i)) continue;
        if (number(func, arg, "CP", i, 1)) return;
        // The other names that DOS, EBCDIC, and Windows code pages go by
        if (i==874 || (i>=1250 && i<=1258)) {
            if (number(func, arg, "WINDOWS-", i, 1)) return;
        } else if (i<932 || (i>=1026 && i<1200)) {
            if (number(func, arg, "IBM", i, 3)) return;
        }
    }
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

#ifdef TEST
// $ sh libiconv.c test
//
// Known answers first. Then every code page installed is checked against
// Windows itself, where the library may be the stricter of the two, but
// must never disagree. A failure traps, and leaves iconv-test.exe behind
// to run in a debugger.

#include <stdio.h>

#define assert(c) while (!(c)) __builtin_trap()
#define NONE      ((iconv_t)-1)
#define COUNT(a)  (int)(sizeof(a) / sizeof(*(a)))

typedef struct {
    int err;    // errno if the conversion failed, otherwise zero
    int used;   // input bytes consumed
    int len;    // output bytes produced
    u8  out[64];
} result;

// Convert the input in one call, from the initial state.
static result run(iconv_t cd, const void *in, int n)
{
    result r  = {0};
    char  *i  = (char *)in;
    char  *o  = (char *)r.out;
    size_t ni = n;
    size_t no = sizeof(r.out);

    iconv(cd, 0, 0, 0, 0);
    size_t ret = iconv(cd, &i, &ni, &o, &no);
    assert(ret==0 || ret==(size_t)-1);
    r.err  = ret ? errno : 0;
    r.used = n - (int)ni;
    r.len  = (int)(sizeof(r.out) - no);
    assert(i == (char *)in + r.used);
    assert(o == (char *)r.out + r.len);
    return r;
}

static void expect(
    char *to, char *from, char *in, int n, int err, int used,
    char *out, int len
)
{
    iconv_t cd = iconv_open(to, from);
    if (cd == NONE) {
        assert(errno == EINVAL);  // a code page that is not installed
        return;
    }
    result r = run(cd, in, n);
    assert(r.err  == err);
    assert(r.used == used);
    assert(r.len  == len);
    assert(!memcmp(r.out, out, len));
    assert(!iconv_close(cd));
}

#define T(to, from, in, err, used, out) \
    expect(to, from, in, sizeof(in)-1, err, used, out, sizeof(out)-1)

static void test_answers(void)
{
    // Unicode encodings
    T("UTF-16LE", "UTF-8",    "\xf0\x9f\x98\x80", 0, 4, "\x3d\xd8\x00\xde");
    T("UTF-16BE", "UTF-8",    "\xf0\x9f\x98\x80", 0, 4, "\xd8\x3d\xde\x00");
    T("UTF-32LE", "UTF-8",    "\xf0\x9f\x98\x80", 0, 4, "\x00\xf6\x01\x00");
    T("UTF-32BE", "UTF-8",    "\xf0\x9f\x98\x80", 0, 4, "\x00\x01\xf6\x00");
    T("UTF-8",    "UTF-16BE", "\xd8\x3d\xde\x00", 0, 4, "\xf0\x9f\x98\x80");
    T("WCHAR_T",  "UTF-8",    "A",                0, 1, "A\0");
    T("UCS-2",    "UTF-8",    "A\xe4\xbd\xa0",    0, 4, "A\0\x60\x4f");
    T("UCS-4",    "UTF-8",    "A",                0, 1, "\0\0\0A");
    T("UTF-8",    "UCS-4",    "\0\x01\xf6\x00",   0, 4, "\xf0\x9f\x98\x80");
    T("UTF-8",    "ASCII",    "a\\~",             0, 3, "a\\~");

    // Invalid UTF-8: overlong, surrogate, out of range, stray bytes
    T("UTF-16LE", "UTF-8", "a\xc0\x80",         EILSEQ, 1, "a\0");
    T("UTF-16LE", "UTF-8", "\xe0\x80\x80",      EILSEQ, 0, "");
    T("UTF-16LE", "UTF-8", "\xed\xa0\x80",      EILSEQ, 0, "");
    T("UTF-16LE", "UTF-8", "\xf4\x90\x80\x80",  EILSEQ, 0, "");
    T("UTF-16LE", "UTF-8", "\x80",              EILSEQ, 0, "");
    T("UTF-16LE", "UTF-8", "\xff",              EILSEQ, 0, "");
    T("UTF-16LE", "UTF-8", "\xe4\xbd\x20",      EILSEQ, 0, "");

    // Invalid UTF-16 and UTF-32, and surrogates where there are none
    T("UTF-8",   "UTF-16LE", "\x00\xde",         EILSEQ, 0, "");
    T("UTF-8",   "UTF-16LE", "\x3d\xd8" "A\0",   EILSEQ, 0, "");
    T("UTF-8",   "UTF-32LE", "\x00\xd8\x00\x00", EILSEQ, 0, "");
    T("UTF-8",   "UTF-32LE", "\x00\x00\x11\x00", EILSEQ, 0, "");
    T("UTF-8",   "UCS-2LE",  "\x3d\xd8\x00\xde", EILSEQ, 0, "");
    T("UCS-2LE", "UTF-8",    "\xf0\x9f\x98\x80", EILSEQ, 0, "");

    // Truncated input is EINVAL, and what came before it is converted
    T("UTF-16LE", "UTF-8",    "a\xe4\xbd",  EINVAL, 1, "a\0");
    T("UTF-8",    "UTF-16LE", "A\0\x3d",    EINVAL, 2, "A");
    T("UTF-8",    "UTF-16LE", "\x3d\xd8",   EINVAL, 0, "");
    T("UTF-8",    "UTF-32BE", "\0\0\0",     EINVAL, 0, "");
    T("UTF-8",    "GBK",      "a\xc4",      EINVAL, 1, "a");
    T("UTF-8",    "GBK",      "a\xc4\x20",  EILSEQ, 1, "a");
    T("UTF-8",    "GB18030",  "\x94\x39",   EINVAL, 0, "");

    // Byte order marks: read and written only where unmarked, only first
    T("UTF-8",  "UTF-16",   "\xff\xfe" "A\0",         0, 4, "A");
    T("UTF-8",  "UTF-16",   "\xfe\xff\0A",            0, 4, "A");
    T("UTF-8",  "UTF-16",   "A\0",                    0, 2, "A");
    T("UTF-8",  "UTF-16",   "\xff\xfe",               0, 2, "");
    T("UTF-8",  "UTF-16",   "\xff",                   EINVAL, 0, "");
    T("UTF-8",  "UTF-16",   "\xff\xfe" "A\0\xff\xfe", 0, 6, "A\xef\xbb\xbf");
    T("UTF-8",  "UTF-16",   "\xfe\xff\0A\xff\xfe",    0, 6, "A\xef\xbf\xbe");
    T("UTF-8",  "UTF-16LE", "\xff\xfe" "A\0",   0, 4, "\xef\xbb\xbf" "A");
    T("UTF-8",  "UTF-32",   "\xff\xfe\0\0A\0\0\0",    0, 8, "A");
    T("UTF-8",  "UTF-32",   "\0\0\xfe\xff\0\0\0A",    0, 8, "A");
    T("UTF-8",  "UTF-32",   "\xff\xfe\0",             EINVAL, 0, "");
    T("UTF-16", "UTF-8",    "A",                      0, 1, "\xff\xfe" "A\0");
    T("UTF-16", "UTF-8",    "",                       0, 0, "");
    T("UTF-32", "UTF-8",    "A",          0, 1, "\xff\xfe\0\0A\0\0\0");
    T("UTF-16", "UTF-16",   "\xfe\xff\0A",            0, 4, "\xff\xfe" "A\0");

    // Code pages
    T("GBK",          "UTF-8",   "\xe4\xbd\xa0",     0, 3, "\xc4\xe3");
    T("UTF-8",        "GB2312",  "\xba\xc3",         0, 2, "\xe5\xa5\xbd");
    T("GB18030",      "UTF-8",   "\xe2\x82\xac",     0, 3, "\xa2\xe3");
    T("GB18030",      "UTF-8",   "\xf0\x9f\x98\x80", 0, 4, "\x94\x39\xfc\x36");
    T("UTF-8",        "GB18030", "\x94\x39\xfc\x36", 0, 4, "\xf0\x9f\x98\x80");
    T("SHIFT_JIS",    "UTF-8",   "\xe6\x97\xa5",     0, 3, "\x93\xfa");
    T("UTF-8",        "CP932",   "a\\~",             0, 3, "a\\~");
    T("BIG5",         "UTF-8",   "\xe4\xbd\xa0",     0, 3, "\xa7\x41");
    T("EUC-KR",       "UTF-8",   "\xed\x95\x9c",     0, 3, "\xc7\xd1");
    T("WINDOWS-1252", "UTF-8",   "\xe2\x82\xac",     0, 3, "\x80");
    T("ISO-8859-15",  "UTF-8",   "\xe2\x82\xac",     0, 3, "\xa4");
    T("LATIN1",       "UTF-8",   "\xc3\xbf",         0, 2, "\xff");
    T("KOI8-R",       "UTF-8",   "\xd0\x96",         0, 2, "\xf6");
    T("CP437",        "UTF-8",   "\xe2\x96\x88",     0, 3, "\xdb");
    T("IBM850",       "UTF-8",   "\xc3\xa9",         0, 2, "\x82");
    T("IBM037",       "UTF-8",   "A1",               0, 2, "\xc1\xf1");

    // Windows would substitute a lookalike for each of these
    T("CP1252",     "UTF-8",      "x\xc4\x80",      EILSEQ, 1, "x");  // A
    T("CP1252",     "UTF-8",      "x\xe2\x88\x9e",  EILSEQ, 1, "x");  // 8
    T("ISO-8859-1", "UTF-8",      "\xef\xbc\xa1",   EILSEQ, 0, "");   // A
    T("ASCII",      "ISO-8859-1", "a\xe9",          EILSEQ, 1, "a");  // e
    T("UTF-8",      "ASCII",      "a\xe1",          EILSEQ, 1, "a");  // a
    T("GBK",        "UTF-8",      "\xc3\x80",       EILSEQ, 0, "");   // a`

    // Shift JIS takes the JIS X 0208 variants, but decodes as Windows
    T("CP932", "UTF-8", "\xe3\x80\x9c", 0, 3, "\x81\x60");  // U+301C
    T("CP932", "UTF-8", "\xef\xbd\x9e", 0, 3, "\x81\x60");  // U+FF5E
    T("CP932", "UTF-8", "\xe2\x88\x92", 0, 3, "\x81\x7c");  // U+2212
    T("CP932", "UTF-8", "\xe2\x80\x96", 0, 3, "\x81\x61");  // U+2016
    T("CP932", "UTF-8", "\xc2\xa2",     0, 2, "\x81\x91");  // U+00A2
    T("CP932", "UTF-8", "\xc2\xa3",     0, 2, "\x81\x92");  // U+00A3
    T("CP932", "UTF-8", "\xc2\xac",     0, 2, "\x81\xca");  // U+00AC
    T("UTF-8", "CP932", "\x81\x60",     0, 2, "\xef\xbd\x9e");
    T("UTF-8", "CP932", "\x81\x7c",     0, 2, "\xef\xbc\x8d");
    T("CP936", "UTF-8", "\xc2\xa2",     EILSEQ, 0, "");
}

static void test_names(void)
{
    static const struct {
        char *name;
        int   charset;
    } good[] = {
        {"UTF-8",       UTF8},          {"utf8",         UTF8},
        {"Utf_8",       UTF8},          {"CP65001",      UTF8},
        {"UTF-16",      UTF16LE | BOM}, {"UTF-16LE",     UTF16LE},
        {"utf16be",     UTF16BE},       {"CP1200",       UTF16LE},
        {"wchar_t",     UTF16LE},       {"UCS-2",        UTF16LE | BMP},
        {"UCS-2BE",     UTF16BE | BMP}, {"UTF-32",       UTF32LE | BOM},
        {"UTF-32BE",    UTF32BE},       {"UCS-4",        UTF32BE},
        {"UCS-4LE",     UTF32LE},       {"ASCII",        ASCII},
        {"US-ASCII",    ASCII},         {"CP367",        ASCII},
        {"ISO-8859-1",  28591},         {"ISO_8859-1",   28591},
        {"iso8859-01",  28591},         {"ISO-8859-15",  28605},
        {"latin1",      28591},         {"IBM819",       28591},
        {"GBK",         936},           {"CP936",        936},
        {"936",         936},           {"Windows-936",  936},
        {"CP00936",     936},           {"GB2312",       936},
        {"EUC-CN",      936},           {"GB18030",      GB18030},
        {"BIG5",        950},           {"Big-5",        950},
        {"SHIFT_JIS",   932},           {"Shift-JIS",    932},
        {"sjis",        932},           {"EUC-KR",       949},
        {"JOHAB",       1361},          {"KOI8-R",       20866},
        {"koi8u",       21866},         {"WINDOWS-1252", 1252},
        {"windows1251", 1251},          {"CP437",        437},
        {"IBM850",      850},           {"ibm-037",      37},
    };
    static const char *bad[] = {
        "UTF-7", "CP65000", "ISO-2022-JP", "CP50220", "HZ", "CP52936",
        "EUC-JP", "EUC-TW", "CP0", "CP66736", "CP77537", "CP123456",
        "9360000000", "ISO-8859-0", "ISO-8859-17", "ISO-8859-", "CP", "CP-",
        "IBM", "windows", "GBK//TRANSLIT", "UTF-8//IGNORE", "gbk ", " ",
        "UTF-8x", "x-UTF-8", "UCS2BEE", "CP1252.", "CP-1x",
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    };

    for (int i = 0; i < COUNT(good); i++) {
        int charset = good[i].charset;
        int have    = unicode(charset) || IsValidCodePage(charset);
        assert(lookup(good[i].name) == (have ? charset : -1));
    }

    for (int i = 0; i < COUNT(bad); i++) {
        errno = 0;
        assert(iconv_open(bad[i], "UTF-8") == NONE);
        assert(errno == EINVAL);
        errno = 0;
        assert(iconv_open("UTF-8", bad[i]) == NONE);
        assert(errno == EINVAL);
    }

    // The process code page, which may be UTF-8
    assert(lookup("char") == (int)GetACP());
    assert(lookup("")     == (int)GetACP());
}

static void test_state(void)
{
    char   out[16], *i, *o;
    size_t ni, no;

    // The mark goes out with the first character, or not at all
    iconv_t cd = iconv_open("UTF-16", "UTF-8");
    char ab[] = "AB";
    i = ab; ni = 2; o = out; no = 3;
    assert(iconv(cd, &i, &ni, &o, &no)==(size_t)-1 && errno==E2BIG);
    assert(i==ab && ni==2 && o==out && no==3);
    no = 4;
    assert(iconv(cd, &i, &ni, &o, &no)==(size_t)-1 && errno==E2BIG);
    assert(i==ab+1 && ni==1 && o==out+4 && no==0);
    assert(!memcmp(out, "\xff\xfe" "A\0", 4));
    no = 2;
    assert(!iconv(cd, &i, &ni, &o, &no) && !ni && !no);
    assert(!memcmp(out+4, "B\0", 2));

    // A reset writes nothing, and the mark is due again
    o = out; no = 16;
    assert(!iconv(cd, 0, 0, &o, &no) && o==out && no==16);
    i = ab; ni = 1;
    assert(!iconv(cd, &i, &ni, &o, &no) && no==12);
    assert(!memcmp(out, "\xff\xfe" "A\0", 4));
    i = 0;
    assert(!iconv(cd, &i, &ni, &o, &no));
    assert(!iconv(cd, 0, 0, 0, 0));
    i = ab; ni = 0; o = out; no = 0;
    assert(!iconv(cd, &i, &ni, &o, &no) && i==ab && o==out);
    assert(!iconv_close(cd));

    // The byte order holds from one call to the next, until a reset
    cd = iconv_open("UTF-8", "UTF-16");
    char be[] = "\xfe\xff\0A", le[] = "B\0";
    i = be; ni = 2; o = out; no = 16;
    assert(!iconv(cd, &i, &ni, &o, &no) && !ni && no==16);
    i = be+2; ni = 2;
    assert(!iconv(cd, &i, &ni, &o, &no) && no==15 && out[0]=='A');
    iconv(cd, 0, 0, 0, 0);
    i = le; ni = 2; o = out; no = 16;
    assert(!iconv(cd, &i, &ni, &o, &no) && no==15 && out[0]=='B');
    iconv_close(cd);

    // A character that does not fit is not written in part
    cd = iconv_open("UTF-16LE", "UTF-8");
    char big[] = "a\xf0\x9f\x98\x80";
    i = big; ni = 5; o = out; no = 5;
    assert(iconv(cd, &i, &ni, &o, &no)==(size_t)-1 && errno==E2BIG);
    assert(i==big+1 && ni==4 && o==out+2 && no==3);
    iconv_close(cd);
}

// Every code point survives every Unicode encoding, and cut short at any
// length it is truncated, never invalid.
static void test_unicode(void)
{
    static char *forms[] = {
        "UTF-8", "UTF-16LE", "UTF-16BE", "UTF-32BE", "UTF-16", "UTF-32",
    };
    for (int f = 0; f < COUNT(forms); f++) {
        iconv_t enc = iconv_open(forms[f], "UTF-32LE");
        iconv_t dec = iconv_open("UTF-32LE", forms[f]);
        for (u32 c = 0; c < 0x110400; c++) {
            result e = run(enc, &c, 4);
            if (c-0xd800<0x800 || c>0x10ffff) {
                assert(e.err==EILSEQ && !e.used && !e.len);
                continue;
            }
            assert(!e.err && e.used==4);
            result d = run(dec, e.out, e.len);
            assert(!d.err && d.used==e.len && d.len==4);
            assert(load(d.out, 4, 0) == c);
            for (int cut = 1; f<4 && cut<e.len; cut++) {
                d = run(dec, e.out, cut);
                assert(d.err==EINVAL && !d.used && !d.len);
            }
        }
        iconv_close(enc);
        iconv_close(dec);
    }
}

static int whole(iconv_t cd, void *in, size_t n, u8 *out, size_t cap)
{
    char  *i  = in;
    char  *o  = (char *)out;
    size_t no = cap;
    iconv(cd, 0, 0, 0, 0);
    assert(!iconv(cd, &i, &n, &o, &no));
    return (int)(cap - no);
}

// Input that arrives a byte at a time, and output that leaves through a
// small buffer, must come to the same as a single call.
static void test_pieces(void)
{
    static char *sets[] = {
        "UTF-8", "UTF-16", "UTF-16BE", "UTF-32", "UCS-2", "ASCII",
        "GB18030", "GBK", "CP932", "BIG5", "CP949", "CP1252", "IBM037",
    };
    static const u32 sample[] = {
        'a', 0xe9, 0x20ac, 0x4f60, 0x597d, '\\', 0x3042, 0xd55c, 0x416,
        0x1f600, 0xfeff, 'z',
    };
    iconv_t enc[COUNT(sets)];
    for (int s = 0; s < COUNT(sets); s++) {
        enc[s] = iconv_open(sets[s], "UTF-32LE");
    }

    for (int f = 0; f < COUNT(sets); f++) {
        for (int t = 0; t < COUNT(sets); t++) {
            if (enc[f]==NONE || enc[t]==NONE) continue;  // not installed
            iconv_t cd = iconv_open(sets[t], sets[f]);
            assert(cd != NONE);

            // As much of the sample as both can express
            u32 text[COUNT(sample)];
            int count = 0;
            for (int k = 0; k < COUNT(sample); k++) {
                if (!run(enc[f], sample+k, 4).err &&
                    !run(enc[t], sample+k, 4).err) {
                    text[count++] = sample[k];
                }
            }
            u8  src[64], want[64], got[128];
            int n   = whole(enc[f], text, count*4, src, sizeof(src));
            int len = whole(cd, src, n, want, sizeof(want));

            for (int room = 1; room <= 9; room++) {
                int used = 0, out = 0, cap = room;
                iconv(cd, 0, 0, 0, 0);
                for (int fed = 1; fed <= n;) {
                    char  *i  = (char *)src + used;
                    char  *o  = (char *)got + out;
                    size_t ni = fed - used;
                    size_t no = cap;
                    size_t r  = iconv(cd, &i, &ni, &o, &no);
                    used = fed - (int)ni;
                    out += cap - (int)no;
                    assert(out <= len);
                    if (r && errno==E2BIG) {
                        // A mark and a character are 8 bytes at most
                        assert(cap<8 || (int)no<cap);
                        cap = (int)no==cap ? 8 : room;
                        continue;
                    }
                    assert(!r || (errno==EINVAL && fed<n));
                    assert(r || used==fed);
                    cap = room;
                    fed++;
                }
                assert(used==n && out==len && !memcmp(got, want, len));
            }
            iconv_close(cd);
        }
    }
}

// Do these bytes mean exactly this one character to Windows?
static int agrees(int page, u8 *s, int len, u32 c)
{
    WCHAR w[4];
    u32   r = -1;
    switch (MultiByteToWideChar(
        page, MB_ERR_INVALID_CHARS, (char *)s, len, w, 4
    )) {
    case 1:
        r = w[0];
        break;
    case 2:
        if (w[0]-0xd800u<0x400 && w[1]-0xdc00u<0x400) {
            r = 0x10000 + ((w[0] - 0xd800)<<10) + (w[1] - 0xdc00);
        }
    }
    return r == c;
}

static void multibyte(int page, iconv_t dec, iconv_t enc, u8 *s, int n)
{
    result d = run(dec, s, n);
    if (d.err) {
        assert(d.err==EILSEQ && !d.used && !d.len);
        return;
    }
    assert(d.used==n && d.len==4);
    u32 c = load(d.out, 4, 0);
    assert(c >= 0x80);
    assert(agrees(page, s, n, c));

    // It may encode some other way, or not at all, but never as another
    result e = run(enc, &c, 4);
    if (e.err) {
        assert(e.err == EILSEQ);
        return;
    }
    d = run(dec, e.out, e.len);
    assert(!d.err && d.used==e.len && d.len==4 && load(d.out, 4, 0)==c);
}

// Returns the number of code pages checked.
static int test_pages(void)
{
    int count = 0;
    for (int page = 1; page < 65536; page++) {
        char name[16];
        sprintf(name, "CP%d", page);
        iconv_t dec = iconv_open("UTF-32LE", name);
        iconv_t enc = iconv_open(name, "UTF-32LE");
        assert((dec == NONE) == (enc == NONE));
        if (dec == NONE) continue;
        if (lookup(name)!=page || unicode(page)) {
            iconv_close(dec);  // an alias, or not from Windows
            iconv_close(enc);
            continue;
        }
        count++;

        // Whatever encodes must decode to the same, and Windows must
        // agree that those bytes are that character, not a lookalike.
        for (u32 c = 0; c < 0x110000; c += c<0x10000||page==GB18030 ? 1 : 17) {
            static const u16 jis[] = {
                0x00a2, 0xffe0, 0x00a3, 0xffe1, 0x00ac, 0xffe2,
                0x2016, 0x2225, 0x2212, 0xff0d, 0x301c, 0xff5e,
            };
            result e = run(enc, &c, 4);
            if (e.err) {
                assert(e.err==EILSEQ && !e.used && !e.len);
                continue;
            }
            u32 same = c;
            for (int i = 0; page==932 && i<COUNT(jis); i += 2) {
                if (c == jis[i]) same = jis[i+1];
            }
            result d = run(dec, e.out, e.len);
            assert(!d.err && d.used==e.len && d.len==4);
            assert(load(d.out, 4, 0) == same);
            assert(agrees(page, e.out, e.len, same));
        }

        // A byte that decodes must encode as itself. Anything longer must
        // not decode to ASCII, and Windows must agree with the result.
        for (int b = 0; b < 256; b++) {
            u8     s[4] = {b, 0, 0x81, 0};
            result d    = run(dec, s, 1);
            if (!d.err) {
                assert(d.used==1 && d.len==4);
                result e = run(enc, d.out, 4);
                assert(!e.err && e.len==1 && e.out[0]==b);
                continue;
            } else if (d.err == EILSEQ) {
                assert(!d.used && !d.len);
                continue;
            }
            assert(d.err == EINVAL);  // lead byte
            for (int t = 0; t < 256; t++) {
                s[1] = t;
                if (run(dec, s, 2).err != EINVAL) {
                    multibyte(page, dec, enc, s, 2);
                    continue;
                }
                assert(page == GB18030);  // four bytes
                assert(run(dec, s, 3).err == EINVAL);
                for (int q = 0x80*12; q < 0x100*12; q++) {
                    s[2] = q / 12;
                    s[3] = q%12 + 0x2f;
                    multibyte(page, dec, enc, s, 4);
                }
            }
        }

        iconv_close(dec);
        iconv_close(enc);
    }
    return count;
}

typedef struct {
    int count;  // names so far
    int limit;  // stop after this many
    int wide;   // which of the names that GDB needs have appeared
} listing;

static int list_one(unsigned count, const char *const *names, void *arg)
{
    // GDB finds the byte orders of a wide charset by these suffixes
    static const char *wide[] = {
        "UTF-16LE", "UTF-16BE", "UTF-32LE", "UTF-32BE",
    };
    listing *l = arg;
    assert(count == 1);
    for (int i = 0; i < COUNT(wide); i++) {
        if (!strcmp(names[0], wide[i])) l->wide |= 1 << i;
    }

    iconv_t to   = iconv_open(names[0], "UTF-8");
    iconv_t from = iconv_open("UTF-8", names[0]);
    assert(to!=NONE && from!=NONE);
    iconv_close(to);
    iconv_close(from);
    return ++l->count == l->limit;
}

// Every name listed must open, and the listing must stop when told to.
static void test_list(int pages)
{
    listing all = {0, 0, 0};
    iconvlist(list_one, &all);
    assert(all.count > pages);
    assert(all.wide == 15);

    listing some = {0, 3, 0};
    iconvlist(list_one, &some);
    assert(some.count == 3);
}

int main(void)
{
    test_answers();
    test_names();
    test_state();
    test_unicode();
    test_pieces();
    int pages = test_pages();
    test_list(pages);
    printf("ok, %d code pages checked\n", pages);
    return 0;
}
#endif

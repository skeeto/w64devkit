#if 0
# memset, memcpy, memmove, memcmp, and strlen using SSE2, and AVX2 on x64
# Execute this source with a shell to build libmemory.a.
# This is free and unencumbered software released into the public domain.
set -e
CFLAGS="-O2 -msse2 -fno-builtin -fno-asynchronous-unwind-tables -fno-ident"
objects=""
compile() {  # function, object suffix, extra flags
    FUNC="$(echo $1 | tr '[:lower:]' '[:upper:]')"
    OBJ="$1$2.o"
    objects="$objects $OBJ"
    (set -x; ${CC:-cc} -c -D$FUNC -Wa,--no-pad-sections $CFLAGS $3 -o $OBJ "$0")
}
for func in memset memcpy memmove memcmp strlen; do
    compile $func
done
if echo __amd64 | ${CC:-cc} -E - | grep -q ^1; then
    for func in memset memmove memcmp strlen; do
        compile $func _avx2 -mavx2
    done
fi
rm -f "${DESTDIR}libmemory.a"
${AR:-ar} r "${DESTDIR}libmemory.a" $objects
rm $objects
exit 0
#endif

// Each algorithm is written once in terms of V, an N-byte vector. On x64
// it's compiled a second time for AVX2, to which the SSE2 version defers
// for longer inputs. Goals, in order:
//
// * Random, short lengths. Mispredicted branches on length dominate, so
//   use few size classes, each covered by overlapping loads and stores.
// * No slow cases: no x86 string instructions, no non-temporal stores.
// * On x64, touch only volatile registers and no stack. Such functions
//   need no unwind tables, so faults on bad pointers are easy to debug.

typedef __SIZE_TYPE__    size_t;
typedef __INTPTR_TYPE__  intptr_t;
typedef __UINTPTR_TYPE__ uintptr_t;
typedef unsigned char    u8;

#if __AVX2__
enum { N = 32 };
#  define ctz(x)    (size_t)__builtin_ctzll(x)
#  define mask(v)   (unsigned)__builtin_ia32_pmovmskb256(v)
#  define min(a, b) __builtin_ia32_pminub256(a, b)
#else
enum { N = 16 };
#  define ctz(x)    (size_t)__builtin_ctz(x)
#  define mask(v)   (unsigned)__builtin_ia32_pmovmskb128(v)
#  define min(a, b) __builtin_ia32_pminub128(a, b)
#endif

typedef char      __attribute((vector_size(N), may_alias))             V;
typedef char      __attribute((vector_size(N), may_alias, aligned(1))) U;
typedef int       __attribute((may_alias, aligned(1)))                 i32;
typedef long long __attribute((may_alias, aligned(1)))                 i64;

// Windows shares processor features with all processes at a fixed address.
// This is IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE), and
// zero if Windows is too old to know about it. Define as 0 or 1 to test.
#ifndef AVX2
#  if _WIN32 && __amd64
#    define AVX2 *(volatile char *)0x7ffe029c
#  else
#    define AVX2 0
#  endif
#endif

#if MEMSET
static void *set(char *d, int c, size_t len)  // len >= N
{
    V v = (V){0} + (char)c;
    if (len <= 4*N) {
        size_t k = (len-1)/2 & N;  // 0 or N
        *(U *)(d)         = v;
        *(U *)(d+k)       = v;
        *(U *)(d+len-N-k) = v;
        *(U *)(d+len-N)   = v;
        return d;
    }

    char *p = d + N - (uintptr_t)d%N;
    char *e = d + len - 4*N;
    *(U *)d = v;
    for (; p < e; p += 4*N) {
        *(V *)(p+0*N) = v;
        *(V *)(p+1*N) = v;
        *(V *)(p+2*N) = v;
        *(V *)(p+3*N) = v;
    }
    *(U *)(e+0*N) = v;
    *(U *)(e+1*N) = v;
    *(U *)(e+2*N) = v;
    *(U *)(e+3*N) = v;
    return d;
}

void *__memset_avx2(void *, int, size_t);

#if __AVX2__
void *__memset_avx2(void *dst, int c, size_t len)
{
    return set(dst, c, len);
}
#else
void *memset(void *dst, int c, size_t len)
{
    char *d = dst;
    if (len >= 16) {
        if (len>64 && AVX2) {
            return __memset_avx2(dst, c, len);
        }
        return set(dst, c, len);
    } else if (len >= 4) {
        size_t k = len/2 & 4;  // 0 or 4
        int    v = (unsigned char)c * 0x01010101;
        *(i32 *)(d)         = v;
        *(i32 *)(d+k)       = v;
        *(i32 *)(d+len-4-k) = v;
        *(i32 *)(d+len-4)   = v;
    } else if (len) {
        d[0]     = (char)c;
        d[len/2] = (char)c;
        d[len-1] = (char)c;
    }
    return dst;
}
#endif
#endif

#if MEMCPY || MEMMOVE
// Choose a direction for copying many vectors.
//
// If the buffers overlap, loads must stay ahead of stores. Otherwise only
// speed matters: A load may wait on recent stores to addresses matching in
// the low bits. If d is a little ahead of s, modulo a page, then copying
// forward that's every load, and it's many times slower if they also match
// modulo 1MiB. So treat this case like overlap, too. The effect fades with
// distance, and is gone by 1280 bytes.
static int backward(char *d, char *s, size_t len)
{
    uintptr_t ahead = (uintptr_t)d - (uintptr_t)s;
    uintptr_t alias = ahead % 4096;
    return ahead<len || (alias && alias<1280 && alias<len && -ahead>=len);
}

// Always load before a store might clobber it.
static void *copy(char *d, char *s, size_t len)  // len >= N
{
    intptr_t delta = (uintptr_t)s - (uintptr_t)d;
    if (len <= 4*N) {
        size_t k = (len-1)/2 & N;  // 0 or N
        V v0 = *(U *)(s);
        V v1 = *(U *)(s+k);
        V v2 = *(U *)(s+len-N-k);
        V v3 = *(U *)(s+len-N);
        *(U *)(d)         = v0;
        *(U *)(d+k)       = v1;
        *(U *)(d+len-N-k) = v2;
        *(U *)(d+len-N)   = v3;

    } else if (!backward(d, s, len)) {
        // Forward, storing to aligned addresses
        char *p = d + N - (uintptr_t)d%N;
        char *e = d + len - 4*N;
        V head  = *(U *)s;
        V tail0 = *(U *)(e+delta+0*N);
        V tail1 = *(U *)(e+delta+1*N);
        V tail2 = *(U *)(e+delta+2*N);
        V tail3 = *(U *)(e+delta+3*N);
        for (; p < e; p += 4*N) {
            *(V *)(p+0*N) = *(U *)(p+delta+0*N);
            *(V *)(p+1*N) = *(U *)(p+delta+1*N);
            *(V *)(p+2*N) = *(U *)(p+delta+2*N);
            *(V *)(p+3*N) = *(U *)(p+delta+3*N);
        }
        *(U *)d = head;
        *(U *)(e+0*N) = tail0;
        *(U *)(e+1*N) = tail1;
        *(U *)(e+2*N) = tail2;
        *(U *)(e+3*N) = tail3;

    } else {
        // Backward, the same in reverse
        char *e = d + len;
        char *p = e - (uintptr_t)e%N;
        V head0 = *(U *)(s+0*N);
        V head1 = *(U *)(s+1*N);
        V head2 = *(U *)(s+2*N);
        V head3 = *(U *)(s+3*N);
        V tail  = *(U *)(e+delta-N);
        for (; p > d+4*N; p -= 4*N) {
            *(V *)(p-1*N) = *(U *)(p+delta-1*N);
            *(V *)(p-2*N) = *(U *)(p+delta-2*N);
            *(V *)(p-3*N) = *(U *)(p+delta-3*N);
            *(V *)(p-4*N) = *(U *)(p+delta-4*N);
        }
        *(U *)(e-N)   = tail;
        *(U *)(d+0*N) = head0;
        *(U *)(d+1*N) = head1;
        *(U *)(d+2*N) = head2;
        *(U *)(d+3*N) = head3;
    }
    return d;
}

void *__memmove_avx2(void *, void *, size_t);

#if __AVX2__
void *__memmove_avx2(void *dst, void *src, size_t len)
{
    return copy(dst, src, len);
}
#else
typedef int __attribute((vector_size(16))) I;

static I load4(char *p)
{
    I v = {*(i32 *)p};
    asm ("" : "+x"(v));  // keep out of scarce general purpose registers
    return v;
}

static void store4(char *p, I v)
{
    *(i32 *)p = v[0];
}

#if MEMCPY
#  define memmove memcpy
#endif
void *memmove(void *dst, void *src, size_t len)
{
    char *d = dst;
    char *s = src;
    if (len >= 16) {
        if (len>64 && AVX2) {
            return __memmove_avx2(dst, src, len);
        }
        return copy(dst, src, len);
    } else if (len == 8) {
        // Likely an object. Avoid a store forwarding stall on its next load.
        *(i64 *)d = *(i64 *)s;
    } else if (len >= 4) {
        size_t k = len/2 & 4;  // 0 or 4
        I v0 = load4(s);
        I v1 = load4(s+k);
        I v2 = load4(s+len-4-k);
        I v3 = load4(s+len-4);
        store4(d,         v0);
        store4(d+k,       v1);
        store4(d+len-4-k, v2);
        store4(d+len-4,   v3);
    } else if (len) {
        char v0 = s[0];
        char v1 = s[len/2];
        char v2 = s[len-1];
        d[0]     = v0;
        d[len/2] = v1;
        d[len-1] = v2;
    }
    return dst;
}
#endif
#endif

#if MEMCMP || STRLEN
// Would loading 32 bytes stray into the next page, which may not exist?
static int crosses(void *p)
{
    return (uintptr_t)p%4096 > 4096-32;
}
#endif

#if MEMCMP
// Return a bit set of the bytes that differ.
static unsigned different(V equal)
{
    return mask(equal) ^ -1u>>(32-N);
}

static int compare(u8 *a, u8 *b, size_t len)  // len >= 2*N
{
    intptr_t delta = (uintptr_t)b - (uintptr_t)a;
    if (len > 4*N) {
        // Check the first N bytes, then load a at aligned addresses, and
        // leave the block with a difference, or the last one, for below.
        u8 *p = a + N - (uintptr_t)a%N;
        u8 *e = a + len - 4*N;
        unsigned m = different(*(U *)a == *(U *)b);
        if (m) {
            size_t i = ctz(m);
            return a[i] - b[i];
        }
        for (; p < e; p += 4*N) {
            V v0 = *(U *)(p+delta+0*N) == *(V *)(p+0*N);
            V v1 = *(U *)(p+delta+1*N) == *(V *)(p+1*N);
            V v2 = *(U *)(p+delta+2*N) == *(V *)(p+2*N);
            V v3 = *(U *)(p+delta+3*N) == *(V *)(p+3*N);
            if (different(v0 & v1 & v2 & v3)) break;
        }
        a   = p<e ? p : e;
        b   = a + delta;
        len = 4*N;
    }

    V v0 = *(U *)(a)         == *(U *)(b);
    V v1 = *(U *)(a+N)       == *(U *)(b+N);
    V v2 = *(U *)(a+len-2*N) == *(U *)(b+len-2*N);
    V v3 = *(U *)(a+len-1*N) == *(U *)(b+len-1*N);
    if (!different(v0 & v1 & v2 & v3)) {
        return 0;
    }

    size_t   i = 0;
    unsigned m = different(v0);
    if (!m) { i = N;       m = different(v1); }
    if (!m) { i = len-2*N; m = different(v2); }
    if (!m) { i = len-1*N; m = different(v3); }
    i += ctz(m);
    return a[i] - b[i];
}

int __memcmp_avx2(void *, void *, size_t);

#if __AVX2__
int __memcmp_avx2(void *s1, void *s2, size_t len)
{
    return compare(s1, s2, len);
}
#else
int memcmp(void *s1, void *s2, size_t len)
{
    u8 *a = s1;
    u8 *b = s2;
    if (len > 32) {
        if (len>64 && AVX2) {
            return __memcmp_avx2(s1, s2, len);
        }
        return compare(s1, s2, len);
    } else if (len && !crosses(a) && !crosses(b)) {
        // Load too much, then ignore the excess
        unsigned m = different(*(U *)(a+ 0) == *(U *)(b+ 0))
                   | different(*(U *)(a+16) == *(U *)(b+16)) << 16;
        m &= -1u >> (32 - len);
        if (!m) return 0;
        size_t i = ctz(m);
        return a[i] - b[i];
    }
    for (size_t i = 0; i < len; i++) {
        if (a[i] != b[i]) return a[i] - b[i];
    }
    return 0;
}
#endif
#endif

#if STRLEN
// Return a bit set of the zero bytes in a, then b.
static size_t zeros(V a, V b)
{
    return (size_t)mask(b == 0)<<N | mask(a == 0);
}

// Find the terminator starting from p, which must be aligned to 2*N.
static size_t length(char *s, char *p)
{
    for (;; p += 2*N) {
        V a = *(V *)(p+0*N);
        V b = *(V *)(p+1*N);
        if (mask(min(a, b) == 0)) {
            return p - s + ctz(zeros(a, b));
        }
    }
}

size_t __strlen_avx2(char *, char *);

#if __AVX2__
size_t __strlen_avx2(char *s, char *p)  // p aligned to N, and p-N >= s
{
    return length(s, p - (uintptr_t)p%(2*N));
}
#else
size_t strlen(char *s)
{
    char  *p = s - (uintptr_t)s%32;
    size_t m = !crosses(s)
        ? zeros(*(U *)(s+0), *(U *)(s+16))
        : zeros(*(V *)(p+0), *(V *)(p+16)) >> (uintptr_t)s%32;
    if (m) return ctz(m);
    p += 32;
    if (AVX2) {
        m = zeros(*(V *)(p+0), *(V *)(p+16));
        if (m) return p - s + ctz(m);
        return __strlen_avx2(s, p+32);
    }
    return length(s, p);
}
#endif
#endif


#if TEST || BENCH
void   *memset(void *, int, size_t);
int     memcmp(void *, void *, size_t);
void   *memcpy(void *restrict, void *restrict, size_t);
void   *memmove(void *, void *, size_t);
size_t  strlen(char *);
#define countof(a) (int)(sizeof(a) / sizeof(*(a)))
#endif

#if TEST
// $ sh libmemory.c
// $ cc -nostartfiles -fno-builtin -DTEST -g3 -O -o test libmemory.c libmemory.a
// $ gdb -ex r -ex q ./test
//
// To test without AVX2 where it's available: CC="cc -DAVX2=0" sh libmemory.c
// Buffers sit between inaccessible pages, so straying out of bounds traps.

#define assert(c) while (!(c)) __builtin_trap()

#if _WIN32
__attribute((dllimport, stdcall))
int VirtualProtect(void *, size_t, int, int *);
static void protect(void *page) { VirtualProtect(page, 4096, 1, &(int){0}); }
#else
int mprotect(void *, size_t, int);
static void protect(void *page) { mprotect(page, 4096, 0); }
#endif

#if __linux && __amd64
asm ("        .global _start\n"
     "_start: call mainCRTStartup\n"
     "        mov  %eax, %edi\n"
     "        mov  $60, %eax\n"
     "        syscall\n");
#elif __linux && __i386
asm ("        .global _start\n"
     "_start: call mainCRTStartup\n"
     "        mov  %eax, %ebx\n"
     "        mov  $1, %eax\n"
     "        int  $0x80\n");
#endif

enum { PAGE = 1<<12, CAP = 4*PAGE, PAD = 64, SMALL = 300 };

static __attribute((aligned(PAGE))) struct {
    char lo[PAGE];
    char buf[CAP];
    char hi[PAGE];
} mem[2];

static char tmp[CAP];

// Every small length, then lengths around larger powers of two.
static int nextlen(int len)
{
    static int lens[] = {
        383, 384, 385, 511, 512, 513, 640, 767, 1000, 1023, 1024, 1025,
        1500, 2047, 2048, 2049, 4095, 4096, 4097, 8191, 8192, 8193, 10000,
    };
    if (len < SMALL) return len + 1;
    for (int i = 0; i < countof(lens); i++) {
        if (lens[i] > len) return lens[i];
    }
    return -1;
}

static char randbyte(void)
{
    static unsigned rng = 1;
    rng = rng*0x915f77f5 + 1;
    return (char)(rng >> 24);
}

static void randomize(char *p, int len)
{
    for (int i = 0; i < len; i++) p[i] = randbyte();
}

static int same(char *a, char *b, int len)
{
    int r = 1;
    for (int i = 0; i < len; i++) r &= a[i] == b[i];
    return r;
}

static int filled(char *p, char c, int len)
{
    int r = 1;
    for (int i = 0; i < len; i++) r &= p[i] == c;
    return r;
}

static void setcase(char *dst, int c, int len)
{
    char *beg = mem[0].buf;
    char *end = mem[0].buf + CAP;
    int   lo  = dst-beg     < PAD ? (int)(dst-beg)     : PAD;
    int   hi  = end-dst-len < PAD ? (int)(end-dst-len) : PAD;
    char  bg  = (char)~c;
    for (int i = -lo; i < len+hi; i++) dst[i] = bg;
    assert(memset(dst, c, len) == dst);
    assert(filled(dst-lo, bg, lo));
    assert(filled(dst, (char)c, len));
    assert(filled(dst+len, bg, hi));
}

static void testset(void)
{
    static int values[] = {0, 0x80, -1, 'x', 0x12345601};
    for (int len = 0; len >= 0; len = nextlen(len)) {
        for (int i = 0; i < countof(values); i++) {
            for (int a = 0; a < 64; a++) {
                setcase(mem[0].buf+a, values[i], len);
            }
            setcase(mem[0].buf+CAP-len, values[i], len);
        }
    }
    assert(memset(0, 1, 0) == 0);
}

typedef void *Copy(void *, void *, size_t);

static void copycase(Copy *copy, char *dst, char *src, int len)
{
    char *beg = mem[0].buf;
    char *end = mem[0].buf + CAP;
    int   lo  = dst-beg     < PAD ? (int)(dst-beg)     : PAD;
    int   hi  = end-dst-len < PAD ? (int)(end-dst-len) : PAD;
    for (int i = -lo; i < len+hi; i++) dst[i] = 0x5a;
    assert(copy(dst, src, len) == dst);
    assert(filled(dst-lo, 0x5a, lo));
    assert(same(dst, src, len));
    assert(filled(dst+len, 0x5a, hi));
}

static void testcopy(Copy *copy)
{
    char *d = mem[0].buf;
    char *s = mem[1].buf;
    randomize(s, CAP);
    for (int len = 0; len >= 0; len = nextlen(len)) {
        for (int i = 0; i < 32; i++) {
            for (int j = 0; j < 32; j++) {
                copycase(copy, d+i, s+j, len);
            }
        }
        copycase(copy, d,         s+CAP-len, len);
        copycase(copy, d+CAP-len, s,         len);
        copycase(copy, d+CAP-len, s+CAP-len, len);
    }
    assert(copy(0, 0, 0) == 0);
}

// Copy within a buffer, moving by delta.
static void movecase(char *src, int delta, int len)
{
    char *dst = src + delta;
    char *beg = (delta<0 ? dst : src) - PAD;
    char *end = (delta<0 ? src : dst) + len + PAD;
    beg = beg<mem[0].buf     ? mem[0].buf     : beg;
    end = end>mem[0].buf+CAP ? mem[0].buf+CAP : end;
    int total = (int)(end - beg);
    int s     = (int)(src - beg);
    int d     = (int)(dst - beg);
    randomize(beg, total);
    for (int i = 0; i < total; i++) tmp[i] = beg[i];
    assert(memmove(dst, src, len) == dst);
    assert(same(beg, tmp, d));
    assert(same(beg+d, tmp+s, len));
    assert(same(beg+d+len, tmp+d+len, total-d-len));
}

static void testmove(void)
{
    static int aligns[] = {0, 1, 8, 15, 31};
    char *mid = mem[0].buf + CAP/2;
    for (int len = 0; len >= 0 && len < CAP/2; len = nextlen(len)) {
        for (int i = 0; i < countof(aligns); i++) {
            char *src = mid - len/2/32*32 + aligns[i];
            for (int delta = -len; delta <= len; delta++) {
                int mag = delta<0 ? -delta : delta;
                if (len>128 && mag>40 && mag<len-3 && mag%64>1) continue;
                if (src+delta<mem[0].buf || src+delta+len>mem[0].buf+CAP) {
                    continue;
                }
                movecase(src, delta, len);
            }
        }
        for (int delta = 0; delta <= 40; delta++) {
            movecase(mem[0].buf, +delta, len);
            movecase(mem[0].buf+delta, -delta, len);
            movecase(mem[0].buf+CAP-len, -delta, len);
            movecase(mem[0].buf+CAP-len-delta, +delta, len);
        }
    }
}

static int sign(int x)
{
    return (x>0) - (x<0);
}

// Try a difference at every position, with misleading bytes following.
static void cmpcase(char *a, char *b, int alen, int blen, int len)
{
    static char pairs[][2] = {{0, 1}, {0x7f, (char)0x80}, {1, (char)0xff}};
    for (int i = 0; i < len; i++) a[i] = b[i] = randbyte();
    if (len<alen && len<blen) {
        a[len] = 1;  // must not affect the result
        b[len] = 2;
    }
    assert(memcmp(a, b, len) == 0);
    for (int i = 0; i < len; i += len>SMALL ? 1+i%13 : 1) {
        char *p  = pairs[i%countof(pairs)];
        char  ai = a[i];
        char  bi = b[i];
        char  az = a[len-1];
        char  bz = b[len-1];
        a[len-1] = 5;
        b[len-1] = 4;
        a[i] = p[0];
        b[i] = p[1];
        assert(sign(memcmp(a, b, len)) == -1);
        a[len-1] = 4;
        b[len-1] = 5;
        a[i] = p[1];
        b[i] = p[0];
        assert(sign(memcmp(a, b, len)) == +1);
        a[len-1] = az;
        b[len-1] = bz;
        a[i] = ai;
        b[i] = bi;
    }
    assert(memcmp(a, b, len) == 0);
}

static void testcmp(void)
{
    static int aligns[] = {0, 1, 15, 16, 31};
    char *a = mem[0].buf;
    char *b = mem[1].buf;
    for (int len = 0; len >= 0; len = nextlen(len)) {
        for (int i = 0; i < countof(aligns); i++) {
            for (int j = 0; j < countof(aligns); j++) {
                cmpcase(a+aligns[i], b+aligns[j], CAP/2, CAP/2, len);
            }
        }
        cmpcase(a+CAP-len, b, len, CAP, len);
        cmpcase(a, b+CAP-len, CAP, len, len);
        cmpcase(a+CAP-len, b+CAP-len, len, len, len);
    }
    for (int len = 0; len < 40; len++) {  // across page boundaries
        for (int i = 0; i < 40; i++) {
            for (int j = 0; j < 40; j++) {
                cmpcase(a+PAGE-i, b+PAGE-j, CAP/2, CAP/2, len);
            }
        }
    }
    assert(memcmp(0, 0, 0) == 0);
}

static void lencase(char *s, int len)
{
    static char chars[] = {1, 0x7f, (char)0x80, (char)0xff};
    char *beg = mem[0].buf;
    char *end = mem[0].buf + CAP;
    for (char *p = s; p>beg && p>s-PAD;) *--p = 0;
    for (int i = 0; i < len; i++) s[i] = chars[randbyte()&3];
    s[len] = 0;
    for (char *p = s+len+1; p<end && p<s+len+PAD; p++) *p = randbyte();
    assert(strlen(s) == (size_t)len);
}

static void teststrlen(void)
{
    for (int len = 0; len >= 0; len = nextlen(len)) {
        for (int i = 0; i < 128; i++) {
            lencase(mem[0].buf+i, len);
            lencase(mem[0].buf+CAP-len-1-i, len);
        }
    }
}

int mainCRTStartup(void)
{
    for (int i = 0; i < countof(mem); i++) {
        protect(mem[i].lo);
        protect(mem[i].hi);
    }
    testset();
    testcopy((Copy *)memcpy);
    testcopy(memmove);
    testmove();
    testcmp();
    teststrlen();
    return 0;
}

#elif BENCH
// $ sh libmemory.c
// $ cc -fno-builtin -DBENCH -O2 -o bench libmemory.c libmemory.a
//
// Prints TSC ticks per call, the best of many tries, at random alignments.
// Leave out libmemory.a to measure the C library instead.

#include <stdio.h>

enum { CALLS = 1<<14, CAP = 1<<21 };

static struct { int len, d, s; } calls[CALLS];
static char dst[CAP];
static char src[CAP];

static long long rdtsc(void)
{
    size_t hi, lo;
    asm volatile ("lfence; rdtsc; lfence" : "=d"(hi), "=a"(lo) :: "memory");
    return (long long)hi<<32 | lo;
}

static void run(int op, int ncalls)
{
    for (int i = 0; i < ncalls; i++) {
        size_t len = calls[i].len;
        char  *d   = dst + calls[i].d;
        char  *s   = src + calls[i].s;
        switch (op) {
        case 0: memset(d, 'x', len);       break;
        case 1: memcpy(d, s, len);         break;
        case 2: memmove(d+8, d, len);      break;
        case 3: memcmp(d, s, len);         break;
        case 4: strlen(src+CAP-1-len);     break;
        }
    }
}

int main(void)
{
    static struct { int lo, hi; } rows[] = {
        {0, 16}, {0, 64}, {0, 256}, {0, 1024},
        {1<<12, 1<<12}, {1<<14, 1<<14}, {1<<17, 1<<17}, {1<<20, 1<<20},
    };
    for (int i = 0; i < CAP; i++) dst[i] = src[i] = 'x';
    src[CAP-1] = 0;

    printf("%-16s%10s%10s%10s%10s%10s\n",
           "length", "memset", "memcpy", "memmove", "memcmp", "strlen");
    for (int r = 0; r < countof(rows); r++) {
        int lo     = rows[r].lo;
        int hi     = rows[r].hi;
        int ncalls = CALLS / (1 + hi/256);
        unsigned long long rng = 1;
        for (int i = 0; i < ncalls; i++) {
            rng = rng*0x3243f6a8885a308d + 1;
            calls[i].len = lo + (int)((rng>>48) % (hi-lo+1));
            calls[i].d   = rng>>36 & 4095;
            calls[i].s   = rng>>24 & 4095;
        }

        printf("%7d..%-7d", lo, hi);
        for (int op = 0; op < 5; op++) {
            long long best = -1ull >> 1;
            for (int n = 0; n < 1<<8; n++) {
                long long total = -rdtsc();
                run(op, ncalls);
                total += rdtsc();
                best = total<best ? total : best;
            }
            printf("%10.1f", (double)best/ncalls);
        }
        puts("");
    }
}
#endif

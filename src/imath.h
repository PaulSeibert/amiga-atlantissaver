/* imath.h - exact integer helpers that keep libgcc's 32-bit multiply / divide and 64-bit multiply
 * calls (__mulsi3, __udivsi3, __umodsi3, __muldi3: 400 to 1500 cycles each on a 68000) out of the
 * per-tick and per-frame code. Every helper gives the same bits as the plain C expression it replaces,
 * on the host and on the 68000 (the only 16 x 16 products are what `mulu.w` / `muls.w` do); the host
 * tests and the vamos REPORT test (seeded simulation states, projections, frame checksums) prove it. */
#ifndef IMATH_H
#define IMATH_H
#include "atl_types.h"

/* the 16 x 16 -> 32 unsigned product: one mulu.w (gcc calls __mulsi3 for the C expression) */
static inline ULONG mulu16(UWORD a, UWORD b)
{
#ifdef __m68k__
    ULONG r = a;
    __asm__("mulu.w %1,%0" : "+d"(r) : "dmi"(b));
    return r;
#else
    return (ULONG)a * (ULONG)b;
#endif
}

/* (a * b) mod 2^32 for an unsigned 16-bit b: two mulu.w */
static inline ULONG umul32_16(ULONG a, UWORD b)
{
    return mulu16((UWORD)a, b) + (mulu16((UWORD)(a >> 16), b) << 16);
}

/* (a * b) mod 2^32 for a signed 16-bit b: the unsigned product, less a << 16 when b < 0 */
static inline LONG smul32_16(LONG a, short b)
{
    ULONG p = umul32_16((ULONG)a, (UWORD)b);
    if (b < 0)
        p -= (ULONG)a << 16;
    return (LONG)p;
}

/* (a * c) mod 2^32: three mulu.w (the LCG step) */
static inline ULONG umul32lo(ULONG a, ULONG c)
{
    return mulu16((UWORD)a, (UWORD)c) +
           ((mulu16((UWORD)(a >> 16), (UWORD)c) + mulu16((UWORD)a, (UWORD)(c >> 16))) << 16);
}

/* ((long long)a * b + rnd) >> sh for 0 < sh <= 32 (arithmetic shift; the caller knows the result fits
   32 bits): four mulu.w, a 64-bit sum in two longs, the sign corrections of a signed product */
static inline LONG smul64_sh(LONG a, LONG b, int sh, ULONG rnd)
{
    ULONG al = (UWORD)a, ah = (UWORD)((ULONG)a >> 16), bl = (UWORD)b, bh = (UWORD)((ULONG)b >> 16);
    ULONG lo = mulu16((UWORD)al, (UWORD)bl), mid1 = mulu16((UWORD)al, (UWORD)bh), t;
    ULONG mid2 = mulu16((UWORD)ah, (UWORD)bl), hi = mulu16((UWORD)ah, (UWORD)bh);
    t = lo + (mid1 << 16); hi += (mid1 >> 16) + (t < lo); lo = t;
    t = lo + (mid2 << 16); hi += (mid2 >> 16) + (t < lo); lo = t;
    if (a < 0) hi -= (ULONG)b;                              /* unsigned -> signed product */
    if (b < 0) hi -= (ULONG)a;
    t = lo + rnd; hi += (t < lo); lo = t;
    return sh == 32 ? (LONG)hi : (LONG)((hi << (32 - sh)) | (lo >> sh));
}

/* n / d and n % d when the quotient is known to be below 2^bits (shift and subtract, no divide) */
static inline ULONG udiv_small(ULONG n, ULONG d, int bits, ULONG *rem)
{
    ULONG q = 0;
    int i;
    for (i = bits - 1; i >= 0; i--) {
        ULONG ds = d << i;
        if ((ds >> i) == d && n >= ds) {
            n -= ds;
            q |= 1UL << i;
        }
    }
    *rem = n;
    return q;
}

/* x % n for x < 2^23 and 128 <= n < 65536 (the random draws): one divu.w on the 68000 */
static inline ULONG umod_draw(ULONG x, UWORD n)
{
#ifdef __m68k__
    __asm__("divu %1,%0\n\tclr.w %0\n\tswap %0" : "+d"(x) : "dmi"(n));
    return x;
#else
    return x % n;
#endif
}

/* n / d for n >= 0, d > 0 (C truncation): one divs.w when the quotient fits 15 bits, else the C divide */
static inline LONG udiv_q15(LONG n, short d)
{
#ifdef __m68k__
    if (n < ((LONG)d << 15)) {
        LONG r = n;
        __asm__("divu %1,%0" : "+d"(r) : "dmi"(d));
        return (LONG)(UWORD)r;
    }
#endif
    return n / d;
}

#endif

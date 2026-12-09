/* fixmath.h - angles and trigonometry in integers (no FPU, no libm).
 *
 * Angle format "A": a LONG with 2^26 units per turn = 1/1024 of a turn times 65536 (so
 * sintab's index is a >> 16).  0.4 degrees = 74565, 180 degrees = 2^25.  Additions wrap modulo
 * 2^32 (64 turns), which the sine and cosine do not mind. */
#ifndef FIXMATH_H
#define FIXMATH_H
#include "atl_types.h"

#define A_TURN 67108864L           /* 2^26 */
#define A_180  33554432L
#define A_90   16777216L
#define A_45    8388608L

extern const short sintab[1024];   /* build/sintab.c (tools/mksin.py): sin * 16384 */
extern const long atantab[257];    /* build/atantab.c (tools/mkatan.py) */
extern const unsigned short hyptab[257];
extern const long sin30q[257];     /* sin of the first quarter turn, 2.30 */

short sin_a(LONG a);               /* 2.14, linear interpolation between table entries (matrices) */
/* sin_a's body, inline (the per-frame swim offsets call it 8 times per creature); same bits */
static inline short sin_a_inl(LONG a)
{
    ULONG u = (ULONG)a;
    int i = (int)((u >> 16) & 1023);
    short s0 = sintab[i], s1 = sintab[(i + 1) & 1023];
    LONG d = (LONG)(u & 0xFFFF), p;
    short m = (short)(s1 - s0);
    /* smul32_16(d, m) >> 16 (imath.h), written out so that fixmath.h needs no imath.h */
#ifdef __m68k__
    {
        ULONG lo = (UWORD)d, hi = (UWORD)((ULONG)d >> 16);
        __asm__("mulu.w %1,%0" : "+d"(lo) : "dmi"((UWORD)m));
        __asm__("mulu.w %1,%0" : "+d"(hi) : "dmi"((UWORD)m));
        p = (LONG)(lo + (hi << 16));
        if (m < 0) p -= d << 16;
    }
#else
    p = (LONG)((ULONG)d * (ULONG)(UWORD)m);
    if (m < 0) p -= d << 16;
#endif
    return (short)(s0 + (p >> 16));
}
short cos_a(LONG a);
LONG sin30(LONG a);                /* 2.30 (error 5e-6): the simulation's heading components */
LONG cos30(LONG a);
LONG atan2_a(LONG y, LONG x);      /* result in (-A_180, A_180]; atan2(0, 0) = 0; error 0.0005 degree */
LONG hyp_l(LONG x, LONG y);        /* sqrt(x*x + y*y), relative error 2e-5 */
LONG a_wrap(LONG a);               /* normalise to [-A_180, A_180) */

#endif

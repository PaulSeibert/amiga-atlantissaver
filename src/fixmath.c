/* fixmath.c - see fixmath.h. Everything is 32-bit integer work (one 32/32 division per atan2). */
#include "fixmath.h"

short sin_a(LONG a)
{
    ULONG u = (ULONG)a;
    int i = (int)((u >> 16) & 1023);
    short s0 = sintab[i], s1 = sintab[(i + 1) & 1023];
    return (short)(s0 + (((LONG)(s1 - s0) * (LONG)(u & 0xFFFF)) >> 16));
}

short cos_a(LONG a)
{
    return sin_a((LONG)((ULONG)a + (ULONG)A_90));
}

LONG a_wrap(LONG a)
{
    return (LONG)((((ULONG)a + (ULONG)A_180) & (ULONG)(A_TURN - 1)) - (ULONG)A_180);
}

/* atan(lo / hi) for 0 <= lo <= hi, hi 16 bits: ratio to 15 bits (rounded), table interpolation */
static LONG atan_ratio(ULONG lo, ULONG hi)
{
    ULONG r = ((lo << 15) + (hi >> 1)) / hi;               /* 0..32768 */
    int idx = (int)(r >> 7);
    LONG f = (LONG)(r & 127), t0 = atantab[idx];
    if (idx >= 256)
        return atantab[256];                               /* lo == hi: 45 degrees */
    return t0 + (((atantab[idx + 1] - t0) * f) >> 7);
}

LONG atan2_a(LONG y, LONG x)
{
    ULONG ax = (ULONG)(x < 0 ? -x : x), ay = (ULONG)(y < 0 ? -y : y), hi, lo;
    LONG a;
    if (!ax && !ay)
        return 0;
    hi = ax > ay ? ax : ay;
    lo = ax > ay ? ay : ax;
    while (hi >= 65536UL) { hi = (hi + 1) >> 1; lo = (lo + 1) >> 1; }   /* hi in 16 bits, rounded */
    while (hi < 32768UL) { hi <<= 1; lo <<= 1; }                         /* ... and at least 15 */
    a = atan_ratio(lo, hi);
    if (ay > ax)
        a = A_90 - a;
    if (x < 0)
        a = A_180 - a;
    if (y < 0)
        a = -a;
    return a;
}

LONG hyp_l(LONG x, LONG y)
{
    ULONG ax = (ULONG)(x < 0 ? -x : x), ay = (ULONG)(y < 0 ? -y : y), m, v, r, b;
    int s = 0;
    m = ax > ay ? ax : ay;
    while ((m >> s) > 46000UL)
        s++;
    if (s) {                                               /* round to the 16-bit working range */
        ax = (ax + (1UL << (s - 1))) >> s;
        ay = (ay + (1UL << (s - 1))) >> s;
    }
    v = ax * ax + ay * ay;                                 /* < 2^32 */
    r = 0;
    for (b = 1UL << 30; b; b >>= 2) {                      /* bitwise square root */
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
    }
    return (LONG)(r << s);
}

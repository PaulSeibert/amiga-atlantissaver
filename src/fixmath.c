/* fixmath.c - see fixmath.h. Everything is 32-bit integer work (two 32/32 divisions per atan2 or hypot,
 * for a 16-bit ratio: a single division would limit the ratio to 15 bits and the angle to 0.002 degree,
 * which flips the 10 and 45 degree decisions of SharkPilot often enough to desynchronise the sim from
 * tools/ref_model.py). */
#include "fixmath.h"
#include "imath.h"

short sin_a(LONG a)
{
    ULONG u = (ULONG)a;
    int i = (int)((u >> 16) & 1023);
    short s0 = sintab[i], s1 = sintab[(i + 1) & 1023];
    return (short)(s0 + (smul32_16((LONG)(u & 0xFFFF), (short)(s1 - s0)) >> 16));
}

short cos_a(LONG a)
{
    return sin_a((LONG)((ULONG)a + (ULONG)A_90));
}

LONG sin30(LONG a)
{
    ULONG u = (ULONG)a, idx = (u >> 16) & 1023, q = idx >> 8, p = ((idx & 255) << 16) | (u & 0xFFFF);
    LONG t0, v;
    int i;
    if (q & 1)
        p = (256UL << 16) - p;                             /* the second and fourth quarters mirror */
    i = (int)(p >> 16);
    t0 = sin30q[i];
    v = i >= 256 ? t0 : t0 + (smul32_16((sin30q[i + 1] - t0) >> 4, (short)((p & 0xFFFF) >> 4)) >> 8);
    return (q & 2) ? -v : v;
}

LONG cos30(LONG a)
{
    return sin30((LONG)((ULONG)a + (ULONG)A_90));
}

LONG a_wrap(LONG a)
{
    return (LONG)((((ULONG)a + (ULONG)A_180) & (ULONG)(A_TURN - 1)) - (ULONG)A_180);
}

/* hi = max(|x|, |y|) scaled into [2^23, 2^24), lo the other one with the same scale; returns the
   shift (positive: right) and r = lo / hi with 16 fractional bits (0..65536) */
static int ratio16(ULONG ax, ULONG ay, ULONG *hip, ULONG *rp)
{
    ULONG hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax, q1, rem, q2;
    int sh = 0;
    while (hi >= (1UL << 24)) { hi >>= 1; lo >>= 1; sh++; }
    while (hi < (1UL << 23)) { hi <<= 1; lo <<= 1; sh--; }
    q1 = udiv_small(lo << 8, hi, 9, &rem);                 /* 0..256 */
    rem <<= 8;
    q2 = udiv_small(rem, hi, 8, &rem);
    if (rem * 2 >= hi)                                     /* round to nearest; 256 carries into q1 */
        q2++;
    *rp = (q1 << 8) + q2;
    *hip = hi;
    return sh;
}

LONG atan2_a(LONG y, LONG x)
{
    ULONG ax = (ULONG)(x < 0 ? -x : x), ay = (ULONG)(y < 0 ? -y : y), hi, r;
    LONG a, t0, f;
    int idx;
    if (!ax && !ay)
        return 0;
    ratio16(ax, ay, &hi, &r);
    idx = (int)(r >> 8);
    f = (LONG)(r & 255);
    t0 = atantab[idx];
    a = idx >= 256 ? t0 : t0 + (smul32_16(atantab[idx + 1] - t0, (short)f) >> 8);   /* atan(lo / hi) */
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
    ULONG ax = (ULONG)(x < 0 ? -x : x), ay = (ULONG)(y < 0 ? -y : y), hi, r, e, v;
    int sh, idx;
    if (!ax && !ay)
        return 0;
    sh = ratio16(ax, ay, &hi, &r);
    idx = (int)(r >> 8);
    e = hyptab[idx];
    if (idx < 256)
        e += umul32_16((ULONG)hyptab[idx + 1] - e, (UWORD)(r & 255)) >> 8;   /* (sqrt(1 + r^2) - 1) * 65536 */
    v = hi + (umul32_16(hi >> 7, (UWORD)e) >> 9);         /* hi * sqrt(1 + r^2) */
    return (LONG)(sh >= 0 ? (v << sh) : (v + (1UL << (-sh - 1))) >> -sh);
}

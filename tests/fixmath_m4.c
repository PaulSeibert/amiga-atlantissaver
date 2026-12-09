/* fixmath_m4.c - the M4 atan2_a and hyp_l (src/fixmath.c at e1d2dcc), frozen as the bit-exactness oracle of the
 * M5 speed-up (tests/test_fixmath.c includes it): the simulation must keep its bits (D2, REPORT). */
#include "fixmath.h"
#include "imath.h"

static ULONG m4_udiv_small(ULONG n, ULONG d, int bits, ULONG *rem)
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

static int m4_ratio16(ULONG ax, ULONG ay, ULONG *hip, ULONG *rp)
{
    ULONG hi = ax > ay ? ax : ay, lo = ax > ay ? ay : ax, q1, rem, q2;
    int sh = 0;
    while (hi >= (1UL << 24)) { hi >>= 1; lo >>= 1; sh++; }
    while (hi < (1UL << 23)) { hi <<= 1; lo <<= 1; sh--; }
    q1 = m4_udiv_small(lo << 8, hi, 9, &rem);
    rem <<= 8;
    q2 = m4_udiv_small(rem, hi, 8, &rem);
    if (rem * 2 >= hi)
        q2++;
    *rp = (q1 << 8) + q2;
    *hip = hi;
    return sh;
}

LONG atan2_m4(LONG y, LONG x)
{
    ULONG ax = (ULONG)(x < 0 ? -x : x), ay = (ULONG)(y < 0 ? -y : y), hi, r;
    LONG a, t0, f;
    int idx;
    if (!ax && !ay)
        return 0;
    m4_ratio16(ax, ay, &hi, &r);
    idx = (int)(r >> 8);
    f = (LONG)(r & 255);
    t0 = atantab[idx];
    a = idx >= 256 ? t0 : t0 + (smul32_16(atantab[idx + 1] - t0, (short)f) >> 8);
    if (ay > ax)
        a = A_90 - a;
    if (x < 0)
        a = A_180 - a;
    if (y < 0)
        a = -a;
    return a;
}

LONG hyp_m4(LONG x, LONG y)
{
    ULONG ax = (ULONG)(x < 0 ? -x : x), ay = (ULONG)(y < 0 ? -y : y), hi, r, e, v;
    int sh, idx;
    if (!ax && !ay)
        return 0;
    sh = m4_ratio16(ax, ay, &hi, &r);
    idx = (int)(r >> 8);
    e = hyptab[idx];
    if (idx < 256)
        e += umul32_16((ULONG)hyptab[idx + 1] - e, (UWORD)(r & 255)) >> 8;
    v = hi + (umul32_16(hi >> 7, (UWORD)e) >> 9);
    return (LONG)(sh >= 0 ? (v << sh) : (v + (1UL << (-sh - 1))) >> -sh);
}

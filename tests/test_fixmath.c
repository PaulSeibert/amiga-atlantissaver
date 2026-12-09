/* Host test: src/fixmath.c against libm. gcc -I src tests/test_fixmath.c src/fixmath.c build/sintab.c
 * build/atantab.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "fixmath.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; if (bad < 20) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

int main(void)
{
    long i;
    unsigned s = 12345;
    double worst_sin = 0, worst_atan = 0, worst_hyp = 0, worst_s30 = 0;
    for (i = 0; i < 200000; i++) {
        long a;
        double ang, e;
        s = s * 1103515245u + 12345u;
        a = (long)(int)s;                                   /* any LONG: the angle wraps */
        ang = (double)(unsigned)(a & (A_TURN - 1)) / (double)A_TURN * 2 * M_PI;
        e = fabs(sin_a((LONG)a) - sin(ang) * 16384.0);
        if (e > worst_sin) worst_sin = e;
        CHECK(e < 2.5, "sin_a(%ld) off by %.2f", a, e);
        e = fabs(cos_a((LONG)a) - cos(ang) * 16384.0);
        CHECK(e < 2.5, "cos_a(%ld) off by %.2f", a, e);
    }
    for (i = 0; i < 200000; i++) {
        long a;
        double ang, e;
        s = s * 1103515245u + 12345u;
        a = (long)(int)s;
        ang = (double)(unsigned)(a & (A_TURN - 1)) / (double)A_TURN * 2 * M_PI;
        e = fabs(sin30((LONG)a) / 1073741824.0 - sin(ang));
        if (e > worst_s30) worst_s30 = e;
        CHECK(e < 6e-6, "sin30(%ld) off by %.2e", a, e);
        e = fabs(cos30((LONG)a) / 1073741824.0 - cos(ang));
        CHECK(e < 6e-6, "cos30(%ld) off by %.2e", a, e);
    }
    CHECK(sin30(0) == 0 && sin30(A_90) == 1073741824L && sin30(-A_90) == -1073741824L && cos30(A_180) == -1073741824L,
          "sin30 exact points");
    for (i = 0; i < 200000; i++) {
        long x, y;
        double ref, e, h, hr;
        long got;
        s = s * 1103515245u + 12345u; x = (long)((int)s >> (4 + (s & 7))) ;
        s = s * 1103515245u + 12345u; y = (long)((int)s >> (4 + ((s >> 8) & 7)));
        if (x == 0 && y == 0) continue;
        got = atan2_a((LONG)y, (LONG)x);
        ref = atan2((double)y, (double)x) / (2 * M_PI) * (double)A_TURN;
        e = fabs((double)got - ref);
        if (e > A_TURN / 2) e = A_TURN - e;                 /* +-180 degrees wrap */
        if (e > worst_atan) worst_atan = e;
        CHECK(e < 100, "atan2_a(%ld, %ld) = %ld, want %.0f", y, x, got, ref);
        h = (double)hyp_l((LONG)x, (LONG)y);
        hr = sqrt((double)x * x + (double)y * y);
        e = fabs(h - hr) / hr;
        if (e > worst_hyp && hr > 64) worst_hyp = e;
        CHECK(fabs(h - hr) <= 1.0 + hr * 2.5e-5, "hyp_l(%ld, %ld) = %.0f want %.1f", x, y, h, hr);
    }
    CHECK(atan2_a(0, 0) == 0, "atan2(0,0)");
    CHECK(atan2_a(0, 5) == 0, "atan2(0,5)");
    CHECK(atan2_a(5, 0) == A_90, "atan2(5,0) = %ld", (long)atan2_a(5, 0));
    CHECK(atan2_a(0, -5) == A_180, "atan2(0,-5)");
    CHECK(atan2_a(-5, 0) == -A_90, "atan2(-5,0)");
    CHECK(atan2_a(7, 7) > A_45 - 5 && atan2_a(7, 7) < A_45 + 5, "atan2(7,7)");
    CHECK(a_wrap(A_180) == -A_180 && a_wrap(-A_180) == -A_180 && a_wrap(3 * A_90) == -A_90, "a_wrap");
    CHECK(sin_a(0) == 0 && sin_a(A_90) == 16384 && cos_a(0) == 16384, "sin/cos exact points");
    printf("fixmath: sin worst %.2f (2.14 units), sin30 worst %.2e, atan2 worst %.0f units (%.5f deg), hyp worst %.2e\n",
           worst_sin, worst_s30, worst_atan, worst_atan * 360.0 / A_TURN, worst_hyp);
    printf(bad ? "fixmath test FAIL (%d)\n" : "fixmath test PASS\n", bad);
    return bad != 0;
}

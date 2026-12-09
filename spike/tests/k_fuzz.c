/* k_fuzz.c - M2 kernels against their references, on a 68000 under vamos (run_kfuzz.sh).
 *   1. k_xform   vs k_xform_ref: random matrices, vertices, translations, focal lengths and
 *                screen centres, typical ranges and the extremes (full 16-bit vertices, any
 *                32-bit translation, focal 1 .. 32767, Z behind the camera, Z past the table),
 *                with and without the reciprocal table;
 *   2. k_deform  vs k_deform_ref: random group tables, rest poses, phases, amplitudes;
 *   3. k_blit_tri vs blit_quad (Rubik's filler, top vertex repeated): both run on the software
 *                blitter (ksim.c) from scrambled registers, frames of 1..30 triangles drawn on
 *                top of each other; planes, scratch plane and return codes must be identical.
 * Usage: k_fuzz [XFORM_CASES [DEFORM_CASES [TRIANGLES]]]. Exit 0 = PASS, 10 = FAIL.
 * Built with -DKSTUB (stubs instead of the kernels) it must FAIL: the red run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/blitcfg.h"
#include "../src/fillref.h"
#include "../../src/asm/kernels.h"
#include "ksim.h"

extern const short sintab[1024];
extern short kx_rfocal;

static ULONG rs = 0x9E3779B9UL;
static ULONG rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static long rr(long a, long b) { return a + (long)(rnd() % (ULONG)(b - a + 1)); }

static short pick16(void)                    /* any 16-bit value, extremes often */
{
    static const short ex[8] = {-32768, 32767, 0, -1, 1, -16384, 16384, 255};
    ULONG k = rnd() & 7;
    if (k < 2) return ex[rnd() & 7];
    if (k < 5) return (short)rr(-3000, 3000);
    return (short)rnd();
}

/* ------------------------------------------------------------------ 1. k_xform */
static void rot(short m[9], int ax, int ang)
{
    short c = sintab[(ang + 256) & 1023], s = sintab[ang & 1023];
    int a = (ax + 1) % 3, b = (ax + 2) % 3, i;
    for (i = 0; i < 9; i++) m[i] = 0;
    m[ax * 4] = 16384;
    m[a * 3 + a] = c; m[a * 3 + b] = (short)-s;
    m[b * 3 + a] = s; m[b * 3 + b] = c;
}
static void mul3(short o[9], const short a[9], const short b[9])
{
    short t[9];
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            t[i * 3 + j] = (short)(((long)a[i * 3] * b[j] + (long)a[i * 3 + 1] * b[3 + j] + (long)a[i * 3 + 2] * b[6 + j]) >> 14);
    memcpy(o, t, sizeof t);
}

static int test_xform(long ncases)
{
    static short in[64 * 3], o1[64 * 3], o2[64 * 3];
    static const short focals[6] = {256, 200, 1, 2, 32767, 1024};
    long c, nv = 0, bad = 0, ntab = 0, shown = 0;
    short tf = 0;
    for (c = 0; c < ncases; c++) {
        short m[9], focal, cx, cy;
        long tx, ty, tz;
        int n = (int)rr(1, 64), i, k = (int)(rnd() & 3), vmode = (int)(rnd() & 3);
        if ((c % 2000) == 0) {                 /* a new table now and then */
            tf = (c / 2000) < 6 ? focals[c / 2000] : (short)rr(1, 4000);
            k_recip_init(tf);
        }
        if ((c % 2000) == 1000 && (rnd() & 1)) k_recip_off();
        if (k == 0) {
            short r1[9], r2[9], r3[9];
            rot(r1, 0, (int)rnd()); rot(r2, 1, (int)rnd()); rot(r3, 2, (int)rnd());
            mul3(m, r1, r2); mul3(m, m, r3);
        } else if (k == 1) for (i = 0; i < 9; i++) m[i] = (short)rr(-16384, 16384);
        else if (k == 2) for (i = 0; i < 9; i++) {
            static const short e[6] = {-16384, 16384, 0, 1, -1, 16383};
            m[i] = (rnd() & 1) ? e[rnd() % 6] : (short)rr(-16384, 16384);
        } else for (i = 0; i < 9; i++) m[i] = (short)rnd();       /* any 16 bits */
        for (i = 0; i < n * 3; i++) in[i] = vmode ? (short)rr(-3000, 3000) : pick16();
        switch (rnd() & 3) {
        case 0:  tx = rr(-200000, 200000); ty = rr(-200000, 200000); tz = rr(256L * 500, 256L * 9000); break;
        case 1:  tx = (long)rnd(); ty = (long)rnd(); tz = (long)rnd(); break;
        case 2:  tx = rr(-8388608L, 8388607L); ty = rr(-8388608L, 8388607L); tz = rr(-8388608L, 8388607L); break;
        default: tx = 0; ty = 0; tz = rr(-256L * 300, 256L * 300); break;
        }
        focal = (rnd() & 1) ? tf : (rnd() & 1) ? focals[rnd() % 6] : (short)rr(1, 32767);
        if (focal == tf && kx_rfocal == tf) ntab++;
        cx = (rnd() & 1) ? 160 : pick16();
        cy = (rnd() & 1) ? 100 : pick16();
        for (i = 0; i < n * 3; i++) { o1[i] = 0x5A5A; o2[i] = (short)0xA5A5; }
        k_xform_ref(in, n, m, tx, ty, tz, focal, cx, cy, o1);
        k_xform(in, n, m, tx, ty, tz, focal, cx, cy, o2);
        nv += n;
        if (memcmp(o1, o2, n * 6)) {
            bad++;
            for (i = 0; i < n && shown < 6; i++)
                if (memcmp(o1 + i * 3, o2 + i * 3, 6)) {
                    printf("  xform diff: v (%d,%d,%d) m %d %d %d / %d %d %d / %d %d %d t %ld %ld %ld f %d c %d %d: ref %d %d %d asm %d %d %d\n",
                           in[i * 3], in[i * 3 + 1], in[i * 3 + 2], m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8],
                           tx, ty, tz, focal, cx, cy, o1[i * 3], o1[i * 3 + 1], o1[i * 3 + 2], o2[i * 3], o2[i * 3 + 1], o2[i * 3 + 2]);
                    shown++;
                    break;
                }
        }
    }
    printf("k_xform: %ld calls, %ld vertices (%ld calls with the table's focal): %ld calls differ\n", ncases, nv, ntab, bad);
    return bad != 0;
}

/* ------------------------------------------------------------------ 2. k_deform */
static int test_deform(long ncases)
{
    static short rest[200 * 3], o1[200 * 3], o2[200 * 3], grp[2000];
    long c, bad = 0, nmem = 0;
    for (c = 0; c < ncases; c++) {
        int nv = (int)rr(1, 200), ng = (int)rr(0, 12), g, i, k = 1, phase, thrash;
        for (i = 0; i < nv * 3; i++) rest[i] = (rnd() & 3) ? (short)rr(-3000, 3000) : pick16();
        grp[0] = (short)ng;
        for (g = 0; g < ng; g++) {
            int cnt = (int)rr(0, (rnd() & 3) ? 40 : 150);
            grp[k++] = (rnd() & 3) ? (short)rr(-200, 200) : pick16();         /* amp */
            grp[k++] = (short)rr(-2000, 2000);                                 /* ph */
            grp[k++] = (short)cnt;
            for (i = 0; i < cnt; i++) grp[k++] = (short)(rr(0, nv - 1) * 6 + rr(0, 2) * 2);
            nmem += cnt;
        }
        phase = (rnd() & 1) ? (int)rr(0, 1023) : (int)rnd();
        thrash = (rnd() & 3) ? (int)rr(0, 300) : pick16();
        for (i = 0; i < nv * 3; i++) { o1[i] = 0x1234; o2[i] = 0x4321; }
        k_deform_ref(rest, nv, o1, grp, phase, thrash);
        k_deform(rest, nv, o2, grp, phase, thrash);
        if (memcmp(o1, o2, nv * 6)) {
            if (bad < 4) printf("  deform diff: case %ld nv %d ng %d phase %d thrash %d\n", c, nv, ng, phase, thrash);
            bad++;
        }
    }
    printf("k_deform: %ld calls, %ld group members: %ld calls differ\n", ncases, nmem, bad);
    return bad != 0;
}

/* ------------------------------------------------------------------ 3. k_blit_tri */
static void tri_quad(const short *x, const short *y, short *qx, short *qy)   /* atlcost.c's */
{
    int t = 0, i, k = 0;
    if (y[1] < y[t]) t = 1;
    if (y[2] < y[t]) t = 2;
    for (i = 0; i < 3; i++) {
        int j = t + i; if (j >= 3) j -= 3;
        qx[k] = x[j]; qy[k] = y[j]; k++;
        if (!i) { qx[k] = x[j]; qy[k] = y[j]; k++; }
    }
}

static void gen_tri(short v[3][2], int w, int h)
{
    int k = (int)(rnd() % 12), j;
    int s = k < 3 ? 120 : k < 6 ? 40 : k < 9 ? 12 : 4;
    int cx = (int)rr(0, w - 1), cy = (int)rr(1, h - 1);
    for (j = 0; j < 3; j++) {
        int a = cx + (int)rr(-s, s), b = cy + (int)rr(-s, s);
        v[j][0] = (short)(a < 0 ? 0 : a > w - 1 ? w - 1 : a);
        v[j][1] = (short)(b < 1 ? 1 : b > h - 1 ? h - 1 : b);
    }
    if (k == 9) v[rnd() % 3][1] = 0;                              /* row 0: declined */
    if (k == 10 && (rnd() & 1)) v[rnd() % 3][0] = (short)rr(-40, w + 40);   /* maybe outside */
    if (k == 11) { v[1][1] = v[0][1]; if (rnd() & 1) v[2][1] = v[0][1]; } /* flat top / one row */
}

static int test_blit(int w, int h, long ntri)
{
    int bpr = ((w + 15) >> 4) * 2, p, i;
    long size = (long)bpr * h, done = 0, frames = 0, bad = 0, declined = 0, retdiff = 0, scrbad = 0;
    UBYTE *pa[4], *pb[4], *scr, *pat, *dum;
    UWORD *rowt;
    static BlitCfg ca, cb;
    long e0 = ksim_errors, b0 = ksim_blits;
    scr = calloc(1, size + bpr); pat = malloc(size + bpr); dum = calloc(1, 4); rowt = malloc((h + 1) * 2);
    if (!scr || !pat || !dum || !rowt) { printf("out of memory\n"); return 1; }
    ksim_reset_ranges();
    for (p = 0; p < 4; p++) {
        pa[p] = malloc(size); pb[p] = malloc(size);
        if (!pa[p] || !pb[p]) { printf("out of memory\n"); return 1; }
        for (i = 0; i < size; i++) pa[p][i] = (UBYTE)rnd();
        memcpy(pb[p], pa[p], size);
        ksim_range(pa[p], size); ksim_range(pb[p], size);
    }
    ksim_range(scr, size + bpr); ksim_range(pat, size + bpr); ksim_range(dum, 4);
    for (i = 0; i <= h; i++) {
        int x;
        rowt[i] = (UWORD)(i * bpr);
        for (x = 0; x < bpr / 2; x++) ((UWORD *)(pat + (long)i * bpr))[x] = (i & 1) ? 0x5555 : 0xAAAA;
    }
    memset(&ca, 0, sizeof ca);
    for (p = 0; p < 4; p++) ca.planes[p] = pa[p];
    ca.scratch = scr; ca.pattern = pat; ca.dummy = dum; ca.custom = (UBYTE *)ksim_regs; ca.rowtab = rowt;
    ca.bpr = bpr; ca.w = w; ca.h = h; ca.depth = 4;
    cb = ca;
    for (p = 0; p < 4; p++) cb.planes[p] = pb[p];
    while (done < ntri) {
        static short tv[30][3][2];
        static UWORD pw[30][2][4];
        static ULONG rec[30][4];
        static int rq[30];
        int nf = (int)rr(1, 30), t;
        ULONG seed = rnd();
        for (t = 0; t < nf; t++) {
            int pa_ = (int)(rnd() & 15);
            gen_tri(tv[t], w, h);
            fr_pens(pw[t], pa_, (rnd() & 3) ? pa_ : (int)(rnd() & 15));   /* flat, or a checker */
            k_pen_rec(&pw[t][0][0], rec[t], bpr, 4);
        }
        ksim_scramble(seed);                                      /* old: blit_quad */
        for (t = 0; t < nf; t++) {
            short x[3], y[3], qx[4], qy[4];
            for (i = 0; i < 3; i++) { x[i] = tv[t][i][0]; y[i] = tv[t][i][1]; }
            tri_quad(x, y, qx, qy);
            rq[t] = blit_quad(qx, qy, &pw[t][0][0], &ca);
        }
        ksim_scramble(seed ^ 0x5A5A5A5AUL);                       /* new: k_blit_tri */
        k_blit_init(&cb);
        k_blit_begin();
        for (t = 0; t < nf; t++) {
            int r = k_blit_tri(tv[t][0], tv[t][1], tv[t][2], rec[t]);
            if (r != rq[t]) retdiff++;
            if (r) declined++;
        }
        for (p = 0; p < 4; p++)
            if (memcmp(pa[p], pb[p], size)) {
                bad++;
                if (bad <= 3) printf("  blit diff in frame %ld (%d triangles), plane %d\n", frames, nf, p);
                memcpy(pb[p], pa[p], size);
            }
        for (i = 0; i < size + bpr; i++) if (scr[i]) { scrbad++; memset(scr, 0, size + bpr); break; }
        done += nf;
        frames++;
    }
    printf("k_blit_tri vs blit_quad %dx%dx4: %ld triangles in %ld frames (%ld declined by both), %ld blits simulated: "
           "%ld frames differ, %ld return codes differ, scratch left dirty %ld, simulator errors %ld\n",
           w, h, done, frames, declined, ksim_blits - b0, bad, retdiff, scrbad, ksim_errors - e0);
    for (p = 0; p < 4; p++) { free(pa[p]); free(pb[p]); }
    free(scr); free(pat); free(dum); free(rowt);
    return bad || retdiff || scrbad || ksim_errors != e0;
}

int main(int argc, char **argv)
{
    long nx = argc > 1 ? atol(argv[1]) : 20000, nd = argc > 2 ? atol(argv[2]) : 20000;
    long nt = argc > 3 ? atol(argv[3]) : 20000;
    int rc = 0;
    printf("k_fuzz: M2 kernels against their C references (68000 under vamos)%s\n",
#ifdef KSTUB
           " -- STUB BUILD, must fail"
#else
           ""
#endif
    );
    rc |= test_xform(nx);
    rc |= test_deform(nd);
    rc |= test_blit(320, 200, nt);
    rc |= test_blit(272, 136, nt / 4);
    printf(rc ? "k_fuzz FAIL\n" : "k_fuzz PASS\n");
    return rc ? 10 : 0;
}

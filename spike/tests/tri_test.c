/* M0 spike (B): is a triangle drawn by Rubik's quad filler with a repeated vertex
 * pixel-identical to a plain triangle fill with the same edge rules (src/fillref.c fr_tri)?
 *   host:  gcc -DHOSTBUILD ...      the quad filler is the C reference fr_quad (= Rubik's fill_quad_c)
 *   vamos: m68k build + fill.s      the quad filler is fill.s (C fallback where it declines)
 * Usage: tri_test [N] [RULE]   N random triangles per buffer; RULE = top (default) | first |
 *   bottom | mid | last: the repeat rule that must be pixel-identical for a PASS. All five
 *   rules are always measured and reported. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/fillref.h"

#ifdef HOSTBUILD
#define FILLER "C fr_quad (host)"
static int asm_ok(UBYTE **pl, int bpr, int w, int h, int d) { (void)pl; (void)bpr; (void)w; (void)h; (void)d; return 1; }
static void asm_planes(UBYTE **pl) { (void)pl; }
static int quad(const short *x, const short *y, const UWORD *pw) { fr_quad(x, y, pw); return 0; }
#else
#define FILLER "fill.s (68000, vamos)"
int fill_setup(UBYTE **planes __asm("a0"), const short *rcp __asm("a1"), long bpr __asm("d0"),
               long w __asm("d1"), long h __asm("d2"), long depth __asm("d3"));
int fill_quad_asm(const short *x __asm("a0"), const short *y __asm("a1"), const UWORD *pw __asm("a2"));
void fill_planes(UBYTE **planes __asm("a0"));
static int asm_ok(UBYTE **pl, int bpr, int w, int h, int d) { return fill_setup(pl, fr_recip, bpr, w, h, d); }
static void asm_planes(UBYTE **pl) { fill_planes(pl); }
static int quad(const short *x, const short *y, const UWORD *pw)
{
    if (fill_quad_asm(x, y, pw)) { fr_quad(x, y, pw); return 0; }
    return 1;                                   /* 1 = fill.s drew it */
}
#endif

static ULONG rs = 0x2545F491UL;
static ULONG rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int rr(int a, int b) { return a + (int)(rnd() % (ULONG)(b - a + 1)); }

/* random triangles: the shapes a projected creature mesh gives, plus the awkward ones */
static void gen(short *x, short *y, int w, int h, int *cls)
{
    int k = (int)(rnd() % 10), i;
    *cls = k;
    if (k < 4) {                 /* inside the buffer, sizes ~ 4 .. 60 px */
        int s = k == 0 ? 4 : k == 1 ? 12 : k == 2 ? 30 : 60;
        int cx = rr(0, w - 1), cy = rr(0, h - 1);
        for (i = 0; i < 3; i++) {
            int a = cx + rr(-s, s), b = cy + rr(-s, s);
            x[i] = (short)(a < 0 ? 0 : a > w - 1 ? w - 1 : a);
            y[i] = (short)(b < 0 ? 0 : b > h - 1 ? h - 1 : b);
        }
    } else if (k == 4) {         /* thin slivers: long edges, small area */
        int cx = rr(0, w - 1), cy = rr(0, h - 1), dx = rr(-120, 120), dy = rr(-120, 120);
        x[0] = (short)cx; y[0] = (short)cy;
        x[1] = (short)(cx + dx); y[1] = (short)(cy + dy);
        x[2] = (short)(cx + dx / 2 + rr(-2, 2)); y[2] = (short)(cy + dy / 2 + rr(-2, 2));
    } else if (k == 5) {         /* tall: up to the full height and beyond (DDA rounding) */
        for (i = 0; i < 3; i++) { x[i] = (short)rr(-30, w + 30); y[i] = (short)rr(-60, h + 60); }
        y[rr(0, 2)] = (short)rr(-300, -100);
        y[rr(0, 2)] = (short)rr(h + 100, h + 300);
    } else if (k == 6) {         /* tiny and degenerate: points, lines, shared rows */
        int cx = rr(-3, w + 3), cy = rr(-3, h + 3);
        for (i = 0; i < 3; i++) { x[i] = (short)(cx + rr(-3, 3)); y[i] = (short)(cy + rr(-2, 2)); }
    } else if (k == 7) {         /* a horizontal edge (flat top or flat bottom) */
        int cy = rr(0, h - 1), cx = rr(0, w - 1);
        x[0] = (short)(cx + rr(-50, 50)); y[0] = (short)cy;
        x[1] = (short)(cx + rr(-50, 50)); y[1] = (short)cy;
        x[2] = (short)(cx + rr(-50, 50)); y[2] = (short)(cy + rr(-60, 60));
    } else if (k == 8) {         /* any points near the buffer (clipped) */
        for (i = 0; i < 3; i++) { x[i] = (short)rr(-40, w + 40); y[i] = (short)rr(-40, h + 40); }
    } else {                     /* far out: fill.s declines, the C fallback draws */
        for (i = 0; i < 3; i++) { x[i] = (short)rr(-1500, 1500); y[i] = (short)rr(-1200, 1200); }
    }
}

enum { R_FIRST, R_MID, R_LAST, R_TOP, R_BOT, NRULE };
static const char *const rname[NRULE] = {"first", "mid", "last", "top", "bottom"};

/* the quad for rule r: the triangle's vertices in order, one of them twice */
static void make_quad(int r, const short *tx, const short *ty, short *qx, short *qy)
{
    int i, rep = 0, k = 0;
    if (r == R_FIRST) rep = 0;
    else if (r == R_MID) rep = 1;
    else if (r == R_LAST) rep = 2;
    else {
        for (i = 1; i < 3; i++)
            if (r == R_TOP ? ty[i] < ty[rep] : ty[i] > ty[rep]) rep = i;
    }
    for (i = 0; i < 3; i++) {
        qx[k] = tx[i]; qy[k] = ty[i]; k++;
        if (i == rep) { qx[k] = tx[i]; qy[k] = ty[i]; k++; }
    }
}

static long ndiff[NRULE], nshown[NRULE], ndiff_rows[NRULE][4];

/* where do the two buffers differ? row relative to the triangle: 0 top, 1 middle vertex row,
 * 2 bottom, 3 other */
static void describe(int r, UBYTE **a, UBYTE **b, int bpr, int h, int depth, const short *tx,
                     const short *ty, long q)
{
    int y, xb, p, ymin = ty[0], ymax = ty[0], i, cnt = 0, firsty = -1, kind = 3;
    for (i = 1; i < 3; i++) { if (ty[i] < ymin) ymin = ty[i]; if (ty[i] > ymax) ymax = ty[i]; }
    for (y = 0; y < h; y++)
        for (xb = 0; xb < bpr; xb++)
            for (p = 0; p < depth; p++)
                if (a[p][y * bpr + xb] != b[p][y * bpr + xb]) {
                    UBYTE d = (UBYTE)(a[p][y * bpr + xb] ^ b[p][y * bpr + xb]);
                    if (firsty < 0) firsty = y;
                    while (d) { cnt++; d &= (UBYTE)(d - 1); }
                }
    if (firsty == ymin) kind = 0;
    else if (firsty == ymax) kind = 2;
    else for (i = 0; i < 3; i++) if (ty[i] == firsty) kind = 1;
    ndiff_rows[r][kind]++;
    if (nshown[r]++ < 4)
        printf("  rule %-6s triangle %ld (%d,%d) (%d,%d) (%d,%d): %d plane bits differ, first on row %d (%s)\n",
               rname[r], q, tx[0], ty[0], tx[1], ty[1], tx[2], ty[2], cnt, firsty,
               kind == 0 ? "top row" : kind == 1 ? "middle vertex row" : kind == 2 ? "bottom row" : "other row");
}

/* rows y0..y1 of every plane: copy / compare */
static void rows_copy(UBYTE **d, UBYTE **s, int depth, int bpr, int y0, int y1)
{
    int p;
    if (y1 < y0) return;
    for (p = 0; p < depth; p++)
        memcpy(d[p] + (long)y0 * bpr, s[p] + (long)y0 * bpr, (long)(y1 - y0 + 1) * bpr);
}
static int rows_differ(UBYTE **a, UBYTE **b, int depth, int bpr, int y0, int y1)
{
    int p;
    if (y1 < y0) return 0;
    for (p = 0; p < depth; p++)
        if (memcmp(a[p] + (long)y0 * bpr, b[p] + (long)y0 * bpr, (long)(y1 - y0 + 1) * bpr)) return 1;
    return 0;
}

/* Per triangle: `before` is the buffer before it; fr_tri draws it into `ref`; each rule's quad
 * is drawn into `mod` restored from `before` (rows the triangle can touch) and compared with
 * `ref`. The whole buffers are compared every 64 triangles to catch writes outside the rows. */
static int run(int w, int h, int depth, long n, int must)
{
    UBYTE *ref[4], *mod[4], *before[4], *top[4];
    int bpr = ((w + 15) >> 4) * 2, p, r;
    long size = (long)bpr * h, q, by_asm = 0, quad_bad = 0, stray = 0;
    UWORD pw[2][4];
    for (p = 0; p < depth; p++) {
        ref[p] = malloc(size); mod[p] = malloc(size); before[p] = malloc(size); top[p] = malloc(size);
        if (!ref[p] || !mod[p] || !before[p] || !top[p]) { printf("out of memory\n"); return 1; }
        memset(ref[p], 0x3C + p * 0x15, size);
        memcpy(mod[p], ref[p], size); memcpy(before[p], ref[p], size); memcpy(top[p], ref[p], size);
    }
    fr_setup(ref, bpr, w, h, depth);
    if (!asm_ok(ref, bpr, w, h, depth)) { printf("FAIL %dx%dx%d: filler not usable\n", w, h, depth); return 1; }
    for (r = 0; r < NRULE; r++) { ndiff[r] = 0; nshown[r] = 0; memset(ndiff_rows[r], 0, sizeof ndiff_rows[r]); }
    for (q = 0; q < n; q++) {
        short tx[3], ty[3];
        int cls, y0, y1, i;
        gen(tx, ty, w, h, &cls);
        y0 = y1 = ty[0];
        for (i = 1; i < 3; i++) { if (ty[i] < y0) y0 = ty[i]; if (ty[i] > y1) y1 = ty[i]; }
        if (y0 < 0) y0 = 0;
        if (y1 > h - 1) y1 = h - 1;
        fr_pens(pw, (int)(rnd() & 15), (int)(rnd() & 15));
        fr_planes(ref);
        fr_tri(tx, ty, &pw[0][0]);
        for (r = 0; r < NRULE; r++) {
            short qx[4], qy[4];
            make_quad(r, tx, ty, qx, qy);
            rows_copy(mod, before, depth, bpr, y0, y1);
            asm_planes(mod);
            fr_planes(mod);
            by_asm += quad(qx, qy, &pw[0][0]);
            if (rows_differ(ref, mod, depth, bpr, y0, y1)) {
                ndiff[r]++;
                describe(r, ref, mod, bpr, h, depth, tx, ty, q);
            }
            if (r == R_TOP) {         /* sanity: the quad filler equals fr_quad on this quad */
                rows_copy(top, mod, depth, bpr, y0, y1);
                rows_copy(mod, before, depth, bpr, y0, y1);
                fr_planes(mod);
                fr_quad(qx, qy, &pw[0][0]);
                if (rows_differ(top, mod, depth, bpr, y0, y1)) quad_bad++;
            }
        }
        rows_copy(mod, ref, depth, bpr, y0, y1);
        rows_copy(before, ref, depth, bpr, y0, y1);
        if ((q & 63) == 63)
            for (p = 0; p < depth; p++)
                if (memcmp(ref[p], mod[p], size)) {
                    stray++;
                    memcpy(mod[p], ref[p], size); memcpy(before[p], ref[p], size);
                }
    }
    if (stray) { printf("  FAIL: writes outside the triangle's rows (%ld checks)\n", stray); quad_bad += stray; }
    printf("%dx%dx%d, %ld triangles, quad filler %s (%ld of %ld quads drawn by fill.s itself):\n",
           w, h, depth, n, FILLER, by_asm, n * NRULE);
    for (r = 0; r < NRULE; r++)
        printf("  repeat %-6s: %ld differ from fr_tri (first diff on top row %ld, middle vertex row %ld, bottom row %ld, other %ld)\n",
               rname[r], ndiff[r], ndiff_rows[r][0], ndiff_rows[r][1], ndiff_rows[r][2], ndiff_rows[r][3]);
    printf("  quad filler vs fr_quad on the repeat-top quads: %ld differ\n", quad_bad);
    for (p = 0; p < depth; p++) { free(ref[p]); free(mod[p]); free(before[p]); free(top[p]); }
    return (ndiff[must] != 0 || quad_bad != 0);
}

int main(int argc, char **argv)
{
    long n = argc > 1 ? atol(argv[1]) : 20000;
    int must = R_TOP, r, rc = 0;
    if (argc > 2)
        for (r = 0; r < NRULE; r++) if (!strcmp(argv[2], rname[r])) must = r;
    printf("tri_test: triangle as a quad with a repeated vertex vs fr_tri; rule that must match: %s\n",
           rname[must]);
    rc |= run(320, 200, 4, n, must);
    rc |= run(272, 136, 2, n, must);
    rc |= run(17, 40, 2, n / 2, must);
    printf(rc ? "tri test FAIL (rule %s)\n" : "tri test PASS (rule %s)\n", rname[must]);
    return rc ? 10 : 0;
}

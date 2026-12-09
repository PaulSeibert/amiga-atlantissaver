/* kernels_c.c - C reference implementations of the kernels in kernels.h, plus the fill state around
 * k_fill_quad: on the Amiga the 68000 CPU filler (fill.s) and the blitter filler (blitfill.s),
 * as Rubik's render.c and the M0 spike (spike/src/atlcost.c); on the host (tests) the C reference
 * filler fillref.c into a plain buffer. */
#include <string.h>
#include "kernels.h"
#include "fillref.h"
#ifdef __m68k__
#include <exec/memory.h>
#include <exec/execbase.h>
#include <graphics/gfx.h>
#include <proto/exec.h>
#ifndef ATL_VAMOS
#include <proto/graphics.h>
#endif
#include "blitcfg.h"
extern struct ExecBase *SysBase;
#ifdef ATL_VAMOS                                   /* tests/run_vamos_report_test.sh: no graphics.library under vamos */
#define wait_blit() ((void)0)
#define OwnBlitter() ((void)0)
#define DisownBlitter() ((void)0)
#define BltClear(m, b, f) ((void)0)
#else
#define wait_blit() WaitBlit()
#endif
#endif

int k_skip_fill;
void (*k_trace)(const short *x, const short *y, int pen);   /* debugging: sees every quad */
long k_fills_blit, k_fills_cpu;

static inline short div_q(LONG n, short d)        /* 32 / 16 -> 16: one divs.w, not __divsi3 */
{
#ifdef __m68k__
    __asm__("divs %2,%0" : "=d"(n) : "0"(n), "dmi"(d));
    return (short)n;
#else
    return (short)(n / d);
#endif
}

/* ---------------------------------------------------------------- k_xform */
#ifndef ATL_ASM_XFORM
void k_xform(const XformCfg *c, const short (*v)[3], int n, short *sx, short *sy, short *sz)
{
    const short m00 = c->m[0][0], m01 = c->m[0][1], m02 = c->m[0][2];
    const short m10 = c->m[1][0], m11 = c->m[1][1], m12 = c->m[1][2];
    const short m20 = c->m[2][0], m21 = c->m[2][1], m22 = c->m[2][2];
    const short tx = c->tx, ty = c->ty, tz = c->tz, cx = c->cx, cy = c->cy;
    const LONG fq = (LONG)c->focal << 16;
    const short zmin = (short)((c->focal << 1) + 2);   /* (focal << 16) / zmin < 32768 */
    const LONG rnd = 1L << (13 + K_UNIT_SHIFT);
    const int xs = c->xshift;
    int i;
    for (i = 0; i < n; i++) {
        short a = v[i][0], b = v[i][1], cc = v[i][2];
        short X = (short)(((LONG)m00 * a + (LONG)m01 * b + (LONG)m02 * cc + rnd) >> (14 + K_UNIT_SHIFT)) + tx;
        short Y = (short)(((LONG)m10 * a + (LONG)m11 * b + (LONG)m12 * cc + rnd) >> (14 + K_UNIT_SHIFT)) + ty;
        short Z = (short)(((LONG)m20 * a + (LONG)m21 * b + (LONG)m22 * cc + rnd) >> (14 + K_UNIT_SHIFT)) + tz;
        short qs;
        LONG px;
        if (Z < zmin)
            Z = zmin;
        qs = div_q(fq, Z);
        px = ((LONG)X * qs + 32768) >> 16;
        if (xs)
            px <<= 1;
        sx[i] = (short)(cx + px);
        sy[i] = (short)(cy - (((LONG)Y * qs + 32768) >> 16));
        sz[i] = Z;
    }
}
#endif

/* ---------------------------------------------------------------- k_deform */
#ifndef ATL_ASM_DEFORM
void k_deform(const MeshLod *lod, const short *goff, short (*out)[3])
{
    const MeshVert *v = lod->verts;
    int i, g, n = lod->nverts;
    for (i = 0; i < n; i++) {
        out[i][0] = v[i].x;
        out[i][1] = v[i].y;
        out[i][2] = v[i].z;
    }
    for (g = 0; g < lod->ngroups; g++) {
        const MeshGroup *gr = &lod->groups[g];
        const unsigned short *p = lod->gv + gr->first;
        short o = goff[g];
        int axis = gr->axis, cnt = gr->count;
        if (!o)
            continue;
        while (cnt--) {
            short *q = &out[*p++][axis];
            *q = (short)(*q + o);
        }
    }
}
#endif

/* ---------------------------------------------------------------- filling */
static UWORD pw[16][2][4];             /* pens 0..15: pattern words per row parity and plane */

void k_fill_pen(int pen, int penA, int penB)
{
    fr_pens(pw[pen], penA, penB);
}

#ifdef __m68k__
static BlitCfg bc;
static UBYTE *bl_scr, *bl_pat;
static UWORD *bl_rows;
static long bl_size, bl_nrows;
static int fill_asm_ok, blit_on, blit_owned, blit_pending;
static UBYTE *cur_planes[4];
UBYTE *diag_b[4];                                  /* FILLDIAG (main.c): the C filler's planes, or NULL */
long diag_n, diag_bad;
long diag_first[2];
short diag_xy[4][12];

void k_fill_close(void)
{
    blit_on = 0;
    if (bl_scr) { FreeMem(bl_scr, bl_size); bl_scr = NULL; }
    if (bl_pat) { FreeMem(bl_pat, bl_size); bl_pat = NULL; }
    if (bl_rows) { FreeMem(bl_rows, bl_nrows * 2); bl_rows = NULL; }
}

int k_fill_open(UBYTE **planes, long bpr, int w, int h, int depth, int use_blitter)
{
    long y, n;
    int p;
    k_fill_close();
    fr_setup(planes, (int)bpr, w, h, depth);
    for (p = 0; p < 4; p++)
        cur_planes[p] = p < depth ? planes[p] : NULL;
    fill_asm_ok = h <= FR_MAXH && fill_setup(planes, fr_recip, bpr, w, h, depth);
    if (!use_blitter || !fill_asm_ok || depth != 4 || (SysBase->AttnFlags & AFF_68020))
        return 0;
    bl_nrows = (long)h + 1;
    if ((bpr & 1) || bl_nrows * bpr > 65535L)           /* word aligned, 16-bit row offsets */
        return 0;
    for (p = 0; p < 4; p++)
        if ((ULONG)planes[p] & 1)
            return 0;
    bl_size = bl_nrows * bpr;
    bl_scr = (UBYTE *)AllocMem(bl_size, MEMF_CHIP | MEMF_CLEAR);
    bl_pat = (UBYTE *)AllocMem(bl_size, MEMF_CHIP);
    bl_rows = (UWORD *)AllocMem(bl_nrows * 2, MEMF_PUBLIC);
    if (!bl_scr || !bl_pat || !bl_rows) {
        k_fill_close();
        return 0;
    }
    for (y = 0; y < bl_nrows; y++) {
        UWORD *q = (UWORD *)(bl_pat + y * bpr);
        for (n = 0; n < bpr / 2; n++)
            q[n] = (y & 1) ? 0x5555 : 0xAAAA;
        bl_rows[y] = (UWORD)(y * bpr);
    }
    for (p = 0; p < 4; p++)
        bc.planes[p] = planes[p];
    bc.scratch = bl_scr; bc.pattern = bl_pat; bc.dummy = bl_scr + (long)h * bpr;
    bc.custom = (UBYTE *)0xDFF000; bc.rowtab = bl_rows;
    bc.bpr = bpr; bc.w = w; bc.h = h; bc.depth = 4; bc.flags = 0; bc.waits = 0;
    blit_on = 1;
    return 1;
}

void k_fill_target(UBYTE **planes)
{
    int p;
    fr_planes(planes);
    if (fill_asm_ok)
        fill_planes(planes);
    for (p = 0; p < 4; p++) {
        cur_planes[p] = planes[p];
        bc.planes[p] = planes[p];
    }
}

void k_fill_begin(void)
{
    if (blit_owned)
        return;
    if (blit_on) {
        OwnBlitter();
        wait_blit();
        blit_owned = 1;
    } else
        wait_blit();                       /* the clear started earlier must be done */
}

void k_fill_end(void)
{
    if (blit_owned) {
        wait_blit();
        DisownBlitter();
        blit_owned = blit_pending = 0;
    }
}

void k_clear(UBYTE *mem, long bytes)
{
    BltClear(mem, bytes, 0);
}

void k_fill_quad(const short *x, const short *y, int pen)
{
    if (k_trace)
        k_trace(x, y, pen);
    if (k_skip_fill)
        return;
    if (blit_on && blit_owned) {
        if (!blit_quad(x, y, pw[pen][0], &bc)) {      /* 0: queued; nonzero: clipped / one row */
            blit_pending = 1;
            k_fills_blit++;
            return;
        }
    }
    if (blit_pending) {                               /* painter order: the blits so far first */
        wait_blit();
        blit_pending = 0;
    }
    k_fills_cpu++;
    if (diag_b[0] && fill_asm_ok) {                   /* FILLDIAG: asm into A, C reference into B, compare */
        int p, bad = 0;
        long i;
        UBYTE *keep[4];
        for (p = 0; p < 4; p++) keep[p] = cur_planes[p];
        fill_quad_asm(x, y, pw[pen][0]);
        fr_planes(diag_b);
        fr_quad(x, y, pw[pen][0]);
        fr_planes(keep);
        for (p = 0; p < 4 && !bad; p++)
            for (i = 0; i < bc.bpr * bc.h; i++)
                if (cur_planes[p][i] != diag_b[p][i]) { bad = 1; break; }
        diag_n++;
        if (bad) {
            diag_bad++;
            if (diag_bad <= 4) {
                diag_first[0] = diag_n;
                diag_first[1] = pen;
                for (p = 0; p < 4; p++) { diag_xy[diag_bad - 1][p] = x[p]; diag_xy[diag_bad - 1][4 + p] = y[p]; }
                diag_xy[diag_bad - 1][8] = (short)diag_n; diag_xy[diag_bad - 1][9] = (short)pen;
                diag_xy[diag_bad - 1][10] = (short)i; diag_xy[diag_bad - 1][11] = (short)p;
            }
            for (p = 0; p < 4; p++)                   /* resynchronise B with A */
                for (i = 0; i < bc.bpr * bc.h; i++) diag_b[p][i] = cur_planes[p][i];
        }
        return;
    }
    if (fill_asm_ok && !fill_quad_asm(x, y, pw[pen][0]))
        return;
    fr_quad(x, y, pw[pen][0]);
}

#else /* ------------------------------------------------------------ host build: C reference filler */

void k_fill_close(void) { }

int k_fill_open(UBYTE **planes, long bpr, int w, int h, int depth, int use_blitter)
{
    (void)use_blitter;
    fr_setup(planes, (int)bpr, w, h, depth);
    return 0;
}

void k_fill_target(UBYTE **planes) { fr_planes(planes); }
void k_fill_begin(void) { }
void k_fill_end(void) { }
void k_clear(UBYTE *mem, long bytes) { memset(mem, 0, (size_t)bytes); }

void k_fill_quad(const short *x, const short *y, int pen)
{
    if (k_trace)
        k_trace(x, y, pen);
    if (k_skip_fill)
        return;
    k_fills_cpu++;
    fr_quad(x, y, pw[pen][0]);
}
#endif

void k_fill_tri(const short *x, const short *y, int pen)
{
    short qx[4], qy[4];
    int t = 0, i, k = 0;
    if (y[1] < y[t]) t = 1;
    if (y[2] < y[t]) t = 2;
    for (i = 0; i < 3; i++) {
        int j = t + i;
        if (j >= 3) j -= 3;
        qx[k] = x[j]; qy[k] = y[j]; k++;
        if (!i) { qx[k] = x[j]; qy[k] = y[j]; k++; }
    }
    k_fill_quad(qx, qy, pen);
}

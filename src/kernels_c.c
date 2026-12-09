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
int k_blit020 = 1;                     /* 1 (M5): the blitter filler on a 68020+ too; 0: Rubik's rule (CPU there) */
int k_asm = 1;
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

#ifdef ATL_ASM
void k_xform_a(const XformCfg *c, const short (*v)[3], int n, short *sx);
void k_deform_a(const MeshLod *lod __asm("a0"), const short *goff __asm("a1"), short (*out)[3] __asm("a2"));
int k_cull_a(const MeshLod *lod, const short *sx, const short *sy, const short *sz, const short *lobj,
             int far_set, const UBYTE *penmap, LONG *key, UWORD *info);
#define KQN 16384
short k_qtab[KQN];                     /* (focal << 16) / Z for 2 focal + 2 <= Z < KQN (k_xform.s) */
UWORD k_qtab_n;
static short k_qtab_focal;
#endif

/* ---------------------------------------------------------------- k_xform */
static void k_xform_c(const XformCfg *c, const short (*v)[3], int n, short *sx, short *sy, short *sz);

void k_xform_prepare(short focal)
{
#ifdef ATL_ASM
    LONG fq = (LONG)focal << 16;
    int z;
    if (k_qtab_n && k_qtab_focal == focal)
        return;
    for (z = (focal << 1) + 2; z < KQN; z++)
        k_qtab[z] = div_q(fq, (short)z);
    k_qtab_focal = focal;
    k_qtab_n = KQN;
#else
    (void)focal;
#endif
}

void k_xform(const XformCfg *c, const short (*v)[3], int n, short *sx, short *sy, short *sz)
{
#ifdef ATL_ASM
    if (k_asm && sy == sx + MESH_MAXV && sz == sx + 2 * MESH_MAXV) {    /* Proj's arrays */
        k_xform_prepare(c->focal);
        k_xform_a(c, v, n, sx);
        return;
    }
#endif
    k_xform_c(c, v, n, sx, sy, sz);
}

static void k_xform_c(const XformCfg *c, const short (*v)[3], int n, short *sx, short *sy, short *sz)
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

/* ---------------------------------------------------------------- k_deform */
static void k_deform_c(const MeshLod *lod, const short *goff, short (*out)[3]);

void k_deform(const MeshLod *lod, const short *goff, short (*out)[3])
{
#ifdef ATL_ASM
    if (k_asm) {
        k_deform_a(lod, goff, out);
        return;
    }
#endif
    k_deform_c(lod, goff, out);
}

static void k_deform_c(const MeshLod *lod, const short *goff, short (*out)[3])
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

/* ---------------------------------------------------------------- k_cull */
static int k_cull_c(const MeshLod *lod, const short *sx, const short *sy, const short *sz, const short *lobj,
                    int far_set, const UBYTE *penmap, LONG *key, UWORD *info)
{
    int t, n = 0, steps = far_set ? 6 : 8;
    short l0 = lobj[0], l1 = lobj[1], l2 = lobj[2];
    for (t = 0; t < lod->npolys; t++) {
        const MeshPoly *q = &lod->polys[t];
        int a = q->v[0], b = q->v[1], cc = q->v[2], pen;
        LONG cr, d, k;
        cr = (LONG)(short)(sx[b] - sx[a]) * (short)(sy[cc] - sy[a]) -
             (LONG)(short)(sy[b] - sy[a]) * (short)(sx[cc] - sx[a]);
        if (cr >= 0)
            continue;                                       /* back face (screen winding, y down) */
        k = (LONG)sz[a] + sz[b] + sz[cc];
        if (q->n == 4)
            k = ((k + sz[q->v[3]]) * 3) >> 2;               /* comparable with a triangle's sum (k > 0) */
        d = ((LONG)q->nx * l0 + (LONG)q->ny * l1 + (LONG)q->nz * l2) >> 14;
        if (d < 0) d = 0;                                   /* = render_shade_pen */
        pen = far_set ? (int)(((d << 2) + (d << 1)) >> 14) : (int)(d >> 11);
        if (pen >= steps) pen = steps - 1;
        pen += far_set ? 9 : 1;
        key[n] = k;
        info[n] = (UWORD)((penmap[pen] << 8) | t);
        n++;
    }
    return n;
}

int k_cull(const MeshLod *lod, const short *sx, const short *sy, const short *sz, const short *lobj,
           int far_set, const UBYTE *penmap, LONG *key, UWORD *info)
{
#ifdef ATL_ASM
    if (k_asm)
        return k_cull_a(lod, sx, sy, sz, lobj, far_set, penmap, key, info);
#endif
    return k_cull_c(lod, sx, sy, sz, lobj, far_set, penmap, key, info);
}

/* ---------------------------------------------------------------- filling */
static UWORD pw[16][2][4];             /* pens 0..15: pattern words per row parity and plane */

#if defined(__m68k__) && defined(ATL_ASM)
static void pen_rec(int pen);
#endif

void k_fill_pen(int pen, int penA, int penB)
{
    fr_pens(pw[pen], penA, penB);
#if defined(__m68k__) && defined(ATL_ASM)
    pen_rec(pen);
#endif
}

#ifdef __m68k__
#ifdef ATL_ASM
int k_blit_tri_xy(const short *x __asm("a0"), const short *y __asm("a1"), const ULONG *pen __asm("a3"));
void k_blit_init(const BlitCfg *cfg __asm("a0"));
void k_blit_guard(UBYTE *gscr __asm("a0"), UWORD *growt __asm("a1"), long g __asm("d0"), long gbpr __asm("d1"));
void k_blit_planes(UBYTE **planes __asm("a0"));
void k_blit_begin(void);
#define KGUARD 64                      /* guard band of k_blit_tri: clipped triangles stay on the blitter */
static ULONG krec[16][4];              /* k_blit_tri's pen records (BLTCON0 << 16 | B offset per plane) */
static UBYTE *g_scr;
static UWORD *g_rows;
static long g_size, g_nrows;
long k_fills_tri;                      /* triangles queued by k_blit_tri */

static void pen_rec(int pen)           /* blit_quad's decision per plane (k_pen_rec, src/asm/kglue.c) */
{
    int p;
    for (p = 0; p < 4; p++) {
        UWORD w = pw[pen][0][p];
        krec[pen][p] = w == 0 ? 0x0B0AUL << 16 : w == 0xFFFF ? 0x0BFAUL << 16 :
                       (0x0FCAUL << 16) | (w == 0xAAAA ? 0 : 40);
    }
}
#endif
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
#ifdef ATL_ASM
    if (g_scr) { FreeMem(g_scr, g_size); g_scr = NULL; }
    if (g_rows) { FreeMem(g_rows, g_nrows * 2); g_rows = NULL; }
#endif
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
    if (!use_blitter || !fill_asm_ok || depth != 4 || ((SysBase->AttnFlags & AFF_68020) && !k_blit020))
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
#ifdef ATL_ASM
    k_blit_init(&bc);
    if (bpr == 40) {                                    /* the guard band (full screen) */
        long gbpr = (((long)w + 2 * KGUARD + 15) >> 4) * 2;
        g_nrows = (long)h + 2 * KGUARD + 1;
        g_size = g_nrows * gbpr;
        if (g_size <= 65535L && (g_scr = (UBYTE *)AllocMem(g_size, MEMF_CHIP | MEMF_CLEAR)) &&
            (g_rows = (UWORD *)AllocMem(g_nrows * 2, MEMF_PUBLIC))) {
            for (y = 0; y < g_nrows; y++)
                g_rows[y] = (UWORD)(y * gbpr);
            k_blit_guard(g_scr, g_rows, KGUARD, gbpr);
        }
    }
    for (p = 0; p < 16; p++)
        pen_rec(p);
#endif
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
#ifdef ATL_ASM
    if (blit_on)
        k_blit_planes(planes);
#endif
}

void k_fill_begin(void)
{
    if (blit_owned)
        return;
    if (blit_on) {
        OwnBlitter();
        wait_blit();
        blit_owned = 1;
#ifdef ATL_ASM
        k_blit_begin();
#endif
    } else
        wait_blit();                       /* the clear started earlier must be done */
}

void k_fill_end(void)
{
    if (blit_owned) {
        wait_blit();
        DisownBlitter();
        blit_owned = blit_pending = 0;
    } else
        wait_blit();                       /* nothing filled: the clear must still be done before the swap */
}

void k_clear(UBYTE *mem, long bytes)
{
    BltClear(mem, bytes, 0);
}

static void fill_cpu(const short *x, const short *y, int pen);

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
    fill_cpu(x, y, pen);
}

static void fill_cpu(const short *x, const short *y, int pen)
{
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
#if defined(__m68k__) && defined(ATL_ASM)
    int cpu = 0;
    if (k_asm && blit_on && blit_owned && !k_trace && !k_skip_fill) {
        if (!k_blit_tri_xy(x, y, krec[pen])) {          /* 0: queued (or nothing on the screen) */
            blit_pending = 1;
            k_fills_tri++;
            return;
        }
        cpu = 1;                                        /* declined: the CPU filler, as blit_quad would */
    }
#endif
    if (y[1] < y[t]) t = 1;
    if (y[2] < y[t]) t = 2;
    for (i = 0; i < 3; i++) {
        int j = t + i;
        if (j >= 3) j -= 3;
        qx[k] = x[j]; qy[k] = y[j]; k++;
        if (!i) { qx[k] = x[j]; qy[k] = y[j]; k++; }
    }
#if defined(__m68k__) && defined(ATL_ASM)
    if (cpu) {
        fill_cpu(qx, qy, pen);
        return;
    }
#endif
    k_fill_quad(qx, qy, pen);
}

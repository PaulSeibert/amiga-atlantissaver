/* atlkern - Atlantissaver M2: the 68000 assembly kernels (src/asm) measured on the machine.
 *   atlkern KBENCH   per-item costs, C vs assembly: transform + project, deformation, triangle
 *                    fill (blit_quad vs k_blit_tri, real and CPU-only), plus KREPORT: the same
 *                    random frames drawn by both blitter paths, buffer checksums compared
 *                    -> Work:atk-kbench-KK.txt
 *   atlkern KSCENE   the synthetic creature scenes of M0 (atlcost SCENE) with the C pipeline and
 *                    with the kernels: 3 creatures (shark, dolphin, whale) and 5, at L2
 *                    -> Work:atk-kscene-KK.txt
 *   atlkern DONE     the runner's done marker Work:atk-KK-done.txt
 * Timing as M0: DateStamp ticks (1/50 s), every figure also as an "R key=value" line for
 * spike/model.py. Spike code (see spike/README.md). */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <hardware/custom.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "common.h"
#include "fillref.h"
#include "blitcfg.h"
#include "scene.h"
#include "../../src/asm/kernels.h"
#include <string.h>

extern struct ExecBase *SysBase;
extern const short sintab[1024];

static const char version[] __attribute__((used)) = "$VER: atlkern 0.1 (8.12.2026) M2 kernels";

#define DIST 4096                       /* scene.c's camera */
#define FOCAL 256
#define CX 160
#define CY 100

static const UWORD pal[16] = {0x024, 0x123, 0x234, 0x345, 0x456, 0x568, 0x679, 0x78A, 0x9BC,
                              0x035, 0x046, 0x057, 0x068, 0x079, 0x08A, 0xFFF};

static ULONG rs = 0x1234567UL;
static ULONG rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int rr(int a, int b) { return a + (int)(rnd() % (ULONG)(b - a + 1)); }

/* ---------------------------------------------------------------- fillers (atlcost.c's) */
static UWORD pwflat[9][2][4], pwdith[9][2][4];
static ULONG krflat[9][4], krdith[9][4];   /* k_pen_rec of the same pens */
static BlitCfg bc, bcf;                    /* bcf: "custom" = a RAM block (CPU-only timing) */
static UBYTE *bl_scr, *bl_pat, *fakecust;
static UWORD *bl_rows;
static long bl_size;
static int blit_owned, blit_pending;
static long n_declined, n_cpu;
extern ULONG kb_waits;

static UBYTE **planes_of(int k) { return (UBYTE **)sbm[k].Planes; }

static void fill_target(int k)
{
    int p;
    fr_planes(planes_of(k));
    fill_planes(planes_of(k));
    for (p = 0; p < 4; p++) bc.planes[p] = sbm[k].Planes[p];
    k_blit_planes(planes_of(k));
}

static int fill_init(void)
{
    long rows = SH + 1, y, n;
    int k;
    fr_setup(planes_of(back), SW / 8, SW, SH, 4);
    if (!fill_setup(planes_of(back), fr_recip, SW / 8, SW, SH, 4)) return 0;
    bl_size = rows * (SW / 8);
    bl_scr = (UBYTE *)AllocMem(bl_size, MEMF_CHIP | MEMF_CLEAR);
    bl_pat = (UBYTE *)AllocMem(bl_size, MEMF_CHIP);
    bl_rows = (UWORD *)AllocMem(rows * 2, MEMF_PUBLIC);
    fakecust = (UBYTE *)AllocMem(512, MEMF_PUBLIC | MEMF_CLEAR);
    if (!bl_scr || !bl_pat || !bl_rows || !fakecust) return 0;
    for (y = 0; y < rows; y++) {
        UWORD *q = (UWORD *)(bl_pat + y * (SW / 8));
        for (n = 0; n < SW / 16; n++) q[n] = (y & 1) ? 0x5555 : 0xAAAA;
        bl_rows[y] = (UWORD)(y * (SW / 8));
    }
    bc.scratch = bl_scr; bc.pattern = bl_pat; bc.dummy = bl_scr + (long)SH * (SW / 8);
    bc.custom = (UBYTE *)0xDFF000; bc.rowtab = bl_rows;
    bc.bpr = SW / 8; bc.w = SW; bc.h = SH; bc.depth = 4; bc.flags = 0; bc.waits = 0;
    for (k = 1; k <= 8; k++) {
        fr_pens(pwflat[k], k, k);
        fr_pens(pwdith[k], k, k < 8 ? k + 1 : 1);
        k_pen_rec(&pwflat[k][0][0], krflat[k], SW / 8, 4);
        k_pen_rec(&pwdith[k][0][0], krdith[k], SW / 8, 4);
    }
    fill_target(back);
    k_blit_init(&bc);
    bcf = bc;
    bcf.custom = fakecust;
    return 1;
}

static void fill_exit(void)
{
    if (bl_scr) FreeMem(bl_scr, bl_size);
    if (bl_pat) FreeMem(bl_pat, bl_size);
    if (bl_rows) FreeMem(bl_rows, (SH + 1) * 2);
    if (fakecust) FreeMem(fakecust, 512);
    bl_scr = bl_pat = fakecust = NULL; bl_rows = NULL;
}

static void own(void) { OwnBlitter(); WaitBlit(); blit_owned = 1; }
static void disown(void)
{
    if (blit_owned) { WaitBlit(); DisownBlitter(); blit_owned = 0; blit_pending = 0; }
}

static void tri_quad(const short *x, const short *y, short *qx, short *qy)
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

static void cpu_poly(const short *qx, const short *qy, const UWORD *pw)
{
    if (blit_pending) { WaitBlit(); blit_pending = 0; }
    n_cpu++;
    if (fill_quad_asm(qx, qy, pw)) fr_quad(qx, qy, pw);
}

/* M0's path: quad with the top vertex repeated, blit_quad, CPU when declined */
static void fill_old(const short *x3, const short *y3, const UWORD *pw)
{
    short qx[4], qy[4];
    tri_quad(x3, y3, qx, qy);
    if (blit_owned) {
        if (!blit_quad(qx, qy, pw, &bc)) { blit_pending = 1; return; }
        n_declined++;
    }
    cpu_poly(qx, qy, pw);
}

/* M2's path: k_blit_tri on the three (x, y) pairs, CPU when declined */
static void fill_new(const short *p0, const short *p1, const short *p2, const ULONG *rec, const UWORD *pw)
{
    short x3[3], y3[3], qx[4], qy[4];
    if (blit_owned) {
        if (!k_blit_tri(p0, p1, p2, rec)) { blit_pending = 1; return; }
        n_declined++;
    }
    x3[0] = p0[0]; y3[0] = p0[1]; x3[1] = p1[0]; y3[1] = p1[1]; x3[2] = p2[0]; y3[2] = p2[1];
    tri_quad(x3, y3, qx, qy);
    cpu_poly(qx, qy, pw);
}

/* M2's pipelined path: k_blit_list over n triangles, the CPU for each one it stops at */
static void fill_list(const KTri *kl, int n, const UWORD *const *pwp)
{
    int t = 0;
    while (t < n) {
        int c = k_blit_list(kl + t, n - t);
        t += c;
        if (c) blit_pending = 1;
        if (t < n) {
            short x3[3], y3[3], qx[4], qy[4];
            int j;
            for (j = 0; j < 3; j++) { x3[j] = kl[t].p[j][0]; y3[j] = kl[t].p[j][1]; }
            tri_quad(x3, y3, qx, qy);
            n_declined++;
            cpu_poly(qx, qy, pwp[t]);
            t++;
        }
    }
}

/* ---------------------------------------------------------------- helpers */
static void clear_back_cpu(void)
{
    long *p = (long *)sbuf[back];
    long n = 4 * PLSZ / 4;
    while (n--) *p++ = 0;
}
static long tdiff(ULONG t0) { return (long)(now_ticks() - t0); }
static long us10(long ticks, long n) { return n ? (ticks * 200000L + n / 2) / n : 0; }

static ULONG sum_buf(int k, ULONG c)
{
    const UWORD *q = (const UWORD *)sbuf[k];
    long i;
    for (i = 0; i < 4 * PLSZ / 2; i++) { c = ((c << 5) | (c >> 27)) ^ q[i]; c += 0x9E37UL; }
    return c;
}

static void header(const char *what)
{
    pr("atlkern %s: exec %ld.%ld graphics %ld.%ld, chip free %ld, fast free %ld, AttnFlags %lx\n",
       what, (long)SysBase->LibNode.lib_Version, (long)SysBase->SoftVer,
       (long)GfxBase->LibNode.lib_Version, (long)GfxBase->LibNode.lib_Revision,
       (long)AvailMem(MEMF_CHIP), (long)AvailMem(MEMF_FAST), (long)SysBase->AttnFlags);
    pr("R kick=%s gfx=%ld\n", kk, (long)GfxBase->LibNode.lib_Version);
}

/* the transform in kernel form: the camera-space depth Z = DIST - (old Z), so row 2 negated
 * and tz = DIST - tz_old; sx and sy as scene.c's xform_project (Z can differ by 1) */
static void kmat(short mk[9])
{
    int j;
    for (j = 0; j < 3; j++) { mk[j] = M[0][j]; mk[3 + j] = M[1][j]; mk[6 + j] = (short)-M[2][j]; }
}

/* ---------------------------------------------------------------- KBENCH */
static int cull3(const Mesh *m, const short *p, const short *lobj, short *vt_, short *vk_, UBYTE *vp_);
static short vin[600][3], vsx[600], vsy[600], vsz[600], vout[600 * 3], vref[600 * 3];
static Mesh mesh;
static Mesh cm[8];
static short dv[MAXCV][3], dv2[MAXCV][3];
static short gtab[4][1200];
static short vt[MAXCP], vk[MAXCP];
static UBYTE vp[MAXCP];
static UWORD ord[MAXCP];

/* the k_deform group table of a spike mesh: per swim group a y group, and an x group (shark) */
static void mk_groups(const Mesh *m, short *g)
{
    int k = 1, gi, ax, i, ng = 0;
    for (gi = 0; gi < m->ngrp; gi++)
        for (ax = 1; ax >= (m->xy ? 0 : 1); ax--) {
            int cp, cnt = 0;
            g[k++] = ax ? m->ampy[gi] : m->ampx[gi];
            g[k++] = m->ph[gi];
            cp = k++;
            for (i = 0; i < m->nbody; i++)
                if (m->grp[i] == gi) { g[k++] = (short)(i * 6 + ax * 2); cnt++; }
            g[cp] = (short)cnt;
            ng++;
        }
    g[0] = (short)ng;
}

static void kb_xform(void)
{
    static const int ns[6] = {18, 35, 75, 150, 300, 600};
    short r1[3][3], r2[3][3], mk[9];
    int i, k, meth;
    long bad = 0;
    for (i = 0; i < 600; i++) { vin[i][0] = (short)rr(-1500, 1500); vin[i][1] = (short)rr(-900, 900); vin[i][2] = (short)rr(-1500, 1500); }
    rotmat(r1, 1, 100); rotmat(r2, 0, 37); mmul(M, r1, r2);
    kmat(mk);
    pr("\n1. transform + project per vertex: C (scene.c xform_project), k_xform with divs.w, k_xform with the table\n");
    k_recip_init(FOCAL);                /* the check: k_xform = k_xform_ref on this machine */
    for (k = 0; k < 64; k++) {
        long tz = (long)(DIST - (k * 37 & 255)) << 8;
        k_xform(&vin[0][0], 600, mk, 10L * 256, -20L * 256, tz, FOCAL, CX, CY, vout);
        k_xform_ref(&vin[0][0], 600, mk, 10L * 256, -20L * 256, tz, FOCAL, CX, CY, vref);
        for (i = 0; i < 1800; i++) if (vout[i] != vref[i]) { bad++; break; }
        if (k == 32) k_recip_off();
    }
    pr("   check on this machine: k_xform vs k_xform_ref, 64 x 600 vertices (table, then divide): %ld calls differ\n", bad);
    pr("R kxcheck calls=64 bad=%ld\n", bad);
    for (meth = 0; meth < 3; meth++) {
        if (meth == 1) k_recip_off();
        if (meth == 2) k_recip_init(FOCAL);
        for (k = 0; k < 6; k++) {
            int n = ns[k], K = 2400 / n, it, iters = 20 * K;
            ULONG t0 = now_ticks();
            long t;
            if (meth == 0)
                for (it = 0; it < iters; it++) xform_project((const short (*)[3])vin, n, 10, -20, (short)(it & 255), vsx, vsy, vsz);
            else
                for (it = 0; it < iters; it++)
                    k_xform(&vin[0][0], n, mk, 10L * 256, -20L * 256, (long)(DIST - (it & 255)) << 8, FOCAL, CX, CY, vout);
            t = tdiff(t0);
            pr("   %s N=%ld: %ld calls in %ld ticks, %q us/vertex\n", meth == 0 ? "C        " : meth == 1 ? "asm divs " : "asm table",
               (long)n, (long)iters, t, us10(t, (long)iters * n));
            pr("R kxform meth=%ld n=%ld iters=%ld ticks=%ld\n", (long)meth, (long)n, (long)iters, t);
        }
    }
}

static void kb_deform(void)
{
    int kind, meth, it;
    pr("\n2. swim deformation: C (scene.c deform) vs k_deform\n");
    for (kind = 0; kind < 2; kind++) {
        int nmut = kind ? 64 : 38, iters = 4000, i;
        long bad = 0;
        mesh_fish(&mesh, kind ? 8 : 6, kind ? 8 : 6, 0, 0, 1600, 240, kind);
        mesh.nbody = (short)nmut; mesh.nv = (short)nmut;
        mk_groups(&mesh, gtab[0]);
        for (it = 0; it < 50; it++) {
            deform(&mesh, dv, it * 37, 200 - it);
            k_deform(&mesh.v[0][0], mesh.nv, &dv2[0][0], gtab[0], it * 37, 200 - it);
            for (i = 0; i < mesh.nv; i++)
                if (dv[i][0] != dv2[i][0] || dv[i][1] != dv2[i][1] || dv[i][2] != dv2[i][2]) { bad++; break; }
        }
        pr("   check: k_deform vs deform, 50 calls: %ld differ\n", bad);
        pr("R kdcheck kind=%ld bad=%ld\n", (long)kind, bad);
        for (meth = 0; meth < 2; meth++) {
            ULONG t0 = now_ticks();
            long t;
            if (meth == 0) for (it = 0; it < iters; it++) deform(&mesh, dv, it * 7, 200);
            else for (it = 0; it < iters; it++) k_deform(&mesh.v[0][0], mesh.nv, &dv2[0][0], gtab[0], it * 7, 200);
            t = tdiff(t0);
            pr("   %s %s: %ld mutable vertices: %ld calls in %ld ticks, %q us/call\n", kind ? "whale" : "shark",
               meth ? "asm" : "C  ", (long)nmut, (long)iters, t, us10(t, iters));
            pr("R kdeform kind=%ld meth=%ld nmut=%ld iters=%ld ticks=%ld\n", (long)kind, (long)meth, (long)nmut, (long)iters, t);
        }
    }
}

#define NT 64
static short tx[4][NT][3], ty[4][NT][3], tv[4][NT][3][2];
static long tpix[4];
static const int areas[4] = {30, 100, 300, 800};

static long count_pixels(int k)
{
    const UBYTE *p = sbuf[k];
    long n = 0, i;
    for (i = 0; i < PLSZ; i++) { UBYTE b = p[i]; while (b) { n++; b &= (UBYTE)(b - 1); } }
    return n;
}

static void make_tris(void)                     /* atlcost.c's sets (same seed sequence) */
{
    int c, i;
    for (c = 0; c < 4; c++) {
        long pix = 0;
        for (i = 0; i < NT; i++) {
            for (;;) {
                long ax, ay, bx, by, cr, a2;
                int s = 64, j, cx, cy, ok = 1;
                short x[3], y[3];
                long sc;
                for (j = 0; j < 3; j++) { x[j] = (short)rr(-s, s); y[j] = (short)rr(-s, s); }
                ax = x[1] - x[0]; ay = y[1] - y[0]; bx = x[2] - x[0]; by = y[2] - y[0];
                cr = ax * by - ay * bx; if (cr < 0) cr = -cr;
                if (cr < (long)s * s / 2) continue;
                a2 = cr;
                { long want = 2L * areas[c] * 65536L / a2, r = 1; while (r * r < want) r++; sc = r; }
                cx = rr(40, SW - 41); cy = rr(41, SH - 41);
                for (j = 0; j < 3; j++) {
                    x[j] = (short)(cx + ((x[j] * sc) >> 8)); y[j] = (short)(cy + ((y[j] * sc) >> 8));
                    if (x[j] < 0 || x[j] >= SW || y[j] < 1 || y[j] >= SH) ok = 0;
                }
                if (!ok) continue;
                for (j = 0; j < 3; j++) { tx[c][i][j] = x[j]; ty[c][i][j] = y[j]; tv[c][i][j][0] = x[j]; tv[c][i][j][1] = y[j]; }
                break;
            }
            {
                short qx[4], qy[4];
                clear_back_cpu();
                tri_quad(tx[c][i], ty[c][i], qx, qy);
                fr_quad(qx, qy, &pwflat[1][0][0]);
                pix += count_pixels(back);
            }
        }
        tpix[c] = pix;
        pr("   class %ld: %ld triangles, mean %q pixels\n", (long)areas[c], (long)NT, pix * 10 / NT);
        pr("R triset a=%ld pix=%ld n=%ld\n", (long)areas[c], pix, (long)NT);
    }
    clear_back_cpu();
}

/* meth 0 blit_quad (M0), 1 k_blit_tri; real = 0: the blitter fillers write a RAM block instead
 * of $DFF000, so only their CPU time is measured (no blit runs, nothing is drawn) */
static void kb_fill(void)
{
    static const int reps[4] = {2000, 1600, 1000, 600};
    int c, meth, real, d;
    pr("\n3. triangle fill: blit_quad (top vertex repeated, M0) vs k_blit_tri; frames of 50 triangles, pens 1..8\n");
    make_tris();
    for (c = 0; c < 4; c++)
        for (real = 1; real >= 0; real--)
            for (meth = 0; meth < 3; meth++)
                for (d = 0; d < (real && meth == 1 ? 2 : 1); d++) {
                    int n = reps[c], i;
                    ULONG t0, w0;
                    long t;
                    n_declined = n_cpu = 0;
                    if (!real && meth) k_blit_init(&bcf);
                    w0 = kb_waits;
                    t0 = now_ticks();
                    if (meth == 2) {
                        static KTri kl[50];
                        static const UWORD *pwp[50];
                        for (i = 0; i < n; i += 50) {
                            int k, m = n - i < 50 ? n - i : 50;
                            for (k = 0; k < m; k++) {
                                int j = (i + k) & (NT - 1), pen = 1 + ((i + k) & 7);
                                kl[k].p[0] = tv[c][j][0]; kl[k].p[1] = tv[c][j][1]; kl[k].p[2] = tv[c][j][2];
                                kl[k].pen = krflat[pen];
                                pwp[k] = &pwflat[pen][0][0];
                            }
                            if (real) { own(); k_blit_begin(); fill_list(kl, m, pwp); disown(); }
                            else { k_blit_begin(); k_blit_list(kl, m); }
                        }
                    } else
                    for (i = 0; i < n; i++) {
                        int j = i & (NT - 1), pen = 1 + (i & 7);
                        if (real) {
                            if ((i % 50) == 0) { own(); if (meth) k_blit_begin(); }
                            if (meth) fill_new(tv[c][j][0], tv[c][j][1], tv[c][j][2], d ? krdith[pen] : krflat[pen],
                                               d ? &pwdith[pen][0][0] : &pwflat[pen][0][0]);
                            else fill_old(tx[c][j], ty[c][j], &pwflat[pen][0][0]);
                            if ((i % 50) == 49) disown();
                        } else if (meth) {
                            if ((i % 50) == 0) k_blit_begin();
                            k_blit_tri(tv[c][j][0], tv[c][j][1], tv[c][j][2], krflat[pen]);
                        } else {
                            short qx[4], qy[4];
                            tri_quad(tx[c][j], ty[c][j], qx, qy);
                            blit_quad(qx, qy, &pwflat[pen][0][0], &bcf);
                        }
                    }
                    disown();
                    WaitBlit();
                    t = tdiff(t0);
                    if (!real && meth) k_blit_init(&bc);
                    pr("   area %ld (%q px) %s %s%s: %ld tris in %ld ticks = %q us/tri%s\n", (long)areas[c], tpix[c] * 10 / NT,
                       meth == 2 ? "k_blit_list" : meth ? "k_blit_tri " : "blit_quad  ", real ? "real    " : "CPU only", d ? " dither" : "", (long)n, t,
                       us10(t, n), n_declined ? " DECLINED SOME" : "");
                    pr("R kfill a=%ld pix10=%ld meth=%ld real=%ld dith=%ld n=%ld ticks=%ld declined=%ld waits=%ld\n",
                       (long)areas[c], tpix[c] * 10 / NT, (long)meth, (long)real, (long)d, (long)n, t, n_declined,
                       (long)(kb_waits - w0));
                }
}

/* KREPORT: random frames of overlapping triangles (REPORT's shapes, flat and checker pens) drawn
 * by blit_quad and by k_blit_tri on the real blitter, CPU for the declined ones; the whole
 * buffer's checksum after each frame must be the same */
static void kb_report(void)
{
    int f, i, nf = 60, per = 25;
    long ndiff = 0, declined = 0;
    ULONG cso = 0x01234567UL, csn = 0x01234567UL, csl = 0x01234567UL;
    long ndiffl = 0;
    rs = 0xC0FFEEUL;
    pr("\n4. KREPORT: %ld frames of %ld random overlapping triangles, blit_quad vs k_blit_tri on the blitter\n", (long)nf, (long)per);
    for (f = 0; f < nf; f++) {
        static short v[25][3][2];
        static int pen[25], dith[25];
        ULONG a, b;
        for (i = 0; i < per; i++) {
            int j, s = (i & 3) == 0 ? 120 : (i & 3) == 1 ? 40 : (i & 3) == 2 ? 12 : 4;
            int cx = rr(0, SW - 1), cy = rr(1, SH - 1);
            for (j = 0; j < 3; j++) {
                int xa = cx + rr(-s, s), ya = cy + rr(-s, s);
                v[i][j][0] = (short)(xa < 0 ? 0 : xa > SW - 1 ? SW - 1 : xa);
                v[i][j][1] = (short)(ya < 1 ? 1 : ya > SH - 1 ? SH - 1 : ya);
            }
            pen[i] = 1 + (int)(rnd() % 8);
            dith[i] = (rnd() & 3) == 0;
        }
        n_declined = 0;
        clear_back_cpu();
        own();
        for (i = 0; i < per; i++) {
            short x3[3], y3[3];
            int j;
            for (j = 0; j < 3; j++) { x3[j] = v[i][j][0]; y3[j] = v[i][j][1]; }
            fill_old(x3, y3, dith[i] ? &pwdith[pen[i]][0][0] : &pwflat[pen[i]][0][0]);
        }
        disown();
        a = sum_buf(back, 0);
        cso = sum_buf(back, cso);
        declined += n_declined;
        clear_back_cpu();
        own();
        k_blit_begin();
        for (i = 0; i < per; i++)
            fill_new(v[i][0], v[i][1], v[i][2], dith[i] ? krdith[pen[i]] : krflat[pen[i]],
                     dith[i] ? &pwdith[pen[i]][0][0] : &pwflat[pen[i]][0][0]);
        disown();
        b = sum_buf(back, 0);
        csn = sum_buf(back, csn);
        if (a != b) { if (ndiff < 5) pr("   frame %ld differs: %x vs %x\n", (long)f, a, b); ndiff++; }
        {
            static KTri kl[25];
            static const UWORD *pwp[25];
            ULONG c3;
            for (i = 0; i < per; i++) {
                kl[i].p[0] = v[i][0]; kl[i].p[1] = v[i][1]; kl[i].p[2] = v[i][2];
                kl[i].pen = dith[i] ? krdith[pen[i]] : krflat[pen[i]];
                pwp[i] = dith[i] ? &pwdith[pen[i]][0][0] : &pwflat[pen[i]][0][0];
            }
            clear_back_cpu();
            own();
            k_blit_begin();
            fill_list(kl, per, pwp);
            disown();
            c3 = sum_buf(back, 0);
            csl = sum_buf(back, csl);
            if (a != c3) { if (ndiffl < 5) pr("   frame %ld differs (k_blit_list): %x vs %x\n", (long)f, a, c3); ndiffl++; }
        }
    }
    shot("kreport");
    pr("   %ld triangles, %ld declined (CPU in both), %ld frames differ; checksums blit_quad %x, k_blit_tri %x: %s\n",
       (long)nf * per, declined, ndiff, cso, csn, ndiff ? "FAIL" : "PASS");
    pr("   k_blit_list: %ld frames differ, checksum %x: %s\n", ndiffl, csl, ndiffl ? "FAIL" : "PASS");
    pr("R kreport tris=%ld frames=%ld declined=%ld diff=%ld csold=%x csnew=%x difflist=%ld cslist=%x\n", (long)nf * per, (long)nf,
       declined, ndiff, cso, csn, ndiffl, csl);
    clear_back_cpu();
}

/* cull + shade + key: scene.c cull_shade (C, separate arrays) vs k_cull (k_xform's triples) */
static void kb_cull(void)
{
    static const int ms[3] = {50, 100, 200};
    static short pxyz[16][MAXCV * 3], px[16][MAXCV], py[16][MAXCV], pz[16][MAXCV];
    static const short lobj[3] = {0, 16384, 0};
    short mk[9];
    int k, a, it, meth;
    pr("\n2b. back-face cull + shade + depth key per triangle: C (cull_shade) vs k_cull\n");
    for (k = 0; k < 3; k++) {
        int m = ms[k], iters = 20 * (1600 / m);
        long bad = 0;
        if (!mesh_for(&mesh, m, 0, 2600, 400, 1)) continue;
        for (a = 0; a < 16; a++) {
            short r1[3][3], r2[3][3];
            rotmat(r1, 1, a * 64 + 11); rotmat(r2, 0, (a * 37) & 127); mmul(M, r1, r2);
            xform_project((const short (*)[3])mesh.v, mesh.nv, 0, 0, 0, px[a], py[a], pz[a]);
            kmat(mk);
            k_xform(&mesh.v[0][0], mesh.nv, mk, 0, 0, (long)DIST * 256, FOCAL, CX, CY, pxyz[a]);
            {
                int n1 = cull3(&mesh, pxyz[a], lobj, vt, vk, vp), n2, i;
                static short vt2[MAXCP], vk2[MAXCP];
                static UBYTE vp2[MAXCP];
                n2 = k_cull(pxyz[a], &mesh.tri[0][0], &mesh.nrm[0][0], mesh.np, lobj, shade_pen, vt2, vk2, vp2);
                if (n1 != n2) bad++;
                else for (i = 0; i < n1; i++) if (vt[i] != vt2[i] || vk[i] != vk2[i] || vp[i] != vp2[i]) { bad++; break; }
            }
        }
        pr("   check: k_cull vs cull3 (C), 16 views: %ld differ\n", bad);
        pr("R kccheck m=%ld bad=%ld\n", (long)mesh.np, bad);
        for (meth = 0; meth < 2; meth++) {
            long nvis = 0, t;
            ULONG t0 = now_ticks();
            if (meth == 0) for (it = 0; it < iters; it++) nvis += cull_shade(&mesh, px[it & 15], py[it & 15], pz[it & 15], lobj, vt, vk, vp);
            else for (it = 0; it < iters; it++)
                nvis += k_cull(pxyz[it & 15], &mesh.tri[0][0], &mesh.nrm[0][0], mesh.np, lobj, shade_pen, vt, vk, vp);
            t = tdiff(t0);
            pr("   M=%ld %s: visible avg %q, %q us/triangle\n", (long)mesh.np, meth ? "k_cull" : "C     ",
               nvis * 10 / iters, us10(t, (long)iters * mesh.np));
            pr("R kcull meth=%ld m=%ld iters=%ld vis=%ld ticks=%ld\n", (long)meth, (long)mesh.np, (long)iters, nvis, t);
        }
    }
}

static int kbench(void)
{
    out_open("kbench");
    header("KBENCH");
    if (!disp_open(pal) || !fill_init()) { pr("FAIL: display or filler set-up\n"); return 0; }
    pr("display: 320x200x4 custom screen, swap by %s\n", swap_scroll ? "ScrollVPort" : "MakeScreen+RethinkDisplay");
    kb_xform();
    kb_deform();
    kb_cull();
    kb_fill();
    kb_report();
    pr("\nKBENCH done\n");
    return 1;
}

/* ---------------------------------------------------------------- KSCENE */
typedef struct {
    Mesh *m;
    short *grp;
    short cx, cy, cz, rad, ang, dang, phase, dphase, thrash, pitch;
    short tz;
} Fish;
static Fish fish[8];
static int nfish;
static long st_dirty, st_vis, st_area, st_frames, st_tris, st_verts, st_merge, st_samepen, st_tiny4, st_tiny16;
static int stats_on;

/* M0's creatures and positions; three = shark, dolphin, whale (M0's fish 0, 3 and 4) */
static int scene_setup(int lod, int three)
{
    static const short sp[3] = {91, 45, 23}, sv[3] = {74, 36, 18};
    static const short dp[3] = {175, 87, 44}, dv_[3] = {134, 70, 35};
    static const short wp[3] = {155, 78, 39}, wv[3] = {117, 62, 31};
    static const short pos[7][3] = {{-1300, 600, -600}, {1200, 700, 200}, {200, -800, 700},
                                    {-1000, -400, 900}, {900, -300, -1400}, {1500, 300, -500},
                                    {-300, 200, 300}};
    static const int pick3[3] = {0, 3, 4};
    int i, ok = 1, c;
    ok &= mesh_for(&cm[0], sp[lod], sv[lod], 1600, 220, 0);
    ok &= mesh_for(&cm[1], dp[lod], dv_[lod], 1900, 260, 1);
    ok &= mesh_for(&cm[2], wp[lod], wv[lod], 2700, 420, 1);
    for (c = 0; c < 3; c++) mk_groups(&cm[c], gtab[c]);
    nfish = three ? 3 : 5;
    for (i = 0; i < nfish; i++) {
        int src = three ? pick3[i] : i;
        Fish *f = &fish[i];
        int type = src < 3 ? 0 : src == 3 ? 1 : 2;
        f->m = &cm[type]; f->grp = gtab[type];
        f->cx = pos[src][0]; f->cy = pos[src][1]; f->cz = pos[src][2];
        f->rad = (short)(500 + src * 90); f->ang = (short)(src * 150); f->dang = (short)((src & 1) ? 3 : -3);
        f->phase = (short)(src * 100); f->dphase = (short)(type ? 9 : 14);
        f->thrash = (short)(type ? 180 : 256); f->pitch = (short)((src * 13) & 31);
    }
    return ok;
}

static void scene_tick(void)
{
    int i;
    for (i = 0; i < nfish; i++) {
        fish[i].ang = (short)((fish[i].ang + fish[i].dang) & 1023);
        fish[i].phase = (short)((fish[i].phase + fish[i].dphase) & 1023);
    }
}

/* cull + shade + key on k_xform's (sx, sy, sz) triples: as scene.c cull_shade, key = -(depth
 * sum) so that the insertion sort still puts the far ones first */
static int cull3(const Mesh *m, const short *p, const short *lobj, short *vt_, short *vk_, UBYTE *vp_)
{
    int t, n = 0, np = m->np;
    short l0 = lobj[0], l1 = lobj[1], l2 = lobj[2];
    for (t = 0; t < np; t++) {
        const short *A = p + 3 * m->tri[t][0], *B = p + 3 * m->tri[t][1], *C = p + 3 * m->tri[t][2];
        short ax = A[0], ay = A[1];
        long cr = (long)(short)(B[0] - ax) * (short)(C[1] - ay) - (long)(short)(B[1] - ay) * (short)(C[0] - ax);
        long d;
        if (cr >= 0) continue;
        vk_[n] = (short)-(A[2] + B[2] + C[2]);
        d = ((long)m->nrm[t][0] * l0 + (long)m->nrm[t][1] * l1 + (long)m->nrm[t][2] * l2) >> 14;
        vp_[n] = shade_pen[(d + 16384) >> 11];
        vt_[n] = (short)t;
        n++;
    }
    return n;
}

static int shares_edge(const Mesh *m, int a, int b)
{
    int i, j, s = 0;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) if (m->tri[a][i] == m->tri[b][j]) s++;
    return s >= 2;
}

/* variants: 0 C (M0: deform, xform_project, cull_shade, tri_quad + blit_quad), 1 asm math
 * (k_deform, k_xform with the table, k_cull) + blit_quad, 2 C math + k_blit_tri, 3 all kernels */
static const char *const vname[6] = {"C (M0 pipeline)", "asm math (k_deform, k_xform, k_cull) + blit_quad", "C math + k_blit_tri", "all kernels (k_blit_tri)", "all kernels (k_blit_list)", "k_blit_list + dirty-rectangle clear"};

/* variant 5: clear only the rectangle the creatures covered when this buffer was last drawn
 * (from the projected vertices, so every drawn pixel is inside it): four D-only blits, one per
 * plane, the CPU waits between them; the first frame of each buffer clears all of it */
static short dbox[2][4];
static int dvalid[2];
static void rect_clear(int k)
{
    struct Custom *cu = (struct Custom *)0xDFF000;
    int w0 = dbox[k][0] >> 4, w1 = dbox[k][2] >> 4, words = w1 - w0 + 1, rows = dbox[k][3] - dbox[k][1] + 1, p;
    if (dbox[k][2] < dbox[k][0] || dbox[k][3] < dbox[k][1]) return;
    for (p = 0; p < 4; p++) {
        WaitBlit();
        cu->bltcon0 = 0x0100;
        cu->bltcon1 = 0;
        cu->bltdmod = (short)(SW / 8 - 2 * words);
        cu->bltdpt = sbuf[k] + p * PLSZ + (long)dbox[k][1] * (SW / 8) + w0 * 2;
        cu->bltsize = (UWORD)((rows << 6) | words);
    }
}

static void scene_frame(int var)
{
    static short rx[MAXCV], ry[MAXCV], rz[MAXCV], xyz[MAXCV * 3];
    static UBYTE fo[8];
    int i, j, first = 1, km = var & 1 || var >= 4, kf = var & 2 || var >= 4, kl_ = var >= 4;
    short nb[4] = {SW, SH, -1, -1};
    if (var == 5 && dvalid[back]) { own(); k_blit_begin(); first = 0; rect_clear(back); }
    else BltClear(sbuf[back], 4 * PLSZ, 0);
    for (i = 0; i < nfish; i++) {
        Fish *f = &fish[i];
        f->tz = (short)(f->cz + ((sintab[f->ang] * (long)f->rad) >> 14));
        fo[i] = (UBYTE)i;
    }
    for (i = 1; i < nfish; i++) {
        UBYTE t = fo[i];
        for (j = i; j > 0 && fish[fo[j - 1]].tz > fish[t].tz; j--) fo[j] = fo[j - 1];
        fo[j] = t;
    }
    for (i = 0; i < nfish; i++) {
        Fish *f = &fish[fo[i]];
        Mesh *m = f->m;
        short r1[3][3], r2[3][3], lobj[3], tx_, ty_, mk[9];
        int n, k;
        rotmat(r1, 1, (f->ang + 256 * ((f->dang > 0) ? 1 : 3)) & 1023);
        rotmat(r2, 0, f->pitch);
        mmul(M, r1, r2);
        tx_ = (short)(f->cx + ((sintab[(f->ang + 256) & 1023] * (long)f->rad) >> 14));
        ty_ = f->cy;
        lobj[0] = M[1][0]; lobj[1] = M[1][1]; lobj[2] = M[1][2];
        if (km) {
            k_deform(&m->v[0][0], m->nv, &dv[0][0], f->grp, f->phase, f->thrash);
            kmat(mk);
            k_xform(&dv[0][0], m->nv, mk, (long)tx_ * 256, (long)ty_ * 256, (long)(DIST - f->tz) * 256, FOCAL, CX, CY, xyz);
            n = k_cull(xyz, &m->tri[0][0], &m->nrm[0][0], m->np, lobj, shade_pen, vt, vk, vp);
            if (var == 5)
                for (k = 0; k < m->nv; k++) {
                    short x = xyz[3 * k], y = xyz[3 * k + 1];
                    if (x < nb[0]) nb[0] = x;
                    if (x > nb[2]) nb[2] = x;
                    if (y < nb[1]) nb[1] = y;
                    if (y > nb[3]) nb[3] = y;
                }
        } else {
            deform(m, dv, f->phase, f->thrash);
            xform_project((const short (*)[3])dv, m->nv, tx_, ty_, f->tz, rx, ry, rz);
            n = cull_shade(m, rx, ry, rz, lobj, vt, vk, vp);
            if (kf) for (k = 0; k < m->nv; k++) { xyz[k * 3] = rx[k]; xyz[k * 3 + 1] = ry[k]; xyz[k * 3 + 2] = rz[k]; }
        }
        isort(ord, vk, n);
        if (first) {
            own();
            if (kf) k_blit_begin();
            first = 0;
        }
        if (kl_) {                      /* the list path: build it, one call (CPU for declined ones) */
            static KTri kl[MAXCP];
            static const UWORD *pwp[MAXCP];
            for (k = 0; k < n; k++) {
                int t = vt[ord[k]], pen = vp[ord[k]];
                kl[k].p[0] = xyz + 3 * m->tri[t][0]; kl[k].p[1] = xyz + 3 * m->tri[t][1];
                kl[k].p[2] = xyz + 3 * m->tri[t][2]; kl[k].pen = krflat[pen];
                pwp[k] = &pwflat[pen][0][0];
            }
            fill_list(kl, n, pwp);
            if (stats_on) { st_vis += n; st_tris += m->np; st_verts += m->nv; }
            continue;
        }
        for (k = 0; k < n; k++) {
            int t = vt[ord[k]], pen = vp[ord[k]];
            const short *A, *B, *C;
            short x3[3], y3[3];
            if (kf || km) {
                A = xyz + 3 * m->tri[t][0]; B = xyz + 3 * m->tri[t][1]; C = xyz + 3 * m->tri[t][2];
            } else {
                static short a2[2], b2[2], c2[2];
                a2[0] = rx[m->tri[t][0]]; a2[1] = ry[m->tri[t][0]];
                b2[0] = rx[m->tri[t][1]]; b2[1] = ry[m->tri[t][1]];
                c2[0] = rx[m->tri[t][2]]; c2[1] = ry[m->tri[t][2]];
                A = a2; B = b2; C = c2;
            }
            if (kf) fill_new(A, B, C, krflat[pen], &pwflat[pen][0][0]);
            else {
                x3[0] = A[0]; y3[0] = A[1]; x3[1] = B[0]; y3[1] = B[1]; x3[2] = C[0]; y3[2] = C[1];
                fill_old(x3, y3, &pwflat[pen][0][0]);
            }
            if (stats_on) {
                long cr = (long)(B[0] - A[0]) * (C[1] - A[1]) - (long)(B[1] - A[1]) * (C[0] - A[0]);
                if (cr < 0) cr = -cr;
                st_area += cr;
                if (cr < 8) st_tiny4++;
                if (cr < 32) st_tiny16++;
                if (k && vp[ord[k - 1]] == pen) {
                    st_samepen++;
                    if (shares_edge(m, t, vt[ord[k - 1]])) st_merge++;
                }
            }
        }
        if (stats_on) { st_vis += n; st_tris += m->np; st_verts += m->nv; }
    }
    if (first) WaitBlit();
    disown();
    if (var == 5) {
        if (nb[0] < 0) nb[0] = 0;
        if (nb[1] < 0) nb[1] = 0;
        if (nb[2] > SW - 1) nb[2] = SW - 1;
        if (nb[3] > SH - 1) nb[3] = SH - 1;
        for (i = 0; i < 4; i++) dbox[back][i] = nb[i];
        dvalid[back] = 1;
        if (stats_on) st_dirty += (long)(nb[2] - nb[0] + 1) * (nb[3] - nb[1] + 1);
    } else dvalid[0] = dvalid[1] = 0;
    if (stats_on) st_frames++;
}

static void scene_run(int lod, int three, int var, int live_frames)
{
    ULONG t0;
    long t, i, vb0, dvb;
    static SwapLog lg;
    scene_setup(lod, three);
    st_dirty = 0;
    st_vis = st_area = st_frames = st_tris = st_verts = st_merge = st_samepen = st_tiny4 = st_tiny16 = 0;
    n_declined = n_cpu = 0;
    stats_on = 1;
    for (i = 0; i < 20; i++) { scene_tick(); scene_frame(var); }
    stats_on = 0;
    pr("\nscene L%ld, %ld creatures, %s: per frame %ld triangles / %ld vertices submitted, %q visible, %ld visible pixels, "
       "declined %q; consecutive same pen %q, of them sharing an edge %q; under 4 px %q, under 16 px %q\n",
       (long)lod, (long)nfish, vname[var], st_tris / 20, st_verts / 20, st_vis * 10 / 20, st_area / 2 / 20,
       n_declined * 10 / 20, st_samepen * 10 / 20, st_merge * 10 / 20, st_tiny4 * 10 / 20, st_tiny16 * 10 / 20);
    pr("R kscenestat lod=%ld fish=%ld var=%ld tris=%ld verts=%ld vis10=%ld area=%ld declined10=%ld samepen10=%ld merge10=%ld tiny4x10=%ld tiny16x10=%ld\n",
       (long)lod, (long)nfish, (long)var, st_tris / 20, st_verts / 20, st_vis * 10 / 20, st_area / 2 / 20,
       n_declined * 10 / 20, st_samepen * 10 / 20, st_merge * 10 / 20, st_tiny4 * 10 / 20, st_tiny16 * 10 / 20);
    if (var == 5) {
        pr("   dirty rectangle: %ld pixels per buffer (of %ld)\n", st_dirty / 20, (long)SW * SH);
        pr("R kscenedirty lod=%ld fish=%ld px=%ld\n", (long)lod, (long)nfish, st_dirty / 20);
    }
    t0 = now_ticks();
    for (i = 0; i < 20; i++) { scene_tick(); scene_frame(var); }
    t = tdiff(t0);
    pr("   draw only (clear + creatures, no swap): %ld ticks/20 frames = %q ms/frame\n", t, t * 10);
    pr("R kscenedraw lod=%ld fish=%ld var=%ld frames=20 ticks=%ld\n", (long)lod, (long)nfish, (long)var, t);
    nvb = 0; nskip = 0; nstraddle = 0;
    disp_swap(NULL); fill_target(back);
    vb0 = (long)vbcount;
    t0 = now_ticks();
    for (i = 0; i < live_frames; i++) {
        scene_tick();
        scene_frame(var);
        disp_swap(&lg);
        fill_target(back);
    }
    t = tdiff(t0);
    dvb = (long)vbcount - vb0;
    pr("   live (draw + swap by %s): %ld frames in %ld ticks = %h fps, %h vertical blanks per frame\n",
       swap_scroll ? "ScrollVPort" : "MakeScreen+RethinkDisplay", (long)live_frames, t,
       (long)live_frames * 5000L / t, dvb * 100 / live_frames);
    pr("R kscenelive lod=%ld fish=%ld var=%ld frames=%ld ticks=%ld vb=%ld\n", (long)lod, (long)nfish, (long)var,
       (long)live_frames, t, dvb);
}

static int kscene(void)
{
    int var;
    out_open("kscene");
    header("KSCENE");
    if (!disp_open(pal) || !fill_init()) { pr("FAIL: display or filler set-up\n"); return 0; }
    k_recip_init(FOCAL);
    pr("display: 320x200x4 custom screen, swap by %s\n", swap_scroll ? "ScrollVPort" : "MakeScreen+RethinkDisplay");
    for (var = 0; var < 6; var++) {
        scene_run(2, 1, var, 80);
        if (var == 0) shot("kscene-3-c");
        if (var == 4) shot("kscene-3-k");
    }
    scene_run(2, 0, 0, 60);
    scene_run(2, 0, 4, 60);
    shot("kscene-5-k");
    scene_run(1, 1, 4, 60);
    pr("\nKSCENE done\n");
    return 1;
}

/* ---------------------------------------------------------------- main */
int main(int argc, char **argv)
{
    int rc = 0;
    char m = argc > 1 ? (char)(argv[1][1] & ~0x20) : 0;      /* KBENCH -> B, KSCENE -> S */
    outpfx = "Work:atk-";
    if (!libs_open()) { libs_close(); return 20; }
    if (argc > 1 && (argv[1][0] & ~0x20) == 'D') m = 'D';
    if (m == 'B') rc = kbench();
    else if (m == 'S') rc = kscene();
    else if (m == 'D') {
        char fn[40] = "Work:atk-";
        int k = 9;
        const char *p;
        BPTR fh;
        for (p = kk; *p; ) fn[k++] = *p++;
        for (p = "-done.txt"; *p; ) fn[k++] = *p++;
        fn[k] = 0;
        if ((fh = Open((CONST_STRPTR)fn, MODE_NEWFILE))) { Write(fh, (APTR)"done\n", 5); Close(fh); }
        libs_close();
        return 0;
    } else {
        Write(Output(), (APTR)"usage: atlkern KBENCH|KSCENE|DONE\n", 34);
        libs_close();
        return 5;
    }
    disown();
    fill_exit();
    disp_close();
    out_close();
    libs_close();
    return rc ? 0 : 5;
}

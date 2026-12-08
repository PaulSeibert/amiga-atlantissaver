/* atlcost - Atlantissaver milestone M0 spike: what does a frame cost on this Amiga?
 *   atlcost BENCH    per-item costs in a 320x200x4 double-buffered custom screen
 *                    -> Work:atl-bench-KK.txt
 *   atlcost SCENE    synthetic creature scenes end to end (validation of the frame model)
 *                    -> Work:atl-scene-KK.txt
 *   atlcost REPORT   blitter triangle-via-quad check (deterministic) -> Work:atl-report-KK.txt
 *   atlcost DONE     writes the runner's done marker Work:atl-KK-done.txt
 * KK = k13 / k31 from exec's version. Timing: DateStamp ticks (1/50 s), Rubik's method; every
 * figure is also printed as an "R key=value" line for spike/model.py. Spike code: measured,
 * documented, not production (see spike/README.md). */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "common.h"
#include "fillref.h"
#include "blitcfg.h"
#include "scene.h"

extern struct ExecBase *SysBase;
extern const short sintab[1024];

static const char version[] __attribute__((used)) = "$VER: atlcost 0.1 (8.12.2026) M0 spike";

/* palette: pen 0 water, 1-8 the creature's shades, 9-15 spare (water steps later) */
static const UWORD pal[16] = {0x024, 0x123, 0x234, 0x345, 0x456, 0x568, 0x679, 0x78A, 0x9BC,
                              0x035, 0x046, 0x057, 0x068, 0x079, 0x08A, 0xFFF};

static ULONG rs = 0x1234567UL;
static ULONG rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int rr(int a, int b) { return a + (int)(rnd() % (ULONG)(b - a + 1)); }

/* ---------------------------------------------------------------- fillers */
static UWORD pwflat[9][2][4], pwdith[9][2][4];   /* pens 1..8: solid, checker k / k+1 */
static BlitCfg bc;
static UBYTE *bl_scr, *bl_pat;
static UWORD *bl_rows;
static long bl_size;
static int blit_owned, blit_pending;
static long n_declined, n_cpu;

static UBYTE **planes_of(int k) { return (UBYTE **)sbm[k].Planes; }

static void fill_target(int k)
{
    int p;
    fr_planes(planes_of(k));
    fill_planes(planes_of(k));
    for (p = 0; p < 4; p++) bc.planes[p] = sbm[k].Planes[p];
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
    if (!bl_scr || !bl_pat || !bl_rows) return 0;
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
    }
    fill_target(back);
    return 1;
}

static void fill_exit(void)
{
    if (bl_scr) FreeMem(bl_scr, bl_size);
    if (bl_pat) FreeMem(bl_pat, bl_size);
    if (bl_rows) FreeMem(bl_rows, (SH + 1) * 2);
    bl_scr = bl_pat = NULL; bl_rows = NULL;
}

static void own(void) { OwnBlitter(); WaitBlit(); blit_owned = 1; }
static void disown(void)
{
    if (blit_owned) { WaitBlit(); DisownBlitter(); blit_owned = 0; blit_pending = 0; }
}

/* triangle -> quad with the top (smallest y) vertex repeated: pixel-identical to the plain
 * triangle fill on the CPU filler (spike/tests/run_tri_test.sh); any other choice can lose or
 * gain bottom-row pixels */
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

static void fill_poly(const short *qx, const short *qy, const UWORD *pw, int useblit)
{
    if (useblit && blit_owned) {
        if (!blit_quad(qx, qy, pw, &bc)) { blit_pending = 1; return; }
        n_declined++;
    }
    if (blit_pending) { WaitBlit(); blit_pending = 0; }
    n_cpu++;
    if (fill_quad_asm(qx, qy, pw)) fr_quad(qx, qy, pw);
}

/* ---------------------------------------------------------------- helpers */
static void clear_back_cpu(void)
{
    long *p = (long *)sbuf[back];
    long n = 4 * PLSZ / 4;
    while (n--) *p++ = 0;
}

static long tdiff(ULONG t0) { return (long)(now_ticks() - t0); }

/* us per unit from ticks over n units: ticks * 20000 / n, with one decimal */
static long us10(long ticks, long n) { return n ? (ticks * 200000L + n / 2) / n : 0; }

/* ---------------------------------------------------------------- BENCH */
static short vin[600][3], vsx[600], vsy[600], vsz[600];
static Mesh mesh;                       /* big static meshes */
static Mesh cm[8];                      /* scene creatures */
static short dv[MAXCV][3];
static short vt[MAXCP], vk[MAXCP];
static UBYTE vp[MAXCP];
static UWORD ord[MAXCP];

static void header(const char *what)
{
    pr("atlcost %s: exec %ld.%ld graphics %ld.%ld, chip free %ld, fast free %ld, AttnFlags %lx\n",
       what, (long)SysBase->LibNode.lib_Version, (long)SysBase->SoftVer,
       (long)GfxBase->LibNode.lib_Version, (long)GfxBase->LibNode.lib_Revision,
       (long)AvailMem(MEMF_CHIP), (long)AvailMem(MEMF_FAST), (long)SysBase->AttnFlags);
    pr("R kick=%s gfx=%ld\n", kk, (long)GfxBase->LibNode.lib_Version);
}

static void calib(void)
{
    volatile long a = 12345, b = 77, c = 0;
    int n;
    ULONG t0 = now_ticks();
    for (n = 0; n < 20000; n++) c += a + n;
    pr("calib add x20000: %ld ticks\n", tdiff(t0));
    t0 = now_ticks();
    for (n = 0; n < 20000; n++) c += (short)a * (short)(b + n);
    pr("calib muls.w x20000: %ld ticks\n", tdiff(t0));
}

static void bench_xform(void)
{
    static const int ns[4] = {75, 150, 300, 600};
    int i, k;
    for (i = 0; i < 600; i++) { vin[i][0] = (short)rr(-1500, 1500); vin[i][1] = (short)rr(-900, 900); vin[i][2] = (short)rr(-1500, 1500); }
    pr("\n1. transform + project (9 muls.w rotation, 1 divs.w + 2 muls.w projection), C -O2\n");
    for (k = 0; k < 4; k++) {
        int n = ns[k], K = 2400 / n, it, iters = 20 * K;
        ULONG t0;
        long t;
        short r1[3][3], r2[3][3];
        rotmat(r1, 1, 100); rotmat(r2, 0, 37); mmul(M, r1, r2);
        t0 = now_ticks();
        for (it = 0; it < iters; it++) xform_project((const short (*)[3])vin, n, 10, -20, (short)(it & 255), vsx, vsy, vsz);
        t = tdiff(t0);
        pr("   N=%ld: %ld frames in %ld ticks = %q ticks/20 frames, %q us/vertex\n", (long)n, (long)iters, t,
           t * 10 / K, us10(t, (long)iters * n));
        pr("R xform n=%ld iters=%ld ticks=%ld\n", (long)n, (long)iters, t);
    }
}

static void bench_deform(void)
{
    int kind, it;
    pr("\n2. swim deformation (sintab + muls.w per group, add per vertex)\n");
    for (kind = 0; kind < 2; kind++) {
        int nmut = kind ? 64 : 38, iters = 4000;
        ULONG t0;
        long t;
        /* a mesh whose body has exactly nmut deformable vertices */
        mesh_fish(&mesh, kind ? 8 : 6, kind ? 8 : 6, 0, 0, 1600, 240, kind);
        mesh.nbody = (short)nmut; mesh.nv = (short)nmut;
        t0 = now_ticks();
        for (it = 0; it < iters; it++) deform(&mesh, dv, it * 7, 200);
        t = tdiff(t0);
        pr("   %s: %ld mutable vertices, %ld groups: %ld creatures in %ld ticks = %q ticks/20, %q us/creature\n",
           kind ? "whale (y only)" : "shark (x + y)", (long)nmut, (long)mesh.ngrp, (long)iters, t,
           t * 200 / iters, us10(t, iters));
        pr("R deform kind=%ld nmut=%ld iters=%ld ticks=%ld\n", (long)kind, (long)nmut, (long)iters, t);
    }
}

/* cull + shade + key, then the insertion sort, on fish meshes of M triangles seen from 16 angles */
static void bench_cull(void)
{
    static const int ms[4] = {50, 100, 200, 400};
    static short px[16][MAXCV], py[16][MAXCV], pz[16][MAXCV];
    static const short lobj[3] = {0, 16384, 0};
    int k, a, it;
    pr("\n3. back-face cull + shade + depth key (per triangle), then insertion sort of the visible ones\n");
    for (k = 0; k < 4; k++) {
        int m = ms[k], iters = 20 * (1600 / m), nvis = 0;
        ULONG t0;
        long t1, t2;
        if (!mesh_for(&mesh, m, 0, 2600, 400, 1)) { pr("   M=%ld: no mesh\n", (long)m); continue; }
        for (a = 0; a < 16; a++) {
            short r1[3][3], r2[3][3];
            rotmat(r1, 1, a * 64 + 11); rotmat(r2, 0, (a * 37) & 127); mmul(M, r1, r2);
            xform_project((const short (*)[3])mesh.v, mesh.nv, 0, 0, 0, px[a], py[a], pz[a]);
        }
        t0 = now_ticks();
        for (it = 0; it < iters; it++) nvis += cull_shade(&mesh, px[it & 15], py[it & 15], pz[it & 15], lobj, vt, vk, vp);
        t1 = tdiff(t0);
        t0 = now_ticks();
        for (it = 0; it < iters; it++) {
            int n = cull_shade(&mesh, px[it & 15], py[it & 15], pz[it & 15], lobj, vt, vk, vp);
            isort(ord, vk, n);
        }
        t2 = tdiff(t0);
        pr("   M=%ld (V=%ld), visible avg %q: cull %q ticks/20 (%q us/tri), cull+sort %q ticks/20 (sort %q us per visible)\n",
           (long)mesh.np, (long)mesh.nv, (long)nvis * 10 / iters, t1 * 200 / iters, us10(t1, (long)iters * mesh.np),
           t2 * 200 / iters, us10(t2 - t1, nvis));
        pr("R cull m=%ld iters=%ld vis=%ld tcull=%ld tsort=%ld\n", (long)mesh.np, (long)iters, (long)nvis, t1, t2);
    }
}

/* triangles of about A pixels, inside the buffer (rows 1..199), random shapes */
#define NT 64
static short tx[4][NT][3], ty[4][NT][3];
static long tpix[4];
static const int areas[4] = {30, 100, 300, 800};

static long count_pixels(int k)          /* pixels set in plane 0 of buffer k */
{
    const UBYTE *p = sbuf[k];
    long n = 0, i;
    for (i = 0; i < PLSZ; i++) { UBYTE b = p[i]; while (b) { n++; b &= (UBYTE)(b - 1); } }
    return n;
}

static void make_tris(void)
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
                if (cr < (long)s * s / 2) continue;                 /* not too thin */
                a2 = cr;                                            /* twice the area */
                /* scale by sqrt(2A / a2) in 8.8 */
                { long want = 2L * areas[c] * 65536L / a2, r = 1; while (r * r < want) r++; sc = r; }
                cx = rr(40, SW - 41); cy = rr(41, SH - 41);
                for (j = 0; j < 3; j++) {
                    x[j] = (short)(cx + ((x[j] * sc) >> 8)); y[j] = (short)(cy + ((y[j] * sc) >> 8));
                    if (x[j] < 0 || x[j] >= SW || y[j] < 1 || y[j] >= SH) ok = 0;
                }
                if (!ok) continue;
                for (j = 0; j < 3; j++) { tx[c][i][j] = x[j]; ty[c][i][j] = y[j]; }
                break;
            }
            /* actual pixels: draw it alone (pen 1) into the cleared back buffer and count */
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

static void bench_fill(void)
{
    static const int reps[4] = {2000, 1600, 1000, 600};
    int c, f, d;
    pr("\n4. triangle fill, top vertex repeated (quad filler); frames of 50 triangles, pens 1..8\n");
    make_tris();
    {   /* the per-frame blitter overhead alone */
        int i;
        ULONG t0 = now_ticks();
        for (i = 0; i < 1000; i++) { own(); disown(); }
        pr("   OwnBlitter+WaitBlit+DisownBlitter x1000: %ld ticks (%q us each)\n", tdiff(t0), us10(tdiff(t0), 1000));
        pr("R ownblit n=1000 ticks=%ld\n", tdiff(t0));
    }
    for (c = 0; c < 4; c++)
        for (f = 0; f < 2; f++)
            for (d = 0; d < 2; d++) {
                int n = reps[c], i;
                ULONG t0;
                long t;
                n_declined = n_cpu = 0;
                t0 = now_ticks();
                for (i = 0; i < n; i++) {
                    short qx[4], qy[4];
                    const UWORD *pw = d ? &pwdith[1 + (i & 7)][0][0] : &pwflat[1 + (i & 7)][0][0];
                    if (f && (i % 50) == 0) own();
                    tri_quad(tx[c][i & (NT - 1)], ty[c][i & (NT - 1)], qx, qy);
                    fill_poly(qx, qy, pw, f);
                    if (f && (i % 50) == 49) disown();
                }
                disown();
                WaitBlit();
                t = tdiff(t0);
                pr("   area %ld (%q px) %s %s: %ld tris in %ld ticks = %q us/tri (%q us/pixel)%s\n",
                   (long)areas[c], tpix[c] * 10 / NT, f ? "blitter" : "CPU    ", d ? "dither" : "flat  ", (long)n, t,
                   us10(t, n), us10(t, (long)n * tpix[c] / NT), n_declined ? " DECLINED SOME" : "");
                pr("R fill a=%ld pix10=%ld blit=%ld dith=%ld n=%ld ticks=%ld declined=%ld\n", (long)areas[c],
                   tpix[c] * 10 / NT, (long)f, (long)d, (long)n, t, n_declined);
            }
}

static void bench_clear(void)
{
    static struct BitMap bg;
    UBYTE *bgbuf;
    int i, p;
    ULONG t0;
    long t;
    pr("\n5. clear of the hidden 32000-byte buffer\n");
    t0 = now_ticks();
    for (i = 0; i < 100; i++) BltClear(sbuf[back], 4 * PLSZ, 1);
    t = tdiff(t0);
    pr("   BltClear(32000 bytes, wait) x100: %ld ticks = %q ticks/20, %q us each\n", t, t * 2, us10(t, 100));
    pr("R clear kind=bltclear n=100 ticks=%ld\n", t);
    t0 = now_ticks();
    for (i = 0; i < 100; i++) for (p = 0; p < 4; p++) BltClear(sbuf[back] + p * PLSZ, PLSZ, 1);
    t = tdiff(t0);
    pr("   BltClear per plane (4 x 8000, wait) x100: %ld ticks = %q ticks/20, %q us each\n", t, t * 2, us10(t, 100));
    pr("R clear kind=bltclear4 n=100 ticks=%ld\n", t);
    t0 = now_ticks();
    for (i = 0; i < 100; i++) BltClear(sbuf[back], 4 * PLSZ, 0);
    t = tdiff(t0);
    WaitBlit();
    pr("   BltClear(32000 bytes, no wait) x100 (each call waits for the previous): %ld ticks\n", t);
    if ((bgbuf = (UBYTE *)AllocMem(4 * PLSZ, MEMF_CHIP | MEMF_CLEAR))) {
        InitBitMap(&bg, 4, SW, SH);
        for (p = 0; p < 4; p++) bg.Planes[p] = bgbuf + p * PLSZ;
        for (i = 0; i < 4 * PLSZ; i++) bgbuf[i] = (UBYTE)(i * 7);
        t0 = now_ticks();
        for (i = 0; i < 100; i++) { BltBitMap(&bg, 0, 0, &sbm[back], 0, 0, SW, SH, 0xC0, 0xFF, NULL); WaitBlit(); }
        t = tdiff(t0);
        pr("   BltBitMap copy of a background 320x200x4 x100: %ld ticks = %q ticks/20, %q us each\n", t, t * 2, us10(t, 100));
        pr("R clear kind=copybg n=100 ticks=%ld\n", t);
        FreeMem(bgbuf, 4 * PLSZ);
    } else pr("   background copy: no chip memory\n");
    t0 = now_ticks();
    for (i = 0; i < 20; i++) clear_back_cpu();
    t = tdiff(t0);
    pr("   CPU clear (move.l loop, C) x20: %ld ticks, %q us each\n", t, us10(t, 20));
    pr("R clear kind=cpu n=20 ticks=%ld\n", t);
}

static void bench_swap(void)
{
    int m, i;
    pr("\n6. buffer swap (Rubik's methods), 100 swaps each, nothing drawn\n");
    for (m = 0; m < 2; m++) {
        static SwapLog lg[100];
        int keep = swap_scroll, lo = 999, hi = -1;
        long sum = 0;
        ULONG t0, vb0;
        long t;
        swap_scroll = m;
        nstraddle = nskip = 0; nvb = 0;
        disp_swap(NULL);
        WaitTOF();
        vb0 = vbcount;
        t0 = now_ticks();
        for (i = 0; i < 100; i++) disp_swap(&lg[i]);
        t = tdiff(t0);
        for (i = 0; i < 100; i++) {
            int dl = lg[i].b1 - lg[i].b0;
            if (dl < 0) dl += 313;
            if (dl < lo) lo = dl;
            if (dl > hi) hi = dl;
            sum += dl;
        }
        pr("   %s: 100 swaps in %ld ticks (%q ticks/20), %h vertical blanks per swap, call took %ld/%ld/%ld lines (min/avg/max)",
           m ? "ScrollVPort+WaitTOF" : "MakeScreen+RethinkDisplay", t, t * 2, (long)(vbcount - vb0), (long)lo, sum / 100, (long)hi);
        if (m) pr(", ran into the next frame %ld/100\n", (long)nstraddle);
        else pr(", RethinkDisplay spanned a vertical blank %ld/100\n", (long)nskip);
        pr("R swap method=%ld n=100 ticks=%ld vb=%ld straddle=%ld\n", (long)m, t, (long)(vbcount - vb0), (long)nstraddle);
        swap_scroll = keep;
        fill_target(back);
    }
}

static int bench(void)
{
    out_open("bench");
    header("BENCH");
    if (!disp_open(pal) || !fill_init()) { pr("FAIL: display or filler set-up\n"); return 0; }
    pr("display: 320x200x4 custom screen, swap by %s\n", swap_scroll ? "ScrollVPort" : "MakeScreen+RethinkDisplay");
    calib();
    bench_xform();
    bench_deform();
    bench_cull();
    bench_fill();
    bench_clear();
    bench_swap();
    pr("\nBENCH done\n");
    return 1;
}

/* ---------------------------------------------------------------- SCENE */
typedef struct {
    Mesh *m;
    short cx, cy, cz, rad, ang, dang, phase, dphase, thrash, pitch;
    short tz;                           /* camera-space z of the centre this frame */
} Fish;
static Fish fish[8];
static int nfish;
static long st_vis, st_area, st_frames, st_tris, st_verts, st_bad;
static int stats_on;

/* lengths / radii in object units (16 units = 1 pixel at z = 0) */
static int scene_setup(int lod)
{
    /* creature: polys/verts per LOD L0 L1 L2 (L0 = the original counts, SPEC 4) */
    static const short sp[3] = {91, 45, 23}, sv[3] = {74, 36, 18};    /* shark */
    static const short dp[3] = {175, 87, 44}, dv_[3] = {134, 70, 35}; /* dolphin */
    static const short wp[3] = {155, 78, 39}, wv[3] = {117, 62, 31};  /* whale */
    static const short pos[7][3] = {{-1300, 600, -600}, {1200, 700, 200}, {200, -800, 700},
                                    {-1000, -400, 900}, {900, -300, -1400}, {1500, 300, -500},
                                    {-300, 200, 300}};
    int i, ok = 1;
    nfish = lod == 0 ? 7 : 5;
    ok &= mesh_for(&cm[0], sp[lod], sv[lod], 1600, 220, 0);     /* shark ~100 px long */
    ok &= mesh_for(&cm[1], dp[lod], dv_[lod], 1900, 260, 1);    /* dolphin ~120 px */
    ok &= mesh_for(&cm[2], wp[lod], wv[lod], 2700, 420, 1);     /* whale ~170 px */
    ok &= mesh_for(&cm[3], wp[lod], wv[lod], 1200, 190, 1);     /* baby whale (0.45) */
    for (i = 0; i < nfish; i++) {
        Fish *f = &fish[i];
        int type = lod == 0 ? (i < 4 ? 0 : i == 4 ? 1 : i == 5 ? 2 : 3) : (i < 3 ? 0 : i == 3 ? 1 : 2);
        f->m = &cm[type];
        f->cx = pos[i][0]; f->cy = pos[i][1]; f->cz = pos[i][2];
        f->rad = (short)(500 + i * 90); f->ang = (short)(i * 150); f->dang = (short)((i & 1) ? 3 : -3);
        f->phase = (short)(i * 100); f->dphase = (short)(type ? 9 : 14);
        f->thrash = (short)(type ? 180 : 256); f->pitch = (short)((i * 13) & 31);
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

static short fx3[3], fy3[3];

/* one frame into the back buffer: clear (blitter, overlapping the first creature's math),
 * creatures far to near, each: matrix, deform, transform + project, cull + shade + key,
 * sort, fill */
static void scene_frame(int useblit)
{
    static short rx[MAXCV], ry[MAXCV], rz[MAXCV];
    static UBYTE fo[8];
    int i, j, first = 1;
    BltClear(sbuf[back], 4 * PLSZ, 0);
    for (i = 0; i < nfish; i++) {                   /* centre depths, then far to near */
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
        short r1[3][3], r2[3][3], lobj[3], tx_, ty_;
        int n, k;
        rotmat(r1, 1, (f->ang + 256 * ((f->dang > 0) ? 1 : 3)) & 1023);
        rotmat(r2, 0, f->pitch);
        mmul(M, r1, r2);
        tx_ = (short)(f->cx + ((sintab[(f->ang + 256) & 1023] * (long)f->rad) >> 14));
        ty_ = f->cy;
        deform(m, dv, f->phase, f->thrash);
        xform_project((const short (*)[3])dv, m->nv, tx_, ty_, f->tz, rx, ry, rz);
        lobj[0] = M[1][0]; lobj[1] = M[1][1]; lobj[2] = M[1][2];     /* M^T (0,1,0) */
        n = cull_shade(m, rx, ry, rz, lobj, vt, vk, vp);
        isort(ord, vk, n);
        if (first) {
            if (useblit) own(); else WaitBlit();
            first = 0;
        }
        for (k = 0; k < n; k++) {
            int t = vt[ord[k]];
            short qx[4], qy[4];
            fx3[0] = rx[m->tri[t][0]]; fy3[0] = ry[m->tri[t][0]];
            fx3[1] = rx[m->tri[t][1]]; fy3[1] = ry[m->tri[t][1]];
            fx3[2] = rx[m->tri[t][2]]; fy3[2] = ry[m->tri[t][2]];
            tri_quad(fx3, fy3, qx, qy);
            fill_poly(qx, qy, &pwflat[vp[ord[k]]][0][0], useblit);
            if (stats_on) {
                long cr = (long)(fx3[1] - fx3[0]) * (fy3[2] - fy3[0]) - (long)(fy3[1] - fy3[0]) * (fx3[2] - fx3[0]);
                st_area += cr < 0 ? -cr : cr;
            }
        }
        if (stats_on) {
            st_vis += n; st_tris += m->np; st_verts += m->nv;
            /* sanity: the screen-space cull against the rotated normal's z (camera looks down -z) */
            for (k = 0; k < m->np; k++) {
                long nz = ((long)M[2][0] * m->nrm[k][0] + (long)M[2][1] * m->nrm[k][1] + (long)M[2][2] * m->nrm[k][2]) >> 14;
                int a = m->tri[k][0], b = m->tri[k][1], c = m->tri[k][2];
                long cr = (long)(rx[b] - rx[a]) * (ry[c] - ry[a]) - (long)(ry[b] - ry[a]) * (rx[c] - rx[a]);
                if ((cr < 0) != (nz > 0) && (nz > 6000 || nz < -6000)) st_bad++;
            }
        }
    }
    if (first) WaitBlit();
    disown();
    if (stats_on) st_frames++;
}

static void scene_run(int lod, int useblit, int live_frames)
{
    ULONG t0;
    long t, i;
    long vb0, dvb;
    static SwapLog lg;
    scene_setup(lod);
    /* stats pass (not timed) */
    st_vis = st_area = st_frames = st_tris = st_verts = st_bad = 0; n_declined = n_cpu = 0;
    stats_on = 1;
    for (i = 0; i < 20; i++) { scene_tick(); scene_frame(useblit); }
    stats_on = 0;
    pr("\nscene L%ld, %s fill: %ld creatures, per frame %ld triangles / %ld vertices submitted, %q visible, "
       "%ld visible pixels (sum of triangle areas), blitter declined %q per frame, cull/normal mismatches %ld\n",
       (long)lod, useblit ? "blitter" : "CPU", (long)nfish, st_tris / 20, st_verts / 20, st_vis * 10 / 20,
       st_area / 2 / 20, n_declined * 10 / 20, st_bad);
    pr("R scenestat lod=%ld blit=%ld fish=%ld tris=%ld verts=%ld vis10=%ld area=%ld declined10=%ld\n",
       (long)lod, (long)useblit, (long)nfish, st_tris / 20, st_verts / 20, st_vis * 10 / 20, st_area / 2 / 20,
       n_declined * 10 / 20);
    /* draw only: 20 frames, no swap */
    t0 = now_ticks();
    for (i = 0; i < 20; i++) { scene_tick(); scene_frame(useblit); }
    t = tdiff(t0);
    pr("   draw only (clear + creatures, no swap): %ld ticks/20 frames = %q ms/frame\n", t, t * 10);
    pr("R scenedraw lod=%ld blit=%ld frames=20 ticks=%ld\n", (long)lod, (long)useblit, t);
    /* live: draw + swap, as the saver will run */
    nvb = 0; nskip = 0; nstraddle = 0;
    disp_swap(NULL); fill_target(back);
    vb0 = (long)vbcount;
    t0 = now_ticks();
    for (i = 0; i < live_frames; i++) {
        scene_tick();
        scene_frame(useblit);
        disp_swap(&lg);
        fill_target(back);
    }
    t = tdiff(t0);
    dvb = (long)vbcount - vb0;
    pr("   live (draw + swap by %s): %ld frames in %ld ticks = %h fps, %h vertical blanks per frame\n",
       swap_scroll ? "ScrollVPort" : "MakeScreen+RethinkDisplay", (long)live_frames, t,
       (long)live_frames * 5000L / t, dvb * 100 / live_frames);
    pr("R scenelive lod=%ld blit=%ld frames=%ld ticks=%ld vb=%ld\n", (long)lod, (long)useblit, (long)live_frames, t, dvb);
}

static int scene(void)
{
    out_open("scene");
    header("SCENE");
    if (!disp_open(pal) || !fill_init()) { pr("FAIL: display or filler set-up\n"); return 0; }
    pr("display: 320x200x4 custom screen, swap by %s\n", swap_scroll ? "ScrollVPort" : "MakeScreen+RethinkDisplay");
    scene_run(1, 1, 60);
    shot("scene-l1-blit");
    scene_run(1, 0, 60);
    scene_run(2, 1, 60);
    scene_run(2, 0, 60);
    scene_run(0, 1, 30);
    shot("scene-l0-blit");
    scene_run(0, 0, 30);
    pr("\nSCENE done\n");
    return 1;
}

/* ---------------------------------------------------------------- REPORT: blitter triangles */
static ULONG sum_rows(int k, int y0, int y1, ULONG c)
{
    int p;
    long i;
    for (p = 0; p < 4; p++) {
        const UWORD *q = (const UWORD *)(sbuf[k] + p * PLSZ + (long)y0 * (SW / 8));
        long n = (long)(y1 - y0 + 1) * (SW / 16);
        for (i = 0; i < n; i++) { c = ((c << 5) | (c >> 27)) ^ q[i]; c += 0x9E37UL; }
    }
    return c;
}

static void clear_rows(int y0, int y1)
{
    int p;
    for (p = 0; p < 4; p++) {
        long *q = (long *)(sbuf[back] + p * PLSZ + (long)y0 * (SW / 8));
        long n = (long)(y1 - y0 + 1) * (SW / 32);
        while (n--) *q++ = 0;
    }
}

static int pix_at(UBYTE *buf, int x, int y)
{
    int p, v = 0;
    long o = (long)y * (SW / 8) + (x >> 3);
    for (p = 0; p < 4; p++) if (buf[p * PLSZ + o] & (0x80 >> (x & 7))) v |= 1 << p;
    return v;
}

static int report(void)
{
    static UBYTE *ref;
    int i, r, nt = 1500;
    long ndiffrule[4] = {0, 0, 0, 0}, diffpix = 0, interior = 0, maxpix = 0, declined = 0, wide = 0;
    ULONG cs = 0x01234567UL, csc = 0x01234567UL;
    out_open("report");
    header("REPORT");
    if (!disp_open(pal) || !fill_init()) { pr("FAIL: display or filler set-up\n"); return 0; }
    if (!(ref = (UBYTE *)AllocMem(4 * PLSZ, MEMF_PUBLIC))) { pr("FAIL: memory\n"); return 0; }
    rs = 0xC0FFEEUL;
    pr("blitter triangles: %ld random triangles inside the buffer (rows 1..199), each drawn alone on pen 0\n", (long)nt);
    pr("  by blit_quad with the vertex repeated at each position (first, mid, last, top), and by the CPU (fill.s, top)\n");
    for (i = 0; i < nt; i++) {
        short x[3], y[3], qx[4], qy[4];
        int j, y0, y1, s = (i & 3) == 0 ? 120 : (i & 3) == 1 ? 40 : (i & 3) == 2 ? 12 : 4;
        int cx = rr(0, SW - 1), cy = rr(1, SH - 1), pen = 1 + (i % 8), dith = (i / 8) & 1, x0, x1, xx, yy;
        const UWORD *pw = dith ? &pwdith[pen][0][0] : &pwflat[pen][0][0];
        ULONG want = 0;
        long dp = 0;
        int win;
        for (j = 0; j < 3; j++) {
            int a = cx + rr(-s, s), b = cy + rr(-s, s);
            x[j] = (short)(a < 0 ? 0 : a > SW - 1 ? SW - 1 : a);
            y[j] = (short)(b < 1 ? 1 : b > SH - 1 ? SH - 1 : b);
        }
        y0 = y1 = y[0]; x0 = x1 = x[0];
        for (j = 1; j < 3; j++) {
            if (y[j] < y0) y0 = y[j];
            if (y[j] > y1) y1 = y[j];
            if (x[j] < x0) x0 = x[j];
            if (x[j] > x1) x1 = x[j];
        }
        /* CPU reference (top rule); only rows y0 - 1 .. y1 are ever touched */
        clear_rows(y0 - 1, y1);
        tri_quad(x, y, qx, qy);
        if (fill_quad_asm(qx, qy, pw)) fr_quad(qx, qy, pw);
        for (j = 0; j < 4; j++)
            CopyMem(sbuf[back] + j * PLSZ + (long)(y0 - 1) * (SW / 8), ref + j * PLSZ + (long)(y0 - 1) * (SW / 8),
                    (long)(y1 - y0 + 2) * (SW / 8));
        csc = sum_rows(back, y0, y1, csc);
        for (r = 3; r >= 0; r--) {               /* top first: the others compare with it */
            int k = 0, rep = r, t;
            if (r == 3) { t = 0; if (y[1] < y[t]) t = 1; if (y[2] < y[t]) t = 2; rep = t; }
            for (j = 0; j < 3; j++) {
                qx[k] = x[j]; qy[k] = y[j]; k++;
                if (j == rep) { qx[k] = x[j]; qy[k] = y[j]; k++; }
            }
            clear_rows(y0 - 1, y1);
            own();
            if (blit_quad(qx, qy, pw, &bc)) { disown(); declined++; break; }
            disown();
            if (r == 3) { want = sum_rows(back, y0, y1, 0); cs = sum_rows(back, y0, y1, cs); }
            else if (sum_rows(back, y0, y1, 0) != want) ndiffrule[r]++;
        }
        if (r >= 0) continue;                    /* declined (one row): the CPU draws those */
        win = 2;
        for (j = 0; j < 3; j++) {
            int k2 = j == 2 ? 0 : j + 1, ddx = x[k2] - x[j], ddy = y[k2] - y[j], run;
            if (ddx < 0) ddx = -ddx;
            if (ddy < 0) ddy = -ddy;
            if (!ddy) continue;
            run = (ddx + ddy - 1) / ddy + 1;
            if (run > win) win = run;
        }
        /* the top-rule blitter triangle is in the back buffer now (r = 0 was drawn last: the
         * same pixels when the rules agree); compare with the CPU one: edges only */
        for (yy = y0; yy <= y1; yy++) {          /* word by word: only differing bits */
            int w;
            for (w = x0 >> 4; w <= (x1 >> 4); w++) {
                long o = (long)yy * (SW / 8) + w * 2;
                UWORD d = 0;
                int p, bb;
                for (p = 0; p < 4; p++)
                    d |= (UWORD)(*(UWORD *)(sbuf[back] + p * PLSZ + o) ^ *(UWORD *)(ref + p * PLSZ + o));
                for (bb = 0; d && bb < 16; bb++) {
                    int vc, dx, dy, edge = 0, near2 = 0;
                    if (!(d & (0x8000 >> bb))) continue;
                    xx = w * 16 + bb;
                    vc = pix_at(ref, xx, yy);
                    dp++;
                    for (dy = -1; dy <= 1 && !near2; dy++)       /* within 2 px of a CPU edge */
                        for (dx = -2; dx <= 2; dx++) {
                            int nx = xx + dx, ny = yy + dy;
                            if (nx < 0 || ny < 0 || nx >= SW || ny >= SH) continue;
                            if (pix_at(ref, nx, ny) != vc) { near2 = 1; break; }
                        }
                    edge = near2;
                    for (dy = -1; dy <= 1 && !edge; dy++)         /* within the edge's run */
                        for (dx = -win; dx <= win; dx++) {
                            int nx = xx + dx, ny = yy + dy;
                            if (nx < 0 || ny < 0 || nx >= SW || ny >= SH) continue;
                            if (pix_at(ref, nx, ny) != vc) { edge = 1; break; }
                        }
                    if (!edge) {
                        if (interior < 6)
                            pr("  interior diff at (%ld,%ld): CPU pen %ld, blitter pen %ld; triangle (%ld,%ld) (%ld,%ld) (%ld,%ld)\n",
                               (long)xx, (long)yy, (long)vc, (long)pix_at(sbuf[back], xx, yy), (long)x[0], (long)y[0],
                               (long)x[1], (long)y[1], (long)x[2], (long)y[2]);
                        interior++;
                    }
                    if (!near2) wide++;
                }
            }
        }
        diffpix += dp;
        if (dp > maxpix) maxpix = dp;
    }
    pr("  declined by blit_quad (one row): %ld\n", declined);
    pr("  blitter, repeat first/mid/last vs repeat top: %ld / %ld / %ld triangles differ\n",
       ndiffrule[0], ndiffrule[1], ndiffrule[2]);
    pr("  blitter (top) vs CPU (top): %ld pixels differ in all, at most %ld in one triangle; %ld of them more than 2 px\n"
       "    from a CPU edge but within the shallowest edge's horizontal run (Bresenham vs DDA), %ld farther (interior)\n",
       diffpix, maxpix, wide - interior, interior);
    pr("  checksum blitter %x, CPU %x\n", cs, csc);
    pr("R report n=%ld declined=%ld rule0=%ld rule1=%ld rule2=%ld diffpix=%ld maxpix=%ld wide=%ld interior=%ld cs=%x csc=%x\n",
       (long)nt, declined, ndiffrule[0], ndiffrule[1], ndiffrule[2], diffpix, maxpix, wide, interior, cs, csc);
    pr("blitter triangle check: %s\n",
       (!ndiffrule[0] && !ndiffrule[1] && !ndiffrule[2] && !interior) ? "PASS" : "FAIL");
    FreeMem(ref, 4 * PLSZ);
    return 1;
}

/* ---------------------------------------------------------------- main */
int main(int argc, char **argv)
{
    int rc = 0;
    char m = argc > 1 ? (char)(argv[1][0] & ~0x20) : 0;
    if (!libs_open()) { libs_close(); return 20; }
    if (m == 'B') rc = bench();
    else if (m == 'S') rc = scene();
    else if (m == 'R') rc = report();
    else if (m == 'D') {
        char fn[40] = "Work:atl-";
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
        Write(Output(), (APTR)"usage: atlcost BENCH|SCENE|REPORT|DONE\n", 39);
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

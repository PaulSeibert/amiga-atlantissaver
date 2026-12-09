/* test_kasm.c - the 68000 kernels (ATL_ASM: src/k_xform.s, k_deform.s, k_cull.s, and the x/y entry of
 * src/asm/k_blittri.s) against the C references, under vamos (tests/run_kasm_test.sh). Every case runs
 * through the renderer's own dispatchers twice, k_asm = 1 and k_asm = 0, and compares the outputs bit for
 * bit: random matrices, translations, focal lengths, xshift, vertices (typical and extreme), group offsets
 * on every mesh and LOD, screen points and lights for the cull, and triangles on the software blitter.
 *   test_kasm [XFORM_CASES [MESH_CASES [TRIANGLES]]]       exit 0 = PASS, 10 = FAIL
 * Built with -DKSTUB (kernels that do nothing) it must FAIL: the red run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "render.h"
#include "kernels.h"
#include "blitcfg.h"
#include "../spike/tests/ksim.h"

_Static_assert(offsetof(MeshLod, verts) == 10 && offsetof(MeshLod, polys) == 14 && offsetof(MeshLod, groups) == 18 &&
               offsetof(MeshLod, gv) == 22, "MeshLod layout of k_deform.s / k_cull.s");
_Static_assert(sizeof(MeshPoly) == 16 && offsetof(MeshPoly, nx) == 10 && sizeof(MeshGroup) == 8 &&
               offsetof(MeshGroup, first) == 4, "MeshPoly / MeshGroup layout");
_Static_assert(offsetof(XformCfg, tx) == 18 && offsetof(XformCfg, focal) == 24 && offsetof(XformCfg, xshift) == 30,
               "XformCfg layout of k_xform.s");
_Static_assert(offsetof(Proj, sy) == offsetof(Proj, sx) + 2 * MESH_MAXV &&
               offsetof(Proj, sz) == offsetof(Proj, sx) + 4 * MESH_MAXV, "Proj arrays follow each other");

static ULONG rs = 0x7A3B9C1DUL;
static ULONG rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static long rr(long a, long b) { return a + (long)(rnd() % (ULONG)(b - a + 1)); }
static short any16(void)
{
    static const short ex[6] = {-32768, 32767, 0, -1, 1, 16384};
    ULONG k = rnd() & 7;
    return k == 0 ? ex[rnd() % 6] : k < 5 ? (short)rr(-9000, 9000) : (short)rnd();
}

static Proj p1, p2;

static int test_xform(long ncases)
{
    long c, bad = 0, nv = 0;
    for (c = 0; c < ncases; c++) {
        XformCfg x;
        int n = (int)rr(1, MESH_MAXV), i, j;
        for (i = 0; i < 3; i++)
            for (j = 0; j < 3; j++)
                x.m[i][j] = (rnd() & 3) ? (short)rr(-16384, 16384) : any16();
        x.tx = any16(); x.ty = any16();
        x.tz = (rnd() & 3) ? (short)rr(1, 32000) : any16();
        x.focal = (rnd() & 1) ? 275 : (rnd() & 1) ? 220 : (short)rr(16, 2000);
        x.cx = (rnd() & 1) ? 160 : any16(); x.cy = (rnd() & 1) ? 100 : any16();
        x.xshift = (short)(rnd() & 1);
        for (i = 0; i < n; i++)
            for (j = 0; j < 3; j++)
                p1.pts[i][j] = (rnd() & 1) ? (short)rr(-6000, 6000) : any16();
        memset(p1.sx, 0x55, sizeof p1.sx * 3); memset(p2.sx, 0xAA, sizeof p2.sx * 3);
        k_asm = 1; k_xform(&x, (const short (*)[3])p1.pts, n, p1.sx, p1.sy, p1.sz);
        k_asm = 0; k_xform(&x, (const short (*)[3])p1.pts, n, p2.sx, p2.sy, p2.sz);
        nv += n;
        if (memcmp(p1.sx, p2.sx, n * 2) || memcmp(p1.sy, p2.sy, n * 2) || memcmp(p1.sz, p2.sz, n * 2)) {
            if (bad < 4)
                for (i = 0; i < n; i++)
                    if (p1.sx[i] != p2.sx[i] || p1.sy[i] != p2.sy[i] || p1.sz[i] != p2.sz[i]) {
                        printf("  xform diff case %ld v%d (%d %d %d) focal %d tz %d: asm %d %d %d C %d %d %d\n", c, i,
                               p1.pts[i][0], p1.pts[i][1], p1.pts[i][2], x.focal, x.tz, p1.sx[i], p1.sy[i], p1.sz[i],
                               p2.sx[i], p2.sy[i], p2.sz[i]);
                        break;
                    }
            bad++;
        }
    }
    k_asm = 1;
    printf("k_xform: %ld calls, %ld vertices: %ld calls differ\n", ncases, nv, bad);
    return bad != 0;
}

static int test_mesh(long ncases)
{
    static short o1[MESH_MAXV][3], o2[MESH_MAXV][3], goff[MESH_MAXG];
    static LONG k1[MESH_MAXP], k2[MESH_MAXP];
    static UWORD i1[MESH_MAXP], i2[MESH_MAXP];
    static UBYTE penmap[16];
    long c, bad_d = 0, bad_c = 0, npoly = 0, nvis = 0;
    for (c = 0; c < ncases; c++) {
        const MeshLod *lod = &mesh_lods[rnd() % MESH_NKIND][rnd() % MESH_NLOD];
        short l[3];
        int g, i, n1, n2, far = (int)(rnd() & 1);
        for (g = 0; g < lod->ngroups; g++)
            goff[g] = (rnd() & 3) ? (short)rr(-400, 400) : (rnd() & 1) ? 0 : any16();
        memset(o1, 1, sizeof o1); memset(o2, 2, sizeof o2);
        k_asm = 1; k_deform(lod, goff, o1);
        k_asm = 0; k_deform(lod, goff, o2);
        if (memcmp(o1, o2, lod->nverts * 6)) bad_d++;
        for (i = 0; i < lod->nverts; i++) {
            int wide = (rnd() & 7) == 0;
            p1.sx[i] = wide ? any16() : (short)rr(-200, 520);
            p1.sy[i] = wide ? any16() : (short)rr(-150, 350);
            p1.sz[i] = (rnd() & 7) ? (short)rr(552, 32000) : any16();
        }
        for (i = 0; i < 3; i++) l[i] = (short)rr(-16384, 16384);
        for (i = 0; i < 16; i++) penmap[i] = (UBYTE)rnd();
        k_asm = 1; n1 = k_cull(lod, p1.sx, p1.sy, p1.sz, l, far, penmap, k1, i1);
        k_asm = 0; n2 = k_cull(lod, p1.sx, p1.sy, p1.sz, l, far, penmap, k2, i2);
        npoly += lod->npolys; nvis += n2;
        if (n1 != n2 || memcmp(k1, k2, n2 * 4) || memcmp(i1, i2, n2 * 2)) {
            if (bad_c < 4) printf("  cull diff case %ld: n %d vs %d\n", c, n1, n2);
            bad_c++;
        }
    }
    k_asm = 1;
    printf("k_deform: %ld calls: %ld differ; k_cull: %ld polygons (%ld front faces): %ld calls differ\n",
           ncases, bad_d, npoly, nvis, bad_c);
    return bad_d || bad_c;
}

/* the x/y entry of k_blit_tri against its pointer entry, on the software blitter (spike/tests/ksim.c) */
int k_blit_tri(const short *p0 __asm("a0"), const short *p1 __asm("a1"), const short *p2 __asm("a2"),
               const ULONG *pen __asm("a3"));
int k_blit_tri_xy(const short *x __asm("a0"), const short *y __asm("a1"), const ULONG *pen __asm("a3"));
void k_blit_init(const BlitCfg *cfg __asm("a0"));
void k_blit_begin(void);

static int test_blit(long ntri)
{
    static UBYTE pa[4][8000], pb[4][8000], scr[8040], pat[8040], dum[4];
    static UWORD rowt[201];
    static BlitCfg ca, cb;
    static const ULONG rec[4] = {0x0BFAUL << 16, 0x0B0AUL << 16, 0x0BFAUL << 16, 0x0FCAUL << 16};
    long t, bad = 0, ret = 0, e0 = ksim_errors;
    int p, i;
    ksim_reset_ranges();
    for (p = 0; p < 4; p++) { ksim_range(pa[p], 8000); ksim_range(pb[p], 8000); }
    ksim_range(scr, 8040); ksim_range(pat, 8040); ksim_range(dum, 4);
    for (i = 0; i <= 200; i++) {
        int x;
        rowt[i] = (UWORD)(i * 40);
        for (x = 0; x < 20; x++) ((UWORD *)(pat + i * 40))[x] = (i & 1) ? 0x5555 : 0xAAAA;
    }
    memset(&ca, 0, sizeof ca);
    ca.scratch = scr; ca.pattern = pat; ca.dummy = dum; ca.custom = (UBYTE *)ksim_regs; ca.rowtab = rowt;
    ca.bpr = 40; ca.w = 320; ca.h = 200; ca.depth = 4;
    cb = ca;
    for (p = 0; p < 4; p++) { ca.planes[p] = pa[p]; cb.planes[p] = pb[p]; }
    for (t = 0; t < ntri; t++) {
        short x[3], y[3], v[3][2];
        int r1, r2, s = (int)(rnd() & 3) == 0 ? 120 : 30, cx = (int)rr(0, 319), cy = (int)rr(1, 199);
        for (i = 0; i < 3; i++) {
            x[i] = (short)(cx + rr(-s, s)); y[i] = (short)(cy + rr(-s, s));
            v[i][0] = x[i]; v[i][1] = y[i];
        }
        ksim_scramble(rnd()); k_blit_init(&ca); k_blit_begin();
        r1 = k_blit_tri(v[0], v[1], v[2], rec);
        ksim_scramble(rnd()); k_blit_init(&cb); k_blit_begin();
        r2 = k_blit_tri_xy(x, y, rec);
        if (r1 != r2) ret++;
        for (p = 0; p < 4; p++) if (memcmp(pa[p], pb[p], 8000)) { bad++; memcpy(pb[p], pa[p], 8000); }
    }
    printf("k_blit_tri_xy vs k_blit_tri (software blitter): %ld triangles: %ld plane differences, %ld return codes differ, "
           "simulator errors %ld\n", ntri, bad, ret, ksim_errors - e0);
    return bad || ret || ksim_errors != e0;
}

int main(int argc, char **argv)
{
    long nx = argc > 1 ? atol(argv[1]) : 3000, nm = argc > 2 ? atol(argv[2]) : 3000, nt = argc > 3 ? atol(argv[3]) : 1000;
    int rc = 0;
    printf("test_kasm: 68000 kernels against the C references%s\n",
#ifdef KSTUB
           " -- STUB BUILD, must fail"
#else
           ""
#endif
    );
    rc |= test_xform(nx);
    rc |= test_mesh(nm);
    rc |= test_blit(nt);
    printf(rc ? "kasm test FAIL\n" : "kasm test PASS\n");
    return rc ? 10 : 0;
}

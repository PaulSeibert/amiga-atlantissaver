/* Host test of the kernel contract (src/kernels.h): k_xform, k_deform and k_fill_tri / k_fill_quad
 * against independent references. The same file, built with an assembly kernel and run under vamos
 * (tests/run_kernel_test.sh), proves a replacement bit for bit: set ATL_ASM_* and link the assembly.
 * Build (host): gcc -DHOSTBUILD -Isrc tests/test_kernels.c src/kernels_c.c src/fillref.c src/fixmath.c
 *   build/sintab.c build/atantab.c build/meshes.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernels.h"
#include "fixmath.h"
#include "fillref.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; if (bad < 25) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static unsigned rs = 1;
static unsigned rnd(void) { rs = rs * 1103515245u + 12345u; return rs >> 8; }
static int rr(int a, int b) { return a + (int)(rnd() % (unsigned)(b - a + 1)); }

/* ------------------------------------------------------------------ k_xform */
static void test_xform_exact(void)
{
    XformCfg c;
    short v[2][3] = {{1600, 0, 0}, {-1600, 3200, 800}}, sx[2], sy[2], sz[2];
    memset(&c, 0, sizeof c);
    c.m[0][0] = c.m[1][1] = c.m[2][2] = 16384;
    c.tz = 1000; c.focal = 275; c.cx = 160; c.cy = 100;
    k_xform(&c, (const short (*)[3])v, 2, sx, sy, sz);
    /* X = (1600 * 16384 + 2^17) >> 18 = 100 (floor of 100.5); Z = tz; qs = (275 << 16) / 1000 = 18022;
       px = (100 * 18022 + 32768) >> 16 = 27 (27.9988) */
    CHECK(sx[0] == 187 && sy[0] == 100 && sz[0] == 1000, "vertex 0: %d %d %d", sx[0], sy[0], sz[0]);
    /* v1: X = -100 (floor of -99.5), Y = 200, Z = 1000 + 50; qs = 18022400 / 1050 = 17164 */
    CHECK(sz[1] == 1050, "vertex 1 depth %d", sz[1]);
    CHECK(sx[1] == 160 + (((-100) * 17164 + 32768) >> 16), "vertex 1 x %d", sx[1]);
    CHECK(sy[1] == 100 - ((200 * 17164 + 32768) >> 16), "vertex 1 y %d", sy[1]);
    c.xshift = 1;
    k_xform(&c, (const short (*)[3])v, 1, sx, sy, sz);
    CHECK(sx[0] == 160 + 54, "xshift doubles the horizontal offset: %d", sx[0]);
    c.tz = 5;                                              /* guards the divide: Z is clamped to 2 * focal + 2 */
    k_xform(&c, (const short (*)[3])v, 1, sx, sy, sz);
    CHECK(sz[0] == 552, "depth clamp %d", sz[0]);
}

static void rotmat(double r[3][3], int axis, double ang)
{
    int a = (axis + 1) % 3, b = (axis + 2) % 3, i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) r[i][j] = 0;
    r[axis][axis] = 1; r[a][a] = cos(ang); r[a][b] = -sin(ang); r[b][a] = sin(ang); r[b][b] = cos(ang);
}

static void test_xform_float(void)
{
    long n = 0;
    double worst = 0, worstz = 0;
    for (int it = 0; it < 4000; it++) {
        double r1[3][3], r2[3][3], m[3][3];
        XformCfg c;
        short v[16][3], sx[16], sy[16], sz[16];
        int i, j, k, nv = rr(1, 16);
        rotmat(r1, 1, rr(0, 1023) * 2 * M_PI / 1024); rotmat(r2, 0, rr(0, 1023) * 2 * M_PI / 1024);
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) {
            m[i][j] = 0;
            for (k = 0; k < 3; k++) m[i][j] += r1[i][k] * r2[k][j];
            c.m[i][j] = (short)lrint(m[i][j] * 16384);
        }
        c.tx = (short)rr(-1500, 1500); c.ty = (short)rr(-900, 900); c.tz = (short)rr(2000, 30000);
        c.focal = 275; c.cx = 160; c.cy = 100; c.xshift = 0;
        for (i = 0; i < nv; i++) for (j = 0; j < 3; j++) v[i][j] = (short)rr(-6000, 6000);
        k_xform(&c, (const short (*)[3])v, nv, sx, sy, sz);
        for (i = 0; i < nv; i++) {
            double p[3], e;
            for (j = 0; j < 3; j++) {
                p[j] = 0;
                for (k = 0; k < 3; k++) p[j] += c.m[j][k] / 16384.0 * v[i][k];
                p[j] /= 16.0;
            }
            p[0] += c.tx; p[1] += c.ty; p[2] += c.tz;
            e = fabs(sz[i] - p[2]);
            if (e > worstz) worstz = e;
            CHECK(e <= 1.0, "depth %d vs %.2f", sz[i], p[2]);
            e = fabs(sx[i] - (160 + 275.0 * p[0] / p[2]));
            if (e > worst) worst = e;
            CHECK(e <= 1.0, "sx %d vs %.2f (iter %d vertex %d)", sx[i], 160 + 275.0 * p[0] / p[2], it, i);
            e = fabs(sy[i] - (100 - 275.0 * p[1] / p[2]));
            if (e > worst) worst = e;
            CHECK(e <= 1.0, "sy %d vs %.2f", sy[i], 100 - 275.0 * p[1] / p[2]);
            n++;
        }
    }
    printf("k_xform: %ld vertices vs float, worst pixel error %.3f, worst depth error %.3f units\n", n, worst, worstz);
}

/* ------------------------------------------------------------------ k_deform */
static void test_deform(void)
{
    static short out[MESH_MAXV][3], goff[MESH_MAXG];
    long checked = 0;
    for (int kind = 0; kind < MESH_NKIND; kind++)
        for (int lod = 0; lod < MESH_NLOD; lod++) {
            const MeshLod *m = &mesh_lods[kind][lod];
            short want[MESH_MAXV][3];
            CHECK(m->nverts <= MESH_MAXV && m->npolys <= MESH_MAXP && m->ngroups <= MESH_MAXG,
                  "mesh %d/%d exceeds the MESH_MAX* limits: %d %d %d", kind, lod, m->nverts, m->npolys, m->ngroups);
            for (int rep = 0; rep < 20; rep++) {
                int g, i, j;
                for (g = 0; g < m->ngroups; g++) goff[g] = rep ? (short)rr(-3000, 3000) : 0;
                for (i = 0; i < m->nverts; i++) {
                    want[i][0] = m->verts[i].x; want[i][1] = m->verts[i].y; want[i][2] = m->verts[i].z;
                }
                for (g = 0; g < m->ngroups; g++)             /* independent: scan every group's vertex list */
                    for (j = 0; j < m->groups[g].count; j++)
                        want[m->gv[m->groups[g].first + j]][m->groups[g].axis] += goff[g];
                memset(out, 0x55, sizeof out);
                k_deform(m, goff, out);
                CHECK(memcmp(out, want, (size_t)m->nverts * 6) == 0, "deform mismatch kind %d lod %d rep %d", kind, lod, rep);
                checked++;
            }
        }
    printf("k_deform: %ld meshes x offsets compared with a naive reference\n", checked);
}

/* ------------------------------------------------------------------ fills */
#define W 320
#define H 200
#define BPR 40
static UBYTE bufa[4][BPR * H], bufb[4][BPR * H];
static UBYTE *pa[4], *pb[4];

static int same(void)
{
    return memcmp(bufa, bufb, sizeof bufa) == 0;
}

static void test_fill(void)
{
    UWORD pwv[2][4];
    int i, tris = 0, quads = 0, diffs = 0;
    for (i = 0; i < 4; i++) { pa[i] = bufa[i]; pb[i] = bufb[i]; }
    for (int pen = 1; pen <= 8; pen++) k_fill_pen(pen, pen, pen < 8 ? pen + 1 : 1);
    for (int it = 0; it < 20000; it++) {
        short x[4], y[4];
        int pen = rr(1, 8), k, wide = (it & 3) == 0;
        for (k = 0; k < 4; k++) {
            x[k] = (short)(wide ? rr(-80, 400) : rr(10, 300));
            y[k] = (short)(wide ? rr(-60, 260) : rr(5, 190));
        }
        fr_setup(pb, BPR, W, H, 4);                         /* the reference draws into bufb ... */
        fr_pens(pwv, pen, pen < 8 ? pen + 1 : 1);
        if (it & 1) fr_tri(x, y, &pwv[0][0]); else fr_quad(x, y, &pwv[0][0]);
        k_fill_open(pa, BPR, W, H, 4, 0);                   /* ... the kernel into bufa */
        if (it & 1) { k_fill_tri(x, y, pen); tris++; }      /* triangle: top vertex repeated vs plain triangle */
        else { k_fill_quad(x, y, pen); quads++; }
        if (!same()) {
            diffs++;
            CHECK(0, "fill differs (iteration %d, %s pen %d)", it, (it & 1) ? "triangle" : "quad", pen);
        }
        if (it % 50 == 49) { memset(bufa, 0, sizeof bufa); memset(bufb, 0, sizeof bufb); }
    }
    printf("fills: %d triangles, %d quads vs the reference, %d different\n", tris, quads, diffs);
}

int main(void)
{
    test_xform_exact();
    test_xform_float();
    test_deform();
    test_fill();
    printf(bad ? "kernel test FAIL (%d)\n" : "kernel test PASS\n", bad);
    return bad != 0;
}

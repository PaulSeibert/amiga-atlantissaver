/* scene.c - M0 spike: synthetic fish meshes and the per-frame pipeline pieces (see scene.h).
 * The arithmetic follows SPEC 5.1 / Rubik render.c: 2.14 matrices, muls.w products (16 x 16),
 * one divs.w per vertex for the perspective, a 1024-entry sine table. */
#include <exec/types.h>
#include "scene.h"

extern const short sintab[1024];
#define ONE 16384
#define DIST 4096               /* camera distance in object units */
#define FOCAL 256               /* qs = FOCAL * 16384 / (DIST - z): 1024 at z = 0 => 16 units/px */
#define CX 160
#define CY 100

short M[3][3];

static short isin(int a) { return sintab[a & 1023]; }
static short icos(int a) { return sintab[(a + 256) & 1023]; }

void rotmat(short r[3][3], int axis, int ang)
{
    short c = icos(ang), s = isin(ang);
    int i, j, a = (axis + 1) % 3, b = (axis + 2) % 3;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            r[i][j] = 0;
    r[axis][axis] = ONE;
    r[a][a] = c; r[a][b] = (short)-s;
    r[b][a] = s; r[b][b] = c;
}

void mmul(short o[3][3], short a[3][3], short b[3][3])
{
    short t[3][3];
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            t[i][j] = (short)((((long)a[i][0] * b[0][j]) + ((long)a[i][1] * b[1][j]) +
                               ((long)a[i][2] * b[2][j])) >> 14);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            o[i][j] = t[i][j];
}

static inline short div_q(long n, short d)      /* 32/16 -> 16: one divs.w */
{
#ifdef __m68k__
    __asm__("divs %2,%0" : "=d"(n) : "0"(n), "dmi"(d));
    return (short)n;
#else                                           /* host check (spike/tests/scene_host.c) */
    return (short)(n / d);
#endif
}

/* 9 muls.w for the rotation, one divs.w and 2 muls.w for the projection, as Rubik */
void xform_project(const short (*v)[3], int n, short tx, short ty, short tz,
                   short *sx, short *sy, short *sz)
{
    short m00 = M[0][0], m01 = M[0][1], m02 = M[0][2];
    short m10 = M[1][0], m11 = M[1][1], m12 = M[1][2];
    short m20 = M[2][0], m21 = M[2][1], m22 = M[2][2];
    int i;
    for (i = 0; i < n; i++) {
        short a = v[i][0], b = v[i][1], c = v[i][2];
        short X = (short)(((long)m00 * a + (long)m01 * b + (long)m02 * c) >> 14) + tx;
        short Y = (short)(((long)m10 * a + (long)m11 * b + (long)m12 * c) >> 14) + ty;
        short Z = (short)(((long)m20 * a + (long)m21 * b + (long)m22 * c) >> 14) + tz;
        short qs = div_q((long)FOCAL << 14, (short)(DIST - Z));
        sx[i] = (short)(CX + (((long)X * qs) >> 14));
        sy[i] = (short)(CY - (((long)Y * qs) >> 14));
        sz[i] = Z;
    }
}

/* the swim wave: per group one sine lookup and one or two muls.w, then an add per vertex */
void deform(const Mesh *m, short (*out)[3], int phase, int thrash)
{
    short ox[8], oy[8];
    int g, i, n = m->nbody;
    for (g = 0; g < m->ngrp; g++) {
        short s = sintab[(phase + m->ph[g]) & 1023];
        short ay = (short)(((long)m->ampy[g] * thrash) >> 8);
        oy[g] = (short)(((long)ay * s) >> 14);
        if (m->xy) {
            short ax = (short)(((long)m->ampx[g] * thrash) >> 8);
            ox[g] = (short)(((long)ax * s) >> 14);
        }
    }
    if (m->xy)
        for (i = 0; i < n; i++) {
            int gg = m->grp[i];
            out[i][0] = (short)(m->v[i][0] + ox[gg]);
            out[i][1] = (short)(m->v[i][1] + oy[gg]);
            out[i][2] = m->v[i][2];
        }
    else
        for (i = 0; i < n; i++) {
            out[i][0] = m->v[i][0];
            out[i][1] = (short)(m->v[i][1] + oy[m->grp[i]]);
            out[i][2] = m->v[i][2];
        }
    for (; i < m->nv; i++) {                    /* rigid (pad) vertices: copied */
        out[i][0] = m->v[i][0]; out[i][1] = m->v[i][1]; out[i][2] = m->v[i][2];
    }
}

const UBYTE shade_pen[17] = {1, 1, 1, 1, 1, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 7, 8};

/* back-face cull in screen space (2 muls.w), depth key, light (3 muls.w) -> pen */
int cull_shade(const Mesh *m, const short *sx, const short *sy, const short *sz,
               const short *lobj, short *vt, short *vk, UBYTE *vp)
{
    int t, n = 0, np = m->np;
    short l0 = lobj[0], l1 = lobj[1], l2 = lobj[2];
    for (t = 0; t < np; t++) {
        int a = m->tri[t][0], b = m->tri[t][1], c = m->tri[t][2];
        short ax = sx[a], ay = sy[a];
        long cr = (long)(short)(sx[b] - ax) * (short)(sy[c] - ay) -
                  (long)(short)(sy[b] - ay) * (short)(sx[c] - ax);
        long d;
        if (cr >= 0)
            continue;
        vk[n] = (short)(sz[a] + sz[b] + sz[c]);
        d = ((long)m->nrm[t][0] * l0 + (long)m->nrm[t][1] * l1 + (long)m->nrm[t][2] * l2) >> 14;
        vp[n] = shade_pen[(d + 16384) >> 11];
        vt[n] = (short)t;
        n++;
    }
    return n;
}

/* stable insertion sort, small key (far) first, as Rubik */
void isort(UWORD *order, const short *key, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        int p = i;
        short k = key[i];
        while (p > 0 && key[order[p - 1]] > k) {
            order[p] = order[p - 1];
            p--;
        }
        order[p] = (UWORD)i;
    }
}

/* ---------------------------------------------------------------- meshes */
static long isqrt(long v)
{
    long r = 0, b = 1L << 30;
    if (v <= 0) return 0;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return r;
}

static void add_tri(Mesh *m, int a, int b, int c, int outward)
{
    long ux = m->v[b][0] - m->v[a][0], uy = m->v[b][1] - m->v[a][1], uz = m->v[b][2] - m->v[a][2];
    long wx = m->v[c][0] - m->v[a][0], wy = m->v[c][1] - m->v[a][1], wz = m->v[c][2] - m->v[a][2];
    long nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx, len;
    int t = m->np;
    if (outward) {             /* convex body around the origin: the normal points away from it */
        long px = m->v[a][0] + m->v[b][0] + m->v[c][0], py = m->v[a][1] + m->v[b][1] + m->v[c][1];
        long pz = m->v[a][2] + m->v[b][2] + m->v[c][2];
        if ((nx >> 4) * (px >> 2) + (ny >> 4) * (py >> 2) + (nz >> 4) * (pz >> 2) < 0) {
            int s = b; b = c; c = s;
            nx = -nx; ny = -ny; nz = -nz;
        }
    }
    while (nx > 30000 || nx < -30000 || ny > 30000 || ny < -30000 || nz > 30000 || nz < -30000) {
        nx >>= 1; ny >>= 1; nz >>= 1;
    }
    len = isqrt(nx * nx + ny * ny + nz * nz);
    if (len == 0) len = 1;
    m->tri[t][0] = (UBYTE)a; m->tri[t][1] = (UBYTE)b; m->tri[t][2] = (UBYTE)c;
    m->nrm[t][0] = (short)(nx * ONE / len);
    m->nrm[t][1] = (short)(ny * ONE / len);
    m->nrm[t][2] = (short)(nz * ONE / len);
    m->np++;
}

/* kind 0 = shark (4 groups, x + y), 1 = whale / dolphin (8 groups, y only) */
void mesh_fish(Mesh *m, int nring, int nseg, int fins, int vtarget, int len, int rad, int kind)
{
    int s, i, k, nose, tail, ring0 = 0;
    m->nv = 0; m->np = 0;
    m->ngrp = kind ? 8 : 4;
    m->xy = !kind;
    for (k = 0; k < 8; k++) {           /* tail moves most; phases spread along the body */
        m->ampy[k] = (short)(kind ? 6 + k * 8 : 2 + k * 6);
        m->ampx[k] = (short)(kind ? 0 : 6 + k * 14);
        m->ph[k] = (short)(k * (kind ? 30 : 64));
    }
    for (s = 0; s < nseg; s++) {
        int z = len / 2 - (s + 1) * len / (nseg + 1);
        int r = (int)(((long)rad * isin((s + 1) * 512 / (nseg + 1))) >> 14);
        for (i = 0; i < nring; i++) {
            int a = i * 1024 / nring;
            m->v[m->nv][0] = (short)(((long)r * icos(a)) >> 14);
            m->v[m->nv][1] = (short)((((long)r * isin(a)) >> 14) * 4 / 5);
            m->v[m->nv][2] = (short)z;
            m->grp[m->nv] = (UBYTE)(s * m->ngrp / nseg);
            m->nv++;
        }
    }
    nose = m->nv;
    m->v[nose][0] = 0; m->v[nose][1] = 0; m->v[nose][2] = (short)(len / 2); m->grp[nose] = 0; m->nv++;
    tail = m->nv;
    m->v[tail][0] = 0; m->v[tail][1] = 0; m->v[tail][2] = (short)(-len / 2);
    m->grp[tail] = (UBYTE)(m->ngrp - 1); m->nv++;
#define RV(s_, i_) (ring0 + (s_) * nring + ((i_) % nring))
    for (s = 0; s + 1 < nseg; s++)
        for (i = 0; i < nring; i++) {
            add_tri(m, RV(s, i), RV(s, i + 1), RV(s + 1, i + 1), 1);
            add_tri(m, RV(s, i), RV(s + 1, i + 1), RV(s + 1, i), 1);
        }
    for (i = 0; i < nring; i++) {
        add_tri(m, nose, RV(0, i + 1), RV(0, i), 1);
        add_tri(m, tail, RV(nseg - 1, i), RV(nseg - 1, i + 1), 1);
    }
    for (k = 0; k < fins; k++) {        /* one-sided fins: a body vertex and two new ones */
        int sg = (k + 1) * nseg / (fins + 1), b, t, r2;
        if (sg >= nseg) sg = nseg - 1;
        b = RV(sg, (k * 3 + nring / 4) % nring);
        t = m->nv;
        m->v[t][0] = (short)(m->v[b][0] * 2); m->v[t][1] = (short)(m->v[b][1] * 2 + rad / 3);
        m->v[t][2] = (short)(m->v[b][2] - len / (2 * (nseg + 1)));
        m->grp[t] = m->grp[b]; m->nv++;
        r2 = m->nv;
        m->v[r2][0] = m->v[b][0]; m->v[r2][1] = m->v[b][1];
        m->v[r2][2] = (short)(m->v[b][2] - len / (nseg + 1));
        m->grp[r2] = m->grp[b]; m->nv++;
        add_tri(m, b, t, r2, 0);
    }
#undef RV
    m->nbody = m->nv;
    for (i = 0; m->nv < vtarget && m->nv < MAXCV; i++) {   /* pad: transformed, never drawn */
        m->v[m->nv][0] = (short)(m->v[i % m->nbody][0] + 3);
        m->v[m->nv][1] = m->v[i % m->nbody][1];
        m->v[m->nv][2] = m->v[i % m->nbody][2];
        m->nv++;
    }
}

/* P = 2 * nring * nseg + fins: the largest ring count from 3 to 10 that fits, then fins */
int mesh_for(Mesh *m, int polys, int verts, int len, int rad, int kind)
{
    int nring, nseg, best_r = 3, best_s = 1, best_f = 1 << 30;
    for (nring = 3; nring <= 10; nring++)
        for (nseg = 2; nseg <= 25; nseg++) {
            int f = polys - 2 * nring * nseg;
            if (f < 0 || f > 8) continue;
            if (f < best_f || (f == best_f && nring > best_r)) { best_f = f; best_r = nring; best_s = nseg; }
        }
    if (best_f == 1 << 30) return 0;
    mesh_fish(m, best_r, best_s, best_f, verts, len, rad, kind);
    return 1;
}

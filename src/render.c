/* render.c - see render.h. Camera: X right, Y up, depth forward = x_fish - z (tools/ref_model.py
 * "camera and projection"); the object -> camera matrix is Ry(-psi) Rx(theta) Rz(-phi) Rx(pitch) with
 * rows (X, Y, -Z), the translation (y, z, x) in camera units of 16 tank units. */
#include "render.h"

#define FOCAL 275
#define NEAR_MARGIN 8800L      /* tank units: the nearest part of a creature must be this far in front */
#define DEPTH_MAX 520000L
#define LOD_FAR_PX 20
#define FAR_CUE 140000L        /* creatures deeper than this use the darker pens */

void render_default_cfg(RenderCfg *c, int xshift)
{
    int i;
    c->focal = FOCAL; c->cx = 160; c->cy = 100; c->xshift = (short)xshift;
    c->lod = -1;
    for (i = 0; i < NFISH; i++)
        c->shown[i] = 0;
    c->shown[F_SHARK0] = c->shown[F_DOLPHIN] = c->shown[F_MOM] = 1;
    for (i = 0; i < 16; i++)
        c->penmap[i] = (UBYTE)i;
}

/* ---- rotations in 2.14 ------------------------------------------------------------------------- */
typedef short Mat[3][3];

static void rot(Mat r, int axis, LONG ang)
{
    short c = cos_a(ang), s = sin_a(ang);
    int a = (axis + 1) % 3, b = (axis + 2) % 3, i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            r[i][j] = 0;
    r[axis][axis] = 16384;
    r[a][a] = c; r[a][b] = (short)-s;
    r[b][a] = s; r[b][b] = c;
}

static void mmul(Mat o, const Mat a, const Mat b)
{
    Mat t;
    int i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            t[i][j] = (short)(((LONG)a[i][0] * b[0][j] + (LONG)a[i][1] * b[1][j] + (LONG)a[i][2] * b[2][j] + 8192) >> 14);
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            o[i][j] = t[i][j];
}

static int visible(const Fish *f, const MeshLod *l0)
{
    LONG x = f->x >> 8, y = f->y >> 8, z = f->z >> 8, rad = l0->radius + 1;
    if (y < 0) y = -y;
    if (z < 0) z = -z;
    if (x - rad < NEAR_MARGIN || x > DEPTH_MAX)
        return 0;
    if (y > 2000000L || z > 2000000L)
        return 0;
    return (y - rad) * FOCAL <= x * 160L && (z - rad) * FOCAL <= x * 100L;
}

void render_project(const Fish *f, const RenderCfg *c, Proj *p)
{
    const MeshLod *l0 = &mesh_lods[f->kind][0], *lod;
    LONG x = f->x >> 8;
    short goff[MESH_MAXG];
    Mat a, b, r;
    int i;

    p->visible = 0;
    p->n = 0;
    p->depth = x;
    if (c->lod >= 0)
        p->lod = c->lod;
    else
        p->lod = (short)((LONG)l0->bodylen * FOCAL < (LONG)LOD_FAR_PX * x ? 3 : 2);
    if (!visible(f, l0))
        return;
    lod = &mesh_lods[f->kind][p->lod];

    deform_offsets(f, lod, goff);
    k_deform(lod, goff, p->pts);

    rot(r, 1, -f->psi);
    rot(a, 0, f->theta);  mmul(r, r, a);
    rot(a, 2, -f->phi);   mmul(r, r, a);
    if (f->kind != K_SHARK) {
        rot(b, 0, deform_pitch(f));
        mmul(r, r, b);
    }
    for (i = 0; i < 3; i++) {
        p->xc.m[0][i] = r[0][i];
        p->xc.m[1][i] = r[1][i];
        p->xc.m[2][i] = (short)-r[2][i];
        p->lobj[i] = r[1][i];
    }
    p->xc.tx = (short)((f->y + 2048) >> 12);
    p->xc.ty = (short)((f->z + 2048) >> 12);
    p->xc.tz = (short)((f->x + 2048) >> 12);
    p->xc.focal = c->focal; p->xc.cx = c->cx; p->xc.cy = c->cy; p->xc.xshift = c->xshift;
    k_xform(&p->xc, (const short (*)[3])p->pts, lod->nverts, p->sx, p->sy, p->sz);
    p->n = (short)lod->nverts;
    p->visible = 1;
}

/* ---- cull, shade, sort, fill ------------------------------------------------------------------- */
static short ord[MESH_MAXP];
static LONG key[MESH_MAXP];
static UBYTE ppen[MESH_MAXP];
static short pidx[MESH_MAXP];

/* the pen of a polygon from d = normal . light (2.14, -16384..16384): ambient 0.1 + diffuse */
int render_shade_pen(LONG d, int far_set)
{
    int steps = far_set ? 6 : 8, pen;
    if (d < 0) d = 0;
    pen = far_set ? (int)(((d << 2) + (d << 1)) >> 14) : (int)(d >> 11);   /* d * steps >> 14 without a 32-bit multiply */
    if (pen >= steps) pen = steps - 1;
    return pen + (far_set ? PEN_FAR : PEN_NEAR);
}

static int cull_shade(const MeshLod *lod, const Proj *p, int far_set, const UBYTE *penmap)
{
    int t, n = 0;
    short l0 = p->lobj[0], l1 = p->lobj[1], l2 = p->lobj[2];
    for (t = 0; t < lod->npolys; t++) {
        const MeshPoly *q = &lod->polys[t];
        int a = q->v[0], b = q->v[1], cc = q->v[2], pen;
        LONG cr, d, k;
        cr = (LONG)(short)(p->sx[b] - p->sx[a]) * (short)(p->sy[cc] - p->sy[a]) -
             (LONG)(short)(p->sy[b] - p->sy[a]) * (short)(p->sx[cc] - p->sx[a]);
        if (cr >= 0)
            continue;                                       /* back face (screen winding, y down) */
        k = (LONG)p->sz[a] + p->sz[b] + p->sz[cc];
        if (q->n == 4)
            k = ((k + p->sz[q->v[3]]) * 3) >> 2;           /* comparable with a triangle's sum (k > 0) */
        d = ((LONG)q->nx * l0 + (LONG)q->ny * l1 + (LONG)q->nz * l2) >> 14;
        pen = render_shade_pen(d, far_set);
        key[n] = k;
        ppen[n] = penmap[pen];
        pidx[n] = (short)t;
        n++;
    }
    return n;
}

static void sort_far_first(int n)
{
    int i;
    for (i = 0; i < n; i++) {                               /* stable insertion sort, larger depth first */
        int pp = i;
        LONG k = key[i];
        while (pp > 0 && key[ord[pp - 1]] < k) {
            ord[pp] = ord[pp - 1];
            pp--;
        }
        ord[pp] = (short)i;
    }
}

static int draw_creature(const Fish *f, const RenderCfg *c, RenderStats *st)
{
    static Proj p;
    const MeshLod *lod;
    int n, i;
    render_project(f, c, &p);
    if (!p.visible)
        return 0;
    lod = &mesh_lods[f->kind][p.lod];
    st->creatures++;
    st->polys += lod->npolys;
    st->verts += lod->nverts;
    n = cull_shade(lod, &p, p.depth > FAR_CUE, c->penmap);
    sort_far_first(n);
    for (i = 0; i < n; i++) {
        const MeshPoly *q = &lod->polys[pidx[ord[i]]];
        short x[4], y[4];
        int k, m = q->n;
        for (k = 0; k < m; k++) {
            x[k] = p.sx[q->v[k]];
            y[k] = p.sy[q->v[k]];
        }
        if (m == 3)
            k_fill_tri(x, y, ppen[ord[i]]);
        else
            k_fill_quad(x, y, ppen[ord[i]]);
        st->drawn++;
    }
    return 1;
}

void render_frame(const Sim *s, const RenderCfg *c, RenderStats *st)
{
    int idx[NFISH], n = 0, i, j;
    st->creatures = st->polys = st->drawn = 0;
    st->verts = 0;
    for (i = 0; i < NFISH; i++)
        if (c->shown[i]) {                                  /* far first: sort by the depth of the centre */
            for (j = n; j > 0 && s->f[idx[j - 1]].x < s->f[i].x; j--)
                idx[j] = idx[j - 1];
            idx[j] = i;
            n++;
        }
    for (i = 0; i < n; i++)
        draw_creature(&s->f[idx[i]], c, st);
}

/* ---- palette ----------------------------------------------------------------------------------- */
#define MAT_R 460              /* the original's material (0.46, 0.66, 0.795), per mille: no FPU */
#define MAT_G 660
#define MAT_B 795

static UWORD rgb4(int r, int g, int b)                      /* components 0..255 */
{
    return (UWORD)((((r + 8) / 17) << 8) | (((g + 8) / 17) << 4) | ((b + 8) / 17));
}

UWORD render_band(int i)
{
    /* bottom (0, .025, .09) to top (0, .4, .7), band 0 at the surface */
    int t = (NBANDS - 1 - i) * 256 / (NBANDS - 1);          /* 0 at the surface .. 256 at the bottom */
    int g = (102 * (256 - t) + 6 * t) / 256;
    int b = (179 * (256 - t) + 23 * t) / 256;
    return rgb4(0, g, b);
}

void render_palette(UWORD *p)
{
    int k;
    UWORD w = render_band(NBANDS / 2);
    int wr = (w >> 8) * 17, wg = ((w >> 4) & 15) * 17, wb = (w & 15) * 17;
    p[0] = w;
    for (k = 0; k < 8; k++) {                               /* intensity 0.3 .. 1.0: the original's ambient 0.1 would be
                                                               as dark as the water on a 4-bit palette */
        int i256 = 77 + (179 * k) / 7;
        p[PEN_NEAR + k] = rgb4(MAT_R * i256 / 1000, MAT_G * i256 / 1000, MAT_B * i256 / 1000);
    }
    for (k = 0; k < 6; k++) {                               /* the same steps, a third of the way to the water */
        int i256 = 77 + (179 * k) / 5;
        int r = MAT_R * i256 / 1000, g = MAT_G * i256 / 1000, b = MAT_B * i256 / 1000;
        p[PEN_FAR + k] = rgb4((r + wr) / 2, (g + wg) / 2, (b + wb) / 2);
    }
    p[PEN_TEXT] = 0xFFF;
}

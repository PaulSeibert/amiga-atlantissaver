/* render.c - see render.h. Camera: X right, Y up, depth forward = x_fish - z (tools/ref_model.py
 * "camera and projection"); the object -> camera matrix is Ry(-psi) Rx(theta) Rz(-phi) Rx(pitch) with
 * rows (X, Y, -Z), the translation (y, z, x) in camera units of 16 tank units. */
#include "render.h"
#include "imath.h"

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

/* M5: r = r x (rotation about axis by ang), the same bits as M4's mmul(r, r, rot(axis, ang)) with 6 products instead
   of 27. The rotation's column `axis` is (16384 on the axis, 0, 0), so that column of the product is
   (a * 16384 + 8192) >> 14 = a exactly; each of the two other columns has one zero term, which adds nothing.
   M4 also built every rotation with (axis + 1) % 3, two __modsi3 calls. */
static const UBYTE axis_next[3][2] = {{1, 2}, {2, 0}, {0, 1}};

static void rot_mul(Mat r, int axis, LONG ang)
{
    short c = cos_a(ang), s = sin_a(ang), ns = (short)-s;
    int a = axis_next[axis][0], b = axis_next[axis][1], i;
    for (i = 0; i < 3; i++) {
        short ra = r[i][a], rb = r[i][b];
        r[i][a] = (short)(((LONG)ra * c + (LONG)rb * s + 8192) >> 14);
        r[i][b] = (short)(((LONG)ra * ns + (LONG)rb * c + 8192) >> 14);
    }
}

static void rot(Mat r, int axis, LONG ang)               /* the rotation itself (M4's, without the modulo) */
{
    short c = cos_a(ang), s = sin_a(ang);
    int a = axis_next[axis][0], b = axis_next[axis][1], i, j;
    for (i = 0; i < 3; i++)
        for (j = 0; j < 3; j++)
            r[i][j] = 0;
    r[axis][axis] = 16384;
    r[a][a] = c; r[a][b] = (short)-s;
    r[b][a] = s; r[b][b] = c;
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
    return smul32_16(y - rad, FOCAL) <= smul32_16(x, 160) && smul32_16(z - rad, FOCAL) <= smul32_16(x, 100);
}

void render_project(const Fish *f, const RenderCfg *c, Proj *p)
{
    const MeshLod *l0 = &mesh_lods[f->kind][0], *lod;
    LONG x = f->x >> 8;
    short goff[MESH_MAXG];
    Mat r;
    int i;

    p->visible = 0;
    p->n = 0;
    p->depth = x;
    if (c->lod >= 0)
        p->lod = c->lod;
    else
        p->lod = (short)((LONG)umul32_16(l0->bodylen, FOCAL) < smul32_16(x, LOD_FAR_PX) ? 3 : 2);
    if (!visible(f, l0))
        return;
    lod = &mesh_lods[f->kind][p->lod];

    deform_offsets(f, lod, goff);
    k_deform(lod, goff, p->pts);

    rot(r, 1, -f->psi);
    rot_mul(r, 0, f->theta);
    rot_mul(r, 2, -f->phi);
    if (f->kind != K_SHARK)
        rot_mul(r, 0, deform_pitch(f));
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
static UWORD info[MESH_MAXP];            /* k_cull: fill pen << 8 | polygon index */

/* the pen of a polygon from d = normal . light (2.14, -16384..16384): ambient 0.1 + diffuse */
int render_shade_pen(LONG d, int far_set)
{
    int steps = far_set ? 6 : 8, pen;
    if (d < 0) d = 0;
    pen = far_set ? (int)(((d << 2) + (d << 1)) >> 14) : (int)(d >> 11);   /* d * steps >> 14 without a 32-bit multiply */
    if (pen >= steps) pen = steps - 1;
    return pen + (far_set ? PEN_FAR : PEN_NEAR);
}

/* stable insertion sort, larger depth first. M5: the key moves with its index (skey), so the inner loop compares
   skey[pp - 1] instead of key[ord[pp - 1]]: the same comparisons in the same order, the same permutation as M4. */
static LONG skey[MESH_MAXP];

static void __attribute__((optimize("no-tree-loop-distribute-patterns"))) sort_far_first(int n)
{
    int i;
    for (i = 0; i < n; i++) {
        LONG k = key[i];
        int pp = i;
        while (pp > 0 && skey[pp - 1] < k) {
            skey[pp] = skey[pp - 1];
            ord[pp] = ord[pp - 1];
            pp--;
        }
        skey[pp] = k;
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
    n = k_cull(lod, p.sx, p.sy, p.sz, p.lobj, p.depth > FAR_CUE, c->penmap, key, info);
    sort_far_first(n);
    k_fill_begin();                    /* M5: own the blitter (and wait for the frame's clear) only now, so that the
                                          clear runs while the first creature is projected, culled and sorted */
    for (i = 0; i < n; i++) {
        UWORD in = info[ord[i]];
        const MeshPoly *q = &lod->polys[in & 255];
        short x[4], y[4];
        int k, m = q->n;
        for (k = 0; k < m; k++) {
            x[k] = p.sx[q->v[k]];
            y[k] = p.sy[q->v[k]];
        }
        if (m == 3)
            k_fill_tri(x, y, in >> 8);
        else
            k_fill_quad(x, y, in >> 8);
    }
    st->drawn += n;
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

/* The water: the original's do_gradient, a GL quad from (0, .4, .7) at the top of the screen to (0, .025, .09) at
 * the bottom, colours interpolated per line. A 4-bit DAC has only 6 green and 10 blue steps over that range, so the
 * colour of each line is dithered between two neighbours with a static 4-line ordered pattern (Bayer thresholds
 * 1/8, 5/8, 3/8, 7/8 of the way; nothing moves from frame to frame). SPEC 5.5, M4. Styles (render_water_style):
 *   2 (V39+) the neighbours lie on a path of DAC colours along the ideal line that steps green and blue together
 *     or blue alone (never green alone: a green-only step is a cyan line that stands out), so the hue holds and a
 *     line differs from the next by one DAC step at most;
 *   3 the same path with at most 9 changes, undithered (below graphics V39, see water9);
 *   1 green and blue dithered each on its own (closest average to the ideal, but cyan lines where green steps);
 *   0 M3's ten flat bands of 20 lines (for comparison). */
static const short water_th[4] = {125, 625, 375, 875};      /* per mille of a DAC step */

/* style 2: the path (green, blue) and where each point projects onto the ideal line, in 1/6400 of the screen
   height (u * 16 with u = 2 y + 1): ((g - 6) * -5.625 + (b - 10.5) * -9.15) / (5.625^2 + 9.15^2) * 6400, the path
   chosen greedily as the next point closest to the ideal line (tests/host_render.c checks the result line by line) */
#define WATER_NPATH 10
static const UBYTE water_path[WATER_NPATH][2] = {{6, 10}, {5, 9}, {4, 8}, {4, 7}, {3, 6}, {3, 5}, {2, 4}, {1, 3}, {1, 2}, {0, 1}};
static const short water_pos[WATER_NPATH] = {254, 1073, 1893, 2401, 3220, 3728, 4548, 5367, 5875, 6695};

/* style 3: the same path with at most 9 colour changes, as many as M3's bands. Below graphics V39 the swap is
   MakeScreen + RethinkDisplay, which merges the user copper list into the hardware list every frame: M4 measured
   on KS1.3 live D1 8.6 fps with 9 pairs, 8.3 with 25 and 7.0 with 97, so more changes cost frame rate there.
   Chosen by a dynamic program over the 200 lines (path index moves by at most one per line) minimising the 3-line
   average's error to the ideal: ten bands of the hue-keeping path, each centred on its own colour (M3 showed each
   band's top colour, which left blue jumps of two DAC steps). Entries: first line of a run, path index. */
#define WATER_N9 9
static const UBYTE water9[WATER_N9][2] = {{20, 1}, {47, 2}, {66, 3}, {88, 4}, {109, 5}, {129, 6}, {156, 7}, {175, 8}, {196, 9}};

int render_water_style = 2;

UWORD render_water(int y)
{
    LONG u;
    int th, k, a;
    if (y < 0) y = 0;
    if (y >= WATER_LINES) y = WATER_LINES - 1;
    u = 2 * (LONG)y + 1;                                    /* t = u / 400: the centre of line y */
    th = water_th[y & 3];
#if defined(ATL_MEASURE) || defined(HOSTBUILD)                 /* the comparison styles: tests and the measurement build */
    if (render_water_style == 0) {                          /* M3: band i shows the colour at t = i / 9 */
        int t = (y * 10 / WATER_LINES) * 256 / 9;
        return rgb4(0, (102 * (256 - t) + 6 * t) / 256, (179 * (256 - t) + 23 * t) / 256);
    }
    if (render_water_style == 1) {
        LONG g = 6000L - (5625L * u) / 400;                     /* ideal green in 1/1000 DAC steps: 15 * (.4 - .375 t) */
        LONG b = 10500L - (9150L * u) / 400;                    /* ideal blue: 15 * (.7 - .61 t) */
        int g4 = (int)(g / 1000) + ((int)(g % 1000) > th);
        int b4 = (int)(b / 1000) + ((int)(b % 1000) > th);
        return (UWORD)((g4 << 4) | b4);
    }
#endif
    if (render_water_style == 3) {                          /* the 9-change table (below V39 with RethinkDisplay) */
        for (k = 0, a = 0; a < WATER_N9 && water9[a][0] <= y; a++)
            k = water9[a][1];
        return (UWORD)((water_path[k][0] << 4) | water_path[k][1]);
    }
    a = (int)u * 16;
    if (y == WATER_LINES - 1) k = WATER_NPATH - 1;         /* the last line's colour also fills the PAL border below
                                                               the screen: the darkest water, not the 4-line pattern */
    else if (a <= water_pos[0]) k = 0;
    else {
        for (k = 0; k < WATER_NPATH - 2 && water_pos[k + 1] <= a; k++)
            ;
        if ((LONG)(a - water_pos[k]) * 1000 > (LONG)th * (water_pos[k + 1] - water_pos[k]))
            k++;
    }
    return (UWORD)((water_path[k][0] << 4) | water_path[k][1]);
}

int render_water_copper(short *line, UWORD *col, int max)
{
    int y, n = 0;
    UWORD c = render_water(0);                              /* pen 0 itself: shown down to the first MOVE */
    for (y = 1; y < WATER_LINES; y++)
        if (render_water(y) != c) {
            c = render_water(y);
            if (n < max) { line[n] = (short)y; col[n] = c; }
            n++;
        }
    return n;
}

UWORD render_screen_rgb4(const UWORD *pal, int pen, int y)
{
    return pen ? pal[pen] : render_water(y);
}

int render_palette_style = 1;

void render_palette(UWORD *p)
{
    int k, floor256 = render_palette_style ? 128 : 77;      /* lowest intensity: 0.5 (style 1, 2), 0.3 (style 0, M2) */
    /* the far pens fade toward the middle water: band 5 of M3's ten bands, (0, 48, 92) -> 035, kept so that the
       creature pens are the same as before the per-line gradient */
    UWORD w = rgb4(0, 48, 92);
    int wr = (w >> 8) * 17, wg = ((w >> 4) & 15) * 17, wb = (w & 15) * 17;
    p[0] = render_water(0);                                 /* shown above the first copper MOVE: the top line */
    for (k = 0; k < 8; k++) {                               /* intensity floor .. 1.0: the original's ambient 0.1 would be
                                                               as dark as the water on a 4-bit palette */
        int i256 = floor256 + ((256 - floor256) * k) / 7;
        p[PEN_NEAR + k] = rgb4(MAT_R * i256 / 1000, MAT_G * i256 / 1000, MAT_B * i256 / 1000);
    }
    if (render_palette_style == 2)                          /* the original's specular 0.8: the top pen half way to white */
        p[PEN_NEAR + 7] = rgb4((MAT_R * 256 / 1000 + 255) / 2, (MAT_G * 256 / 1000 + 255) / 2, (MAT_B * 256 / 1000 + 255) / 2);
    for (k = 0; k < 6; k++) {                               /* the same steps, a third of the way to the water */
        int i256 = floor256 + ((256 - floor256) * k) / 5;
        int r = MAT_R * i256 / 1000, g = MAT_G * i256 / 1000, b = MAT_B * i256 / 1000;
        p[PEN_FAR + k] = rgb4((r + wr) / 2, (g + wg) / 2, (b + wb) / 2);
    }
    p[PEN_TEXT] = 0xFFF;
}

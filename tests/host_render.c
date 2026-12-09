/* Host render test: the whole frame pipeline (render.c over kernels_c.c with the C reference filler)
 * into a 320x200x4 buffer, for fixed poses and seeded scenes at every LOD.
 *   host_render [--dump DIR]   prints one line per view: name, FNV-1a of the four planes, painted
 *                              pixels, polygons filled; with --dump also writes DIR/NAME.ppm.
 *   Self checks (exit status): the cull rule agrees with the polygon normals (at least 99 percent of
 *   the polygons, seen from the camera), the light is the camera's up (d == normal_y), the pens run
 *   dark to light with d, and every view paints something.
 * tests/run_host_render_test.sh compares the lines with tests/golden/render.txt. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"

#define W 320
#define H 200
#define BPR 40
static UBYTE buf[4][BPR * H];
static UBYTE *pl[4];
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; if (bad < 25) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static long cull_total, cull_wrong, light_wrong;

static unsigned fnv(void)
{
    unsigned h = 2166136261u;
    int p;
    long i;
    for (p = 0; p < 4; p++)
        for (i = 0; i < BPR * H; i++)
            h = (h ^ buf[p][i ^ 1]) * 16777619u;     /* i ^ 1: the buffer holds big-endian words (as on the Amiga) */
    return h;
}

static long painted(void)
{
    long n = 0;
    int x, y;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            int p, v = 0;
            for (p = 0; p < 4; p++)
                v |= (buf[p][y * BPR + (x >> 3)] >> (7 - (x & 7))) & 1;
            n += v;
        }
    return n;
}

static void dump(const char *dir, const char *name)
{
    char fn[256];
    FILE *f;
    UWORD pal[16];
    int x, y;
    render_palette(pal);
    snprintf(fn, sizeof fn, "%s/%s.ppm", dir, name);
    f = fopen(fn, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            int p, v = 0;
            for (p = 0; p < 4; p++)
                v |= ((buf[p][y * BPR + (x >> 3)] >> (7 - (x & 7))) & 1) << p;
            fputc(((pal[v] >> 8) & 15) * 17, f);
            fputc(((pal[v] >> 4) & 15) * 17, f);
            fputc((pal[v] & 15) * 17, f);
        }
    fclose(f);
}

/* the polygon normals against the screen winding, and the light, in double precision */
static void check_creature(const Fish *f, const RenderCfg *c)
{
    static Proj p;
    const MeshLod *lod;
    int t, k;
    render_project(f, c, &p);
    if (!p.visible)
        return;
    lod = &mesh_lods[f->kind][p.lod];
    for (t = 0; t < lod->npolys; t++) {
        const MeshPoly *q = &lod->polys[t];
        double n[3], nc[3], pc[3], dot = 0, ctr[3] = {0, 0, 0}, d_light;
        int i, j, a = q->v[0], b = q->v[1], cc = q->v[2];
        long cr = (long)(short)(p.sx[b] - p.sx[a]) * (short)(p.sy[cc] - p.sy[a]) -
                  (long)(short)(p.sy[b] - p.sy[a]) * (short)(p.sx[cc] - p.sx[a]);
        n[0] = q->nx / 16384.0; n[1] = q->ny / 16384.0; n[2] = q->nz / 16384.0;
        for (i = 0; i < 3; i++) {
            nc[i] = 0;
            for (j = 0; j < 3; j++) nc[i] += p.xc.m[i][j] / 16384.0 * n[j];
        }
        for (k = 0; k < q->n; k++) {
            for (i = 0; i < 3; i++) {
                pc[i] = 0;
                for (j = 0; j < 3; j++) pc[i] += p.xc.m[i][j] / 16384.0 * p.pts[q->v[k]][j];
                pc[i] /= 16.0;
            }
            pc[0] += p.xc.tx; pc[1] += p.xc.ty; pc[2] += p.xc.tz;
            for (i = 0; i < 3; i++) ctr[i] += pc[i] / q->n;
        }
        for (i = 0; i < 3; i++) dot += nc[i] * ctr[i];      /* camera at the origin looking along +depth */
        dot /= sqrt(ctr[0] * ctr[0] + ctr[1] * ctr[1] + ctr[2] * ctr[2]);    /* cosine to the view ray */
        if (fabs(dot) > 0.2 && labs(cr) > 8) {              /* skip edge-on polygons (non-planar quads, rounding) */
            cull_total++;
            if ((dot < 0) != (cr < 0)) {
                cull_wrong++;
                if (getenv("CULL_DEBUG"))
                    printf("  cull: kind %d lod %d poly %d n=%d cos %.3f cr %ld\n", f->kind, p.lod, t, q->n, dot, cr);
            }
        }
        d_light = (q->nx * (double)p.lobj[0] + q->ny * (double)p.lobj[1] + q->nz * (double)p.lobj[2]) / 16384.0;
        if (fabs(d_light - nc[1] * 16384.0) > 40.0)         /* d == the camera-space Y of the normal */
            light_wrong++;
    }
}

static void view(const char *name, const Sim *s, RenderCfg *c, const char *dir)
{
    RenderStats st;
    int i;
    memset(buf, 0, sizeof buf);
    render_frame(s, c, &st);
    printf("%s fnv=%08x pixels=%ld creatures=%d polys=%d drawn=%d\n", name, fnv(), painted(), st.creatures,
           st.polys, st.drawn);
    /* a pose fills a good part of the screen; a seeded scene late in the run may have swum away */
    CHECK(painted() > (strncmp(name, "scene-", 6) ? 200 : 0), "%s paints only %ld pixels", name, painted());
    for (i = 0; i < NFISH; i++)
        if (c->shown[i])
            check_creature(&s->f[i], c);
    if (dir)
        dump(dir, name);
}

static void pose(Sim *s, int idx, long x, long y, long z, int psi_deg, int htail_deg, long v_x100)
{
    Fish *f = &s->f[idx];
    memset(s, 0, sizeof *s);
    f->kind = (UBYTE)(idx < 4 ? K_SHARK : idx == F_DOLPHIN ? K_DOLPHIN : K_WHALE);
    f->x = x << 8; f->y = y << 8; f->z = z << 8;
    f->psi = (LONG)psi_deg * 186413L; f->phi = (idx >= F_DOLPHIN) ? -20L * 186413L : 0;
    f->v = (v_x100 * V_ONE) / 100; f->htail = (LONG)htail_deg << 16;
    f->vtail = 0;
}

int main(int argc, char **argv)
{
    static Sim s;
    static const struct { const char *nm; int idx; long x, y, z; int psi, ht; long v; } poses[] = {
        {"shark-side", F_SHARK0, 14000, 0, 0, 90, 40, 200},
        {"shark-3q", F_SHARK0, 14500, 500, -300, 35, 200, 150},
        {"dolphin-side", F_DOLPHIN, 16000, 0, 0, 90, 100, 600},
        {"dolphin-3q", F_DOLPHIN, 16500, 500, 300, -40, 30, 600},
        {"whale-side", F_MOM, 42000, 0, 0, 90, 10, 300},
        {"whale-3q", F_MOM, 45000, -1000, 1000, 50, 250, 300},
    };
    const char *dir = NULL;
    RenderCfg c;
    char nm[64];
    int i, lod;
    pl[0] = buf[0]; pl[1] = buf[1]; pl[2] = buf[2]; pl[3] = buf[3];
    for (i = 1; i < argc - 1; i++)
        if (!strcmp(argv[i], "--dump")) dir = argv[i + 1];
    deform_init();
    k_fill_open(pl, BPR, W, H, 4, 0);
    for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
    for (i = 0; i < (int)(sizeof poses / sizeof poses[0]); i++)
        for (lod = 0; lod < 4; lod++) {
            render_default_cfg(&c, 0);
            memset(c.shown, 0, sizeof c.shown);
            c.shown[poses[i].idx] = 1;
            c.lod = (short)lod;
            pose(&s, poses[i].idx, poses[i].x, poses[i].y, poses[i].z, poses[i].psi, poses[i].ht, poses[i].v);
            snprintf(nm, sizeof nm, "%s-L%d", poses[i].nm, lod);
            view(nm, &s, &c, dir);
        }
    {
        static const long seeds[] = {1, 2, 3};
        static const long ticks[] = {0, 40, 250};
        int a, b;
        for (a = 0; a < 3; a++)
            for (b = 0; b < 3; b++) {
                long t;
                sim_init(&s, (ULONG)seeds[a]);
                for (t = 0; t < ticks[b]; t++) sim_tick(&s);
                render_default_cfg(&c, 0);
                snprintf(nm, sizeof nm, "scene-s%ld-t%ld", seeds[a], ticks[b]);
                view(nm, &s, &c, dir);
            }
    }
    CHECK(cull_total > 500, "cull check saw only %ld polygons", cull_total);
    CHECK(cull_wrong * 200 <= cull_total, "cull disagrees with the normals for %ld of %ld polygons", cull_wrong, cull_total);
    CHECK(light_wrong == 0, "%ld polygons whose light term is not the camera-space normal y", light_wrong);
    {   /* the water gradient (SPEC 5.5, the original's do_gradient): band 0 at the top of the screen is the surface
           colour (0, .4, .7), the last band the bottom (0, .025, .09), lighter to darker in between; pen 0 (shown
           above the first copper MOVE) is band 0 */
        UWORD pal[16];
        int i;
        render_palette(pal);
        CHECK(render_band(0) == 0x06B, "band 0 (top) %03x, want the surface colour 06b", render_band(0));
        CHECK(render_band(NBANDS - 1) == 0x001, "band %d (bottom) %03x, want 001", NBANDS - 1, render_band(NBANDS - 1));
        for (i = 1; i < NBANDS; i++)
            CHECK((render_band(i) & 0xFF) <= (render_band(i - 1) & 0xFF), "band %d %03x lighter than band %d %03x", i,
                  render_band(i), i - 1, render_band(i - 1));
        CHECK(pal[0] == render_band(0), "pen 0 %03x, want band 0 %03x", pal[0], render_band(0));
    }
    CHECK(render_shade_pen(-16384, 0) == PEN_NEAR && render_shade_pen(0, 0) == PEN_NEAR &&
          render_shade_pen(16384, 0) == PEN_NEAR + 7 && render_shade_pen(8192, 0) > PEN_NEAR + 2 &&
          render_shade_pen(16384, 1) == PEN_FAR + 5, "pen ladder");
    for (i = 1; i < 16384; i += 97)
        CHECK(render_shade_pen(i, 0) >= render_shade_pen(i - 97 > 0 ? i - 97 : 0, 0), "pens not monotonic at %d", i);
    printf("cull rule: %ld of %ld polygons disagree with their normals\n", cull_wrong, cull_total);
    printf(bad ? "host render FAIL (%d)\n" : "host render checks PASS\n", bad);
    return bad != 0;
}

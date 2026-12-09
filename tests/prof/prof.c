/* prof.c - 68000 cycle profile of the core pieces under vamos (tests/prof/run_prof.sh, vcyc.py).
 *   prof WHAT REPS     runs piece WHAT REPS times; the runner subtracts REPS = 0 and divides.
 * Pieces use BENCH's poses (main.c pose_init) or seed 1. The fills are the CPU filler (no blitter
 * under vamos), so "frame" is CPU work only. Dev tool. */
#include <stdlib.h>
#include <string.h>
#include "render.h"
#include "kernels.h"
#include "fixmath.h"

static Sim sim;
static RenderCfg cfg;
static Proj pj;
static UBYTE mem[4 * 8000];

static void pose_init(Sim *s)                       /* = main.c */
{
    memset(s, 0, sizeof *s);
    s->f[F_SHARK0].kind = K_SHARK;
    s->f[F_SHARK0].x = 15000L * 256; s->f[F_SHARK0].y = -1500L * 256; s->f[F_SHARK0].z = 900L * 256;
    s->f[F_SHARK0].psi = 70L * 186413L; s->f[F_SHARK0].v = 2L << 24;
    s->f[F_DOLPHIN].kind = K_DOLPHIN;
    s->f[F_DOLPHIN].x = 20000L * 256; s->f[F_DOLPHIN].y = 2400L * 256; s->f[F_DOLPHIN].z = -900L * 256;
    s->f[F_DOLPHIN].psi = -80L * 186413L; s->f[F_DOLPHIN].phi = -20L * 186413L; s->f[F_DOLPHIN].v = 6L << 24;
    s->f[F_MOM].kind = K_WHALE;
    s->f[F_MOM].x = 60000L * 256; s->f[F_MOM].y = -6000L * 256; s->f[F_MOM].z = 3000L * 256;
    s->f[F_MOM].psi = 90L * 186413L; s->f[F_MOM].phi = -20L * 186413L; s->f[F_MOM].v = 3L << 24;
    s->f[F_SHARK0].htail = 40L << 16; s->f[F_DOLPHIN].htail = 100L << 16; s->f[F_MOM].htail = 200L << 16;
    s->f[F_SHARK0].vtail = 20000L;
}

volatile long sink;

int main(int argc, char **argv)
{
    const char *w = argc > 1 ? argv[1] : "";
    long reps = argc > 2 ? atol(argv[2]) : 0, i;
    UBYTE *planes[4];
    RenderStats st;
    short goff[MESH_MAXG];
    static short pts[MESH_MAXV][3];
    for (i = 0; i < 4; i++) planes[i] = mem + i * 8000L;
    render_default_cfg(&cfg, 0);
    deform_init();
    k_xform_prepare(cfg.focal);                     /* the qs table (ATL_ASM), as main.c does at open */
    k_fill_open(planes, 40, 320, 200, 4, 0);
    for (i = 0; i < 16; i++) k_fill_pen((int)i, (int)i, (int)i);
    pose_init(&sim);
    if (!strcmp(w, "tick")) {                       /* sim_tick from seed 1, all 7 creatures */
        sim_init(&sim, 1);
        for (i = 0; i < reps; i++) sim_tick(&sim);
    } else if (!strcmp(w, "tick3")) {               /* the D1 scene: 1 shark, dolphin, mother whale */
        sim_init_scene(&sim, 1, 1, 0);
        for (i = 0; i < reps; i++) sim_tick(&sim);
    } else if (!strcmp(w, "tick5")) {               /* 3 sharks, dolphin, mother whale */
        sim_init_scene(&sim, 1, 3, 0);
        for (i = 0; i < reps; i++) sim_tick(&sim);
    } else if (!strcmp(w, "atan2")) {
        long y = 1000000L, x = 3000000L;           /* running sums: i * 7919L would call __mulsi3 in the loop */
        for (i = 0; i < reps; i++, y += 7919L, x -= 104729L) sink += atan2_a(y, x);
    } else if (!strcmp(w, "hyp")) {
        long y = 1000000L, x = 3000000L;
        for (i = 0; i < reps; i++, y += 7919L, x -= 104729L) sink += hyp_l(y, x);
    } else if (!strcmp(w, "sincos")) {
        for (i = 0; i < reps; i++) sink += sin30(i * 1000003L) + cos30(i * 999983L);
    } else if (!strcmp(w, "project")) {             /* 3 creatures: deform offsets + k_deform + matrix + k_xform */
        for (i = 0; i < reps; i++) {
            render_project(&sim.f[F_SHARK0], &cfg, &pj);
            render_project(&sim.f[F_DOLPHIN], &cfg, &pj);
            render_project(&sim.f[F_MOM], &cfg, &pj);
        }
    } else if (!strcmp(w, "offsets")) {             /* deform_offsets only, 3 creatures at L2 */
        for (i = 0; i < reps; i++) {
            deform_offsets(&sim.f[F_SHARK0], &mesh_lods[K_SHARK][2], goff);
            deform_offsets(&sim.f[F_DOLPHIN], &mesh_lods[K_DOLPHIN][2], goff);
            deform_offsets(&sim.f[F_MOM], &mesh_lods[K_WHALE][2], goff);
        }
    } else if (!strcmp(w, "kdeform")) {
        for (i = 0; i < reps; i++) {
            k_deform(&mesh_lods[K_SHARK][2], goff, pts);
            k_deform(&mesh_lods[K_DOLPHIN][2], goff, pts);
            k_deform(&mesh_lods[K_WHALE][2], goff, pts);
        }
    } else if (!strcmp(w, "kxform")) {              /* k_xform of the 3 creatures' L2 vertex counts */
        render_project(&sim.f[F_DOLPHIN], &cfg, &pj);
        for (i = 0; i < reps; i++) {
            k_xform(&pj.xc, (const short (*)[3])pj.pts, mesh_lods[K_SHARK][2].nverts, pj.sx, pj.sy, pj.sz);
            k_xform(&pj.xc, (const short (*)[3])pj.pts, mesh_lods[K_DOLPHIN][2].nverts, pj.sx, pj.sy, pj.sz);
            k_xform(&pj.xc, (const short (*)[3])pj.pts, mesh_lods[K_WHALE][2].nverts, pj.sx, pj.sy, pj.sz);
        }
    } else if (!strcmp(w, "nofill")) {             /* render_frame without fills: project + cull + shade + sort */
        k_skip_fill = 1;
        for (i = 0; i < reps; i++) render_frame(&sim, &cfg, &st);
    } else if (!strcmp(w, "frame")) {              /* render_frame with the CPU filler */
        for (i = 0; i < reps; i++) render_frame(&sim, &cfg, &st);
    } else if (!strcmp(w, "none")) {
        (void)0;
    } else
        return 5;
    return 0;
}

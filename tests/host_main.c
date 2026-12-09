/* Host driver of the C core (no Amiga): atlhost SEED TICKS [--project MESHDIR LOD]
 * prints the state dump in the format of tools/ref_model.py and, with --project, the projected
 * vertices of shark0, dolphin and mom ('proj NAME lod=L draw=D n=N' then 'sx sy' lines). The MESHDIR
 * argument is accepted and ignored (the reference reads the JSON; this reads build/meshes.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render.h"

static double deg(LONG a) { return (double)a * 360.0 / 67108864.0; }

int main(int argc, char **argv)
{
    static Sim s;
    static Proj p;
    RenderCfg c;
    long seed, ticks;
    int i, lod = -1, nsharks = 4, baby = 1;
    const char *proj = NULL;
    static const char *names[NFISH] = {"shark0", "shark1", "shark2", "shark3", "dolphin", "mom", "baby"};
    static const int show[3] = {F_SHARK0, F_DOLPHIN, F_MOM};
    if (argc < 3) {
        fprintf(stderr, "usage: atlhost SEED TICKS [--project MESHDIR LOD]\n");
        return 2;
    }
    seed = atol(argv[1]); ticks = atol(argv[2]);
    for (i = 3; i < argc; i++)
        if (!strcmp(argv[i], "--project") && i + 2 < argc) {
            proj = argv[i + 1];
            lod = !strcmp(argv[i + 2], "auto") ? -1 : atoi(argv[i + 2]);
            i += 2;
        } else if (!strcmp(argv[i], "--sharks") && i + 1 < argc)
            nsharks = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nobaby"))
            baby = 0;
    deform_init();
    sim_init_scene(&s, (ULONG)seed, nsharks, baby);
    while (ticks-- > 0)
        sim_tick(&s);
    printf("atlantis seed=%ld ticks=%lu scale=0.8\n", seed, (unsigned long)s.ticks);
    for (i = 0; i < NFISH; i++) {
        const Fish *f = &s.f[i];
        if (i >= nsharks && i < F_DOLPHIN)
            continue;                                       /* not in the scene (the reference lists only these) */
        printf("%-7s %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.4f\n", names[i], f->x / 256.0, f->y / 256.0,
               f->z / 256.0, deg(f->phi), deg(f->theta), deg(f->psi), f->v / 16777216.0, f->htail / 65536.0,
               f->vtail / 65536.0);
    }
    if (proj) {
        render_default_cfg(&c, 0);
        c.lod = (short)lod;
        for (i = 0; i < 3; i++) {
            int k;
            render_project(&s.f[show[i]], &c, &p);
            printf("proj %s lod=%d draw=%d n=%d\n", names[show[i]], p.lod, p.visible, p.n);
            for (k = 0; k < p.n; k++)
                printf("%d %d\n", p.sx[k], p.sy[k]);
        }
    }
    return 0;
}

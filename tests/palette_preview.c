/* palette_preview.c - host pictures of the full-screen scene with the water gradient (the UCopList lines
 * that the host render test does not show), one per palette style: build/palette/style-N-*.ppm.
 *   gcc ... tests/palette_preview.c (see tests/run_palette_preview.sh). Dev tool: look at them. */
#include <stdio.h>
#include <string.h>
#include "render.h"

#define W 320
#define H 200
#define BPR 40
static UBYTE buf[4][BPR * H];

static void pose(Sim *s)                               /* = main.c pose_init + pose_step(10) */
{
    memset(s, 0, sizeof *s);
    s->f[F_SHARK0].kind = K_SHARK; s->f[F_SHARK0].x = 15000L * 256; s->f[F_SHARK0].y = -1500L * 256;
    s->f[F_SHARK0].z = 900L * 256; s->f[F_SHARK0].psi = 70L * 186413L; s->f[F_SHARK0].v = 2L << 24;
    s->f[F_DOLPHIN].kind = K_DOLPHIN; s->f[F_DOLPHIN].x = 20000L * 256; s->f[F_DOLPHIN].y = 2400L * 256;
    s->f[F_DOLPHIN].z = -900L * 256; s->f[F_DOLPHIN].psi = -80L * 186413L; s->f[F_DOLPHIN].phi = -20L * 186413L;
    s->f[F_DOLPHIN].v = 6L << 24;
    s->f[F_MOM].kind = K_WHALE; s->f[F_MOM].x = 60000L * 256; s->f[F_MOM].y = -6000L * 256; s->f[F_MOM].z = 3000L * 256;
    s->f[F_MOM].psi = 90L * 186413L; s->f[F_MOM].phi = -20L * 186413L; s->f[F_MOM].v = 3L << 24;
    s->f[F_SHARK0].htail = 120L << 16; s->f[F_DOLPHIN].htail = 200L << 16; s->f[F_MOM].htail = 80L << 16;
}

static void shot(const char *name, int style)
{
    char fn[128];
    UWORD pal[16];
    FILE *f;
    int x, y;
    render_palette_style = style;
    render_palette(pal);
    snprintf(fn, sizeof fn, "build/palette/style-%d-%s.ppm", style, name);
    if (!(f = fopen(fn, "wb"))) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++) {
            int p, v = 0;
            UWORD c;
            for (p = 0; p < 4; p++) v |= ((buf[p][y * BPR + (x >> 3)] >> (7 - (x & 7))) & 1) << p;
            c = render_screen_rgb4(pal, v, y);       /* pen 0: the per-line water (the UCopList) */
            fputc(((c >> 8) & 15) * 17, f); fputc(((c >> 4) & 15) * 17, f); fputc((c & 15) * 17, f);
        }
    fclose(f);
}

int main(void)
{
    static Sim s;
    RenderCfg c;
    RenderStats st;
    UBYTE *planes[4];
    int i, style;
    long t;
    for (i = 0; i < 4; i++) planes[i] = buf[i];
    deform_init();
    k_fill_open(planes, BPR, W, H, 4, 0);
    for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
    render_default_cfg(&c, 0);
    for (i = 0; i < 4; i++) {                       /* the mesh levels, palette style 1: are the holes the mesh or the filler? */
        static const char *nm[4] = {"L0", "L1", "L2", "L3"};
        pose(&s);
        c.lod = (short)i;
        memset(buf, 0, sizeof buf);
        render_frame(&s, &c, &st);
        shot(nm[i], 1);
    }
    c.lod = -1;
    for (style = 0; style < 3; style++) {
        pose(&s);
        memset(buf, 0, sizeof buf);
        render_frame(&s, &c, &st);
        shot("poses", style);
        sim_init_scene(&s, 3, 1, 0);
        for (t = 0; t < 600; t++) sim_tick(&s);
        memset(buf, 0, sizeof buf);
        render_frame(&s, &c, &st);
        shot("sim", style);
    }
    return 0;
}

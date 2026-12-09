/* decl_host.c - why does the blitter path decline triangles in the 3- and 5-creature L2 scenes?
 * The atlkern KSCENE creatures (same meshes, positions, motion; C pipeline of scene.c) on the
 * host: every front-facing triangle classified by blit_quad's / k_blit_tri's rules (a vertex
 * outside the 320x200 buffer, one row only, a vertex on row 0), 40 frames.
 *   gcc -O2 -Itests/hoststub -o build/decl_host tests/decl_host.c src/scene.c build/sintab.c */
#include <stdio.h>
#include "../src/scene.h"

extern const short sintab[1024];
static Mesh cm[3];
static short dv[MAXCV][3], sx[MAXCV], sy[MAXCV], sz[MAXCV], vt[MAXCP], vk[MAXCP];
static UBYTE vp[MAXCP];

static void run(int three)
{
    static const short pos[7][3] = {{-1300, 600, -600}, {1200, 700, 200}, {200, -800, 700},
                                    {-1000, -400, 900}, {900, -300, -1400}, {1500, 300, -500},
                                    {-300, 200, 300}};
    static const int pick3[3] = {0, 3, 4};
    short ang[5], phase[5];
    int nf = three ? 3 : 5, i, f;
    long vis = 0, outside = 0, onerow = 0, row0 = 0, onerow_in = 0, ing[4] = {0, 0, 0, 0};
    static const int gs[4] = {32, 64, 96, 128};
    mesh_for(&cm[0], 23, 18, 1600, 220, 0);
    mesh_for(&cm[1], 44, 35, 1900, 260, 1);
    mesh_for(&cm[2], 39, 31, 2700, 420, 1);
    for (i = 0; i < nf; i++) { int s = three ? pick3[i] : i; ang[i] = (short)(s * 150); phase[i] = (short)(s * 100); }
    for (f = 0; f < 40; f++) {
        for (i = 0; i < nf; i++) {
            int s = three ? pick3[i] : i, type = s < 3 ? 0 : s == 3 ? 1 : 2, n, k;
            Mesh *m = &cm[type];
            short dang = (short)((s & 1) ? 3 : -3), rad = (short)(500 + s * 90), r1[3][3], r2[3][3], lobj[3], tx, tz;
            ang[i] = (short)((ang[i] + dang) & 1023);
            phase[i] = (short)((phase[i] + (type ? 9 : 14)) & 1023);
            rotmat(r1, 1, (ang[i] + 256 * ((dang > 0) ? 1 : 3)) & 1023);
            rotmat(r2, 0, (s * 13) & 31);
            mmul(M, r1, r2);
            tx = (short)(pos[s][0] + ((sintab[(ang[i] + 256) & 1023] * (long)rad) >> 14));
            tz = (short)(pos[s][2] + ((sintab[ang[i]] * (long)rad) >> 14));
            deform(m, dv, phase[i], type ? 180 : 256);
            xform_project((const short (*)[3])dv, m->nv, tx, pos[s][1], tz, sx, sy, sz);
            lobj[0] = M[1][0]; lobj[1] = M[1][1]; lobj[2] = M[1][2];
            n = cull_shade(m, sx, sy, sz, lobj, vt, vk, vp);
            for (k = 0; k < n; k++) {
                int t = vt[k], j, out = 0, y0 = 9999, y1 = -9999;
                for (j = 0; j < 3; j++) {
                    int a = m->tri[t][j];
                    if ((unsigned)sx[a] >= 320 || (unsigned)sy[a] >= 200) out = 1;
                    if (sy[a] < y0) y0 = sy[a];
                    if (sy[a] > y1) y1 = sy[a];
                }
                vis++;
                if (out) {
                    int g;
                    outside++;
                    for (g = 0; g < 4; g++) {
                        int ok = 1;
                        for (j = 0; j < 3; j++) {
                            int a = m->tri[t][j];
                            if (sx[a] < -gs[g] || sx[a] >= 320 + gs[g] || sy[a] < -gs[g] + 1 || sy[a] >= 200 + gs[g]) ok = 0;
                        }
                        ing[g] += ok;
                    }
                }
                if (y0 == y1) { onerow++; if (!out) onerow_in++; }
                else if (!out && y0 == 0) row0++;
            }
        }
    }
    printf("%d creatures L2, 40 frames: per frame %.1f front-facing; declined: a vertex outside %.1f, one row %.1f "
           "(inside the buffer %.1f), row 0 %.1f\n   outside ones with every vertex within a guard band of 32 / 64 / 96 / 128 px: "
           "%.1f / %.1f / %.1f / %.1f\n", nf, vis / 40.0, outside / 40.0, onerow / 40.0, onerow_in / 40.0, row0 / 40.0,
           ing[0] / 40.0, ing[1] / 40.0, ing[2] / 40.0, ing[3] / 40.0);
}

int main(void)
{
    run(1);
    run(0);
    return 0;
}

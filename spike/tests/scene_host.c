/* Host sanity check of the spike's synthetic meshes (src/scene.c): polygon / vertex counts per
 * LOD, every triangle index in range, and the screen-space back-face cull agreeing with the
 * rotated normals over many poses. gcc -Itests/hoststub -o build/scene_host tests/scene_host.c
 * src/scene.c build/sintab.c */
#include <stdio.h>
#include "../src/scene.h"

static Mesh m;
static short sx[MAXCV], sy[MAXCV], sz[MAXCV], vt[MAXCP], vk[MAXCP];
static UBYTE vp[MAXCP];

static int check(const char *name, int polys, int verts, int len, int rad, int kind)
{
    int a, t, bad = 0, vis = 0, mism = 0, poses = 0, minx = 9999, maxx = -9999, miny = 9999, maxy = -9999;
    if (!mesh_for(&m, polys, verts, len, rad, kind)) { printf("%s: no mesh for %d\n", name, polys); return 1; }
    for (t = 0; t < m.np; t++)
        for (a = 0; a < 3; a++) if (m.tri[t][a] >= m.nbody) bad++;
    for (a = 0; a < 1024; a += 37) {
        short r1[3][3], r2[3][3];
        short l[3];
        int n, k;
        rotmat(r1, 1, a); rotmat(r2, 0, (a * 7) & 255); mmul(M, r1, r2);
        xform_project((const short (*)[3])m.v, m.nv, 0, 0, 0, sx, sy, sz);
        l[0] = M[1][0]; l[1] = M[1][1]; l[2] = M[1][2];
        n = cull_shade(&m, sx, sy, sz, l, vt, vk, vp);
        vis += n; poses++;
        for (k = 0; k < m.nv; k++) {
            if (sx[k] < minx) minx = sx[k]; if (sx[k] > maxx) maxx = sx[k];
            if (sy[k] < miny) miny = sy[k]; if (sy[k] > maxy) maxy = sy[k];
        }
        for (k = 0; k < m.np; k++) {
            long nz = ((long)M[2][0] * m.nrm[k][0] + (long)M[2][1] * m.nrm[k][1] + (long)M[2][2] * m.nrm[k][2]) >> 14;
            int i = m.tri[k][0], j = m.tri[k][1], c = m.tri[k][2];
            long cr = (long)(sx[j] - sx[i]) * (sy[c] - sy[i]) - (long)(sy[j] - sy[i]) * (sx[c] - sx[i]);
            if ((cr < 0) != (nz > 0) && (nz > 6000 || nz < -6000)) mism++;
        }
    }
    printf("%-14s P=%3d V=%3d (body %3d) groups %d: bad indices %d, visible %.1f%%, cull/normal mismatches %d, screen x %d..%d y %d..%d\n",
           name, m.np, m.nv, m.nbody, m.ngrp, bad, 100.0 * vis / (poses * m.np), mism, minx, maxx, miny, maxy);
    return bad || m.np != polys || mism > poses;
}

int main(void)
{
    int rc = 0;
    rc |= check("shark L0", 91, 74, 1600, 220, 0);
    rc |= check("shark L1", 45, 36, 1600, 220, 0);
    rc |= check("shark L2", 23, 18, 1600, 220, 0);
    rc |= check("dolphin L0", 175, 134, 1900, 260, 1);
    rc |= check("dolphin L1", 87, 70, 1900, 260, 1);
    rc |= check("dolphin L2", 44, 35, 1900, 260, 1);
    rc |= check("whale L0", 155, 117, 2700, 420, 1);
    rc |= check("whale L1", 78, 62, 2700, 420, 1);
    rc |= check("whale L2", 39, 31, 2700, 420, 1);
    rc |= check("bench M50", 50, 0, 2600, 400, 1);
    rc |= check("bench M100", 100, 0, 2600, 400, 1);
    rc |= check("bench M200", 200, 0, 2600, 400, 1);
    rc |= check("bench M400", 400, 0, 2600, 400, 1);
    printf(rc ? "scene host check FAIL\n" : "scene host check PASS\n");
    return rc;
}

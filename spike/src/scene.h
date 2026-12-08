/* scene.h - M0 spike: the per-frame pipeline pieces Atlantissaver will have (transform +
 * project, swim deformation, back-face cull + shade + depth key, insertion sort, fill), on
 * synthetic "fish" meshes of a chosen polygon / vertex count. Not production code. */
#ifndef SCENE_H
#define SCENE_H
#include <exec/types.h>

#define MAXCV 260               /* vertices per mesh */
#define MAXCP 420               /* triangles per mesh */

typedef struct {
    short nv, np, nbody;        /* vertices, triangles, body (deformable) vertices */
    short v[MAXCV][3];          /* rest pose, object space: z forward (length), y up */
    UBYTE grp[MAXCV];           /* swim group of each body vertex (0..ngrp-1) */
    UBYTE tri[MAXCP][3];
    short nrm[MAXCP][3];        /* object-space normal, 2.14 */
    short ngrp;                 /* 4 (shark: x and y offsets) or 8 (whale, dolphin: y only) */
    short xy;                   /* 1: lateral x + vertical y offsets (shark), 0: y only */
    short ampx[8], ampy[8], ph[8];
} Mesh;

/* nring vertices per ring, nseg rings, fins = extra one-sided triangles; pad = extra transformed
 * vertices (the original meshes have about 0.8 vertices per polygon, a ring mesh 0.5) */
void mesh_fish(Mesh *m, int nring, int nseg, int fins, int vtarget, int len, int rad, int kind);
int mesh_for(Mesh *m, int polys, int verts, int len, int rad, int kind);   /* picks nring/nseg/fins */

extern short M[3][3];           /* creature rotation, 2.14 */
void rotmat(short r[3][3], int axis, int ang);
void mmul(short o[3][3], short a[3][3], short b[3][3]);
void xform_project(const short (*v)[3], int n, short tx, short ty, short tz,
                   short *sx, short *sy, short *sz);
void deform(const Mesh *m, short (*out)[3], int phase, int thrash);
int cull_shade(const Mesh *m, const short *sx, const short *sy, const short *sz,
               const short *lobj, short *vt, short *vk, UBYTE *vp);
void isort(UWORD *order, const short *key, int n);
extern const UBYTE shade_pen[17];

#endif

/* render.h - the per-frame pipeline: choose LOD, deform, transform + project (k_xform), back-face cull,
 * shade, depth-sort, fill (k_fill_*). Pure C over kernels.h; no Amiga calls, so the host tests run
 * the same code as the machine. */
#ifndef RENDER_H
#define RENDER_H
#include "atl.h"
#include "kernels.h"

typedef struct {
    short focal, cx, cy, xshift;     /* projection (XformCfg): 275, 160, 100, 0|1 */
    short lod;                       /* -1 automatic (L2, L3 for far creatures), else a fixed 0..3 */
    UBYTE shown[NFISH];              /* which creatures are drawn */
    UBYTE penmap[16];                /* the fill pen of pen n (identity in full screen) */
} RenderCfg;

/* the default scene (SPEC D1): one shark, the dolphin and the mother whale at L2 */
void render_default_cfg(RenderCfg *c, int xshift);

/* one creature, projected: what the model test compares with tools/ref_model.py */
typedef struct {
    short lod, visible, n;
    LONG depth;                      /* tank units */
    short pts[MESH_MAXV][3];         /* the deformed rest pose (object space) */
    short sx[MESH_MAXV], sy[MESH_MAXV], sz[MESH_MAXV];
    XformCfg xc;                     /* the matrix and translation handed to k_xform */
    short lobj[3];                   /* the light (camera up) in object space, 2.14 */
} Proj;

void render_project(const Fish *f, const RenderCfg *c, Proj *p);

typedef struct {
    short creatures, polys, drawn;   /* creatures drawn, polygons in their meshes, polygons filled */
    long verts;                      /* vertices transformed */
} RenderStats;

/* draw the scene into the current fill target (kernels.h); the caller clears and swaps */
void render_frame(const Sim *s, const RenderCfg *c, RenderStats *st);

/* pens: 0 water, 1..8 lit creature, 9..14 far creature, 15 text */
#define PEN_NEAR 1
#define PEN_FAR 9
#define PEN_TEXT 15
int render_shade_pen(LONG d, int far_set);       /* d = normal . light, 2.14 -> pen */
void render_palette(UWORD *rgb4);                /* 16 entries, pen 0 = the top water band */
extern int render_palette_style;                 /* 0: M2 ladder from 0.3; 1: from 0.5 (default); 2: 1 plus a highlight pen */
#define NBANDS 10
UWORD render_band(int i);                        /* water colour of band i (0 = surface), RGB4 */

#endif

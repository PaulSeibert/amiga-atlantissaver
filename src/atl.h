/* atl.h - Atlantissaver core types: the simulation state (sim.c), the swim deformation (deform.c)
 * and the render entry points (render.c). Formats are documented in docs/DEVELOPMENT.md. */
#ifndef ATL_H
#define ATL_H
#include "atl_types.h"
#include "fixmath.h"
#include "mesh.h"

/* ---- simulation state ---------------------------------------------------------------------- */
#define NFISH 7
#define F_SHARK0 0           /* sharks 0..3 */
#define F_DOLPHIN 4
#define F_MOM 5
#define F_BABY 6

/* All values are fixed point:
 *   x y z          24.8 world ("tank") units: 256 = 1 unit, +-8M units
 *   phi theta psi  angle format A (fixmath.h), psi of a shark kept in [-180, 180] degrees as the original
 *   v              8.24 speed multiplier (the original's fish->v)
 *   htail, vtail   16.16 degrees (htail in the original's degrees: RRAD = 0.01745 is applied at use)
 *   dtheta         16.16 degrees per ORIGINAL frame (the tail flick amplitude does not shrink at 50 Hz)
 *   loop           16.16 loop_scale of a whale; dpsi: its turn per tick, signed, in 1/256 of format A */
typedef struct {
    LONG x, y, z;
    LONG phi, theta, psi;
    LONG v;
    LONG htail, vtail, dtheta;
    LONG loop, dpsi;
    UBYTE kind, spurt, attack, psif;     /* kind: K_SHARK / K_WHALE / K_DOLPHIN (mesh.h rows);
                                            psif: the 1/256 fraction of psi (whales: dpsi is in 1/256 A) */
    BYTE sign, pad2[3];
} Fish;

typedef struct {
    Fish f[NFISH];
    ULONG rng;                           /* the 31-bit LCG state (tools/ref_model.py Lcg) */
    ULONG ticks;
    UBYTE whaledir, nsharks;             /* sharks in the scene: the original's -num_sharks (1..4) */
    UBYTE live[NFISH];                   /* 1 = ticked; a creature that is never drawn and influences no
                                            other (the baby) may be left out: its own state then stops */
    UBYTE pad[3];
} Sim;

enum { K_SHARK = 0, K_WHALE = 1, K_DOLPHIN = 2 };   /* = rows of mesh_lods */

#define V_ONE (1L << 24)

void sim_init(Sim *s, ULONG seed);       /* the original's InitFishs, with our LCG draw order (4 sharks) */
/* the same with the original's -num_sharks (1..4: fewer random draws, so another start state) and
   baby = 0 to leave the baby whale out of the ticks (it is never drawn in D1 and steers nothing) */
void sim_init_scene(Sim *s, ULONG seed, int nsharks, int baby);
void sim_tick(Sim *s);                   /* one 1/50 s tick: every per-frame increment x 0.8 */

/* ---- deformation (deform.c) --------------------------------------------------------------- */
void deform_init(void);                  /* once: group multiplier tables */
/* per-group offsets (world units) of one creature at the mesh's group order: goff[g] */
void deform_offsets(const Fish *f, const MeshLod *lod, short *goff);
LONG deform_pitch(const Fish *f);        /* whale / dolphin pitch rotation about x, angle format A; 0 for sharks */

#endif

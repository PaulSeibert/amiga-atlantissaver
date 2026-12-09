/* kernels.h - the three hot spots of the frame, with C reference implementations in kernels_c.c.
 *
 * THE KERNEL BOUNDARY.  An assembly version replaces a kernel by providing the same symbol with the
 * same arguments (the m68k prototypes below carry __asm register hints so the C caller loads the
 * registers the assembly expects) and the same results bit for bit; tests/test_kernels.c and
 * tests/run_kasm_test.sh (vamos fuzz) and tests/run_vamos_report_test.sh (REPORT with ATL_ASM) prove the
 * assembly versions bit for bit.  Built with ATL_ASM (the Amiga program), k_xform, k_deform and k_cull
 * call the 68000 kernels (src/k_xform.s, k_deform.s, k_cull.s) and triangles go to k_blit_tri
 * (src/asm/k_blittri.s) with a guard band; `k_asm = 0` (option NOKERNEL) selects the C references at
 * run time. The host build has only the C references.
 *
 *   k_xform   transform + project the vertices of one creature       (176 us per vertex in C, M0)
 *   k_deform  apply the swim group offsets to the rest pose           (~32 us per mutable vertex, M0)
 *   k_fill_tri / k_fill_quad  fill one flat polygon, blitter or CPU   (1.09 ms + 2.0 us per pixel, M0)
 *
 * All sizes are shorts unless said. Pixel coordinates have y down; (0,0) is the top left of the
 * buffer being drawn. */
#ifndef KERNELS_H
#define KERNELS_H
#include "atl_types.h"
#include "mesh.h"

/* ---------------------------------------------------------------- transform + project */
#define K_UNIT_SHIFT 4          /* camera-space units are 16 world units: tx, ty, tz and the output depth */

typedef struct {
    short m[3][3];              /* 2.14 object -> camera rotation, m[row][col]; row 0 = X (right), row 1 = Y
                                   (up), row 2 = depth (forward, away from the camera) */
    short tx, ty, tz;           /* the object origin in camera space, in camera units (16 world units);
                                   tz > 0 */
    short focal;                /* projection scale in pixels (275 on the 320 x 200 screen) */
    short cx, cy;               /* the screen centre in pixels */
    short xshift;               /* 1: stretch x by 2 (hires non-interlaced window), 0: square pixels */
} XformCfg;

/* For each of n vertices v[i] (3 shorts in world units of the baked mesh, object space), in exactly
 * Rubik's arithmetic (muls.w products, one divs.w per vertex, no FPU):
 *     X = ((m00*a + m01*b + m02*c) >> (14 + K_UNIT_SHIFT)) + tx       (long sums, arithmetic shift)
 *     Y = ((m10*a + m11*b + m12*c) >> (14 + K_UNIT_SHIFT)) + ty
 *     Z = ((m20*a + m21*b + m22*c) >> (14 + K_UNIT_SHIFT)) + tz       Z > 0 guaranteed by the caller
 *     Z = max(Z, 2 * focal + 2)                                       guards the divide (qs must fit 16 bits)
 *     qs = (focal << 16) / Z                                          one divs.w, 32 / 16 -> 16
 *     px = ((long)X * qs + 32768) >> 16 ;  if (xshift) px <<= 1
 *     sx[i] = cx + px ;  sy[i] = cy - (((long)Y * qs + 32768) >> 16) ; sz[i] = Z
 * Differences from Rubik's project(): the three sums and the two products are rounded (+ half) instead of
 * truncated, and qs has 16 fractional bits (Rubik's 14) because Z here is much larger. The caller keeps
 * the creature in view and in front (render.c, creature_visible) so Z >= 2 * focal + 2 already holds and
 * sx, sy fit a short. */
void k_xform(const XformCfg *c, const short (*v)[3], int n, short *sx, short *sy, short *sz);

void k_xform_prepare(short focal);    /* ATL_ASM: the qs table for this focal (0.35 s once); host: nothing */
extern int k_asm;                      /* 1: assembly kernels (ATL_ASM builds), 0: C references (NOKERNEL) */

/* ---------------------------------------------------------------- deformation */
/* out[i] = lod->verts[i] for i in 0 .. lod->nverts - 1, then for every group g, every vertex j of the
 * group (lod->gv[first .. first + count)): out[j][axis] += goff[g] (a short: the offset in world
 * units, multiplier and scale already applied by deform.c). The result is a short, wrapping like
 * the C `+=` would not; deform.c guarantees |value| < 32768. */
void k_deform(const MeshLod *lod, const short *goff, short (*out)[3]);

/* ---------------------------------------------------------------- cull, shade, depth key */
/* For each polygon t of the LOD (vertices a, b, c = v[0..2]) whose screen cross product
 *     (sx_b - sx_a)(sy_c - sy_a) - (sy_b - sy_a)(sx_c - sx_a)       (16-bit differences, long products)
 * is negative (front face, y down): key[n] = sz_a + sz_b + sz_c (long; a quad: ((key + sz_d) * 3) >> 2),
 * info[n] = penmap[pen] << 8 | t with pen = render_shade_pen((nx l0 + ny l1 + nz l2) >> 14, far_set);
 * n++. Returns n. (Moved here from render.c's cull_shade, same arithmetic.) */
int k_cull(const MeshLod *lod, const short *sx, const short *sy, const short *sz, const short *lobj,
           int far_set, const UBYTE *penmap, LONG *key, UWORD *info);

/* ---------------------------------------------------------------- filling */
/* Set-up of the fill state for the bitmap being drawn. planes: depth plane pointers; w, h in pixels;
 * bpr bytes per row; depth 1..4. Returns 1 when the blitter filler is on (68000, 4 planes, chip RAM,
 * not NOBLIT), 0 for the CPU filler. */
int k_fill_open(UBYTE **planes, long bpr, int w, int h, int depth, int use_blitter);
void k_fill_close(void);
void k_fill_target(UBYTE **planes);           /* the next frame draws into these planes (same size) */
/* pen 0..15: fill with penA, or a checker of penA / penB (window mode: nearest Workbench pens) */
void k_fill_pen(int pen, int penA, int penB);
/* A frame's fills run between begin and end (the blitter is owned in between; the first begin waits
 * for the clear that started earlier). Both are cheap when no blitter is used. */
void k_fill_begin(void);
void k_fill_end(void);
void k_clear(UBYTE *planes0, long bytes);     /* zero the buffer with the blitter (async), host: memset */

/* Fill the convex polygon (x[i], y[i]) with pen. A triangle is a quad with its TOP vertex (smallest
 * y, the first in the list on a tie) repeated (SPEC 5.5, "tri_quad": pixel-identical to a plain
 * triangle fill on the CPU filler; any other repeated vertex can change the bottom row). Coordinates
 * may lie outside the buffer (clipped). */
void k_fill_quad(const short *x, const short *y, int pen);
void k_fill_tri(const short *x, const short *y, int pen);

/* Diagnostics (BENCH): fills skipped when non-zero; counters of what was drawn. */
extern int k_skip_fill;
extern int k_blit020;                         /* 1 (M5): the blitter filler on a 68020+ too (A1200 measured: 20.0 against
                                                 15.4 fps); 0: Rubik's rule, the CPU filler there */
extern void (*k_trace)(const short *x, const short *y, int pen);   /* debugging hook */
extern long k_fills_blit, k_fills_cpu;

#endif

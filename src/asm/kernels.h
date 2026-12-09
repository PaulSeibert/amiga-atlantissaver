/* kernels.h - Atlantissaver M2: 68000 assembly kernels and their C references.
 *
 * Every assembly kernel (src/asm/k_*.s) has a C reference here (src/asm/kref.c) and is
 * bit-identical to it (spike/tests/run_kfuzz.sh, under vamos on a 68000 core). The kernels are
 * not reentrant (static work areas); call them from one task. Calling convention: bebbo GCC
 * (arguments on the stack, right to left, caller pops) unless a prototype names registers;
 * d0/d1/a0/a1 scratch, every other register preserved, result in d0. Pointers to shorts must be
 * even. Nothing needs chip RAM except what BlitCfg already says (scratch, pattern, dummy, planes).
 */
#ifndef KERNELS_H
#define KERNELS_H

#ifdef HOSTBUILD
#include <stdint.h>
typedef uint8_t UBYTE;
typedef uint16_t UWORD;
typedef uint32_t ULONG;
#else
#include <exec/types.h>
#endif

/* ------------------------------------------------------------------ k_xform
 * Rotate, translate and project n vertices (x, y, z triples, object units):
 *   X = (m0 a + m1 b + m2 c + (tx << 6)) >> 14     (32-bit two's complement sums, low 16 bits)
 *   Y = (m3 a + m4 b + m5 c + (ty << 6)) >> 14     matrix 2.14 (ONE = 16384, row major),
 *   Z = (m6 a + m7 b + m8 c + (tz << 6)) >> 14     translation 8.8 (tx = units * 256)
 *   d = Z < znear ? znear : Z, znear = focal / 2 + 1       (so the quotient fits in 16 bits)
 *   q = (focal << 14) / d                                  (one divs.w, or the table below)
 *   out: sx = cx + ((X q) >> 14), sy = cy - ((Y q) >> 14), sz = Z    (16-bit results)
 * Z is the camera-space depth: larger = farther; the camera looks along +z. focal > 0.
 * k_recip_init(focal) fills a table of q for d = 0 .. KX_RTABN - 1 (exact quotients: the same
 * bits as the divide); k_xform uses it while its focal equals the table's and 0 <= Z < KX_RTABN,
 * and the divide otherwise. Without k_recip_init every vertex takes the divide. */
#define KX_RTABN 8192
void k_xform(const short *in, int n, const short m[9], long tx, long ty, long tz,
             short focal, short cx, short cy, short *out);
void k_recip_init(short focal);             /* about 1.2 M cycles (8192 divides), once */
void k_recip_off(void);                     /* forget the table: every vertex divides */
void k_xform_ref(const short *in, int n, const short m[9], long tx, long ty, long tz,
                 short focal, short cx, short cy, short *out);

/* ------------------------------------------------------------------ k_deform
 * The swim wave (SPEC 5.3): out = rest (nv x, y, z triples), then per group g
 *   a = (amp_g * thrash) >> 8 (low 16 bits), o = (a * sintab[(phase + ph_g) & 1023]) >> 14,
 *   out[off] += o for each member slot (off = byte offset vertex * 6 + axis * 2).
 * Group table (words): ngroups, then per group: amp, ph, count, count byte offsets.
 * A vertex moved on two axes (shark: x and y) is a member of two groups. sintab is the
 * 1024-entry 2.14 table of tools/mksin.py (symbol `sintab`). */
void k_deform(const short *rest, int nv, short *out, const short *grp, int phase, int thrash);
void k_deform_ref(const short *rest, int nv, short *out, const short *grp, int phase, int thrash);

/* ------------------------------------------------------------------ k_cull
 * Back-face cull + flat shade + depth key on k_xform's (sx, sy, sz) triples (scene.c's
 * cull_shade with the M2 depth convention): for each triangle t (tri = 3 vertex index bytes,
 * nrm = 2.14 object-space normal) whose screen cross product
 *   (sx_b - sx_a)(sy_c - sy_a) - (sy_b - sy_a)(sx_c - sx_a)   (16-bit differences, 32-bit products)
 * is negative: vt[n] = t, vk[n] = -(sz_a + sz_b + sz_c) (16 bits: far = small key),
 * vp[n] = pens[(d + 16384) >> 11] with d = (nrm . lobj) >> 14 (32-bit; keep |d| <= 16384, the
 * table has 17 entries for unit vectors). Returns n. */
int k_cull(const short *xyz, const UBYTE *tri, const short *nrm, int np, const short *lobj,
           const UBYTE *pens, short *vt, short *vk, UBYTE *vp);
int k_cull_ref(const short *xyz, const UBYTE *tri, const short *nrm, int np, const short *lobj,
               const UBYTE *pens, short *vt, short *vk, UBYTE *vp);

/* ------------------------------------------------------------------ k_blit_tri
 * Blitter triangle, the triangle-only fast path of Rubik's blit_quad (spike/src/blitfill.s):
 * the same three line blits (XOR, SING, first dot to the dummy word, the top row's vertices one
 * row up), the same area fill, masked copies and scratch clear, so the same pixels as
 * blit_quad on the quad (top, top, next, next) (spike/tests/run_kfuzz.sh: blitter simulator
 * under vamos; atlkern KREPORT: checksums on the real blitter). Differences that change no
 * pixel: three edges instead of four, no line records, registers that do not change between
 * blits written once per triangle (modulos, masks) or once per frame (first/last word masks),
 * pens decoded once (k_pen_rec).
 *   k_blit_init(cfg)    copies the BlitCfg (spike/src/blitcfg.h layout); again after any change
 *   k_blit_planes(pl)   new destination planes (after a buffer swap)
 *   k_blit_begin()      after OwnBlitter + WaitBlit, once per frame (or after another blitter
 *                       user): writes BLTAFWM/BLTALWM
 *   k_blit_tri(p0, p1, p2, pen)   p = (x, y) of each vertex; returns 0 = queued (the blitter may
 *                       still run: WaitBlit before touching the planes with the CPU), 1 = not
 *                       handled (a vertex outside the buffer, one row, or on row 0): draw it
 *                       with the CPU filler after WaitBlit, as for blit_quad.
 *   k_pen_rec(pw, rec)  pattern words pw[4] (row parity 0, one per plane, blit_quad's format)
 *                       -> rec[4]: BLTCON0 << 16 | B offset (0 or bytes per row) */
#ifndef BLITCFG_H
typedef struct {
    UBYTE *planes[4];        /*  0 destination planes */
    UBYTE *scratch;          /* 16 chip: one plane, h + 1 rows, all zero */
    UBYTE *pattern;          /* 20 chip: h + 1 rows of $AAAA (even rows) / $5555 (odd rows) */
    UBYTE *dummy;            /* 24 chip: the first dot of each edge line is written here */
    UBYTE *custom;           /* 28 $DFF000 */
    UWORD *rowtab;           /* 32 byte offset of each row, h + 1 entries */
    long bpr, w, h, depth;   /* 36 40 44 48 */
    long flags;              /* 52 bit 0: wait for the blitter at the end of each quad */
    ULONG waits;             /* 56 blitter-busy polls */
} BlitCfg;
#endif
void k_blit_init(const BlitCfg *cfg __asm("a0"));
void k_blit_planes(UBYTE **planes __asm("a0"));
void k_blit_begin(void);
int k_blit_tri(const short *p0 __asm("a0"), const short *p1 __asm("a1"), const short *p2 __asm("a2"),
               const ULONG *pen __asm("a3"));
void k_pen_rec(const UWORD *pw, ULONG *rec, long bpr, int depth);   /* C, kglue.c */

/* k_blit_list(list, n): k_blit_tri for list[0], list[1], ... in order, software-pipelined (the
 * next triangle's sort, checks, box and line registers are computed while the current one's
 * four masked copies run). Stops before the first triangle k_blit_tri would decline and
 * returns how many it queued: if that is less than n, draw list[ret] with the CPU (after
 * WaitBlit) and call again from list + ret + 1. Same pixels as k_blit_tri one by one
 * (spike/tests/run_kfuzz.sh). */
typedef struct { const short *p[3]; const ULONG *pen; } KTri;
int k_blit_list(const KTri *list __asm("a0"), long n __asm("d0"));


#endif

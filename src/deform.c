/* deform.c - the swim wave: per creature the group offsets (SPEC 5.3) from htail, v and vtail, in the
 * mesh's group order; k_deform (kernels.h) then adds them to the rest pose. Term values are in 1/16
 * tank unit; the result is a short in the mesh's world units. Formulas: tools/ref_model.py. */
#include "atl.h"
#include "imath.h"

#define RRAD_A 186379L    /* the original's RRAD = 0.01745 rad per "degree", in A units (2^26 / 2 pi x 0.01745) */

void deform_init(void) { }

/* sin(( htail + off ) degrees x RRAD) in 2.14; htail in 16.16 degrees, off whole degrees */
static short rsin(LONG htail, int off)
{
    LONG h = htail + ((LONG)off << 16);
    LONG ideg = h >> 16;                                    /* floor: htail can be negative */
    ULONG frac = (ULONG)(h & 0xFFFF);
    LONG a = smul32_16(RRAD_A, (short)ideg) + (LONG)(mulu16((UWORD)frac, (UWORD)(RRAD_A >> 2)) >> 14);   /* |ideg| < 1100 */
    return sin_a(a);
}

/* M5: the phase of term i is htail + off_i whole degrees, so ideg = (htail >> 16) + off_i and frac is the same for
   every term: rsin's angle is a0 + RRAD_A * off_i with a0 from htail alone (exact: |ideg| < 1100, no wrap). The
   products RRAD_A * off_i are constants below, and the helpers are inlined: the same bits as M4's eight rsin and
   term calls per creature. */
static inline __attribute__((always_inline)) LONG rsin_base(LONG htail)
{
    LONG ideg = htail >> 16;
    ULONG frac = (ULONG)(htail & 0xFFFF);
    return smul32_16(RRAD_A, (short)ideg) + (LONG)(mulu16((UWORD)frac, (UWORD)(RRAD_A >> 2)) >> 14);
}

/* (coef x v x s) in 1/16 unit: v 8.24, s 2.14 */
static inline __attribute__((always_inline)) LONG term(LONG v, short s, LONG coef)
{
    LONG vq = v >> 12;                                      /* 8.12 */
    LONG u = smul32_16(vq, s) >> 10;                        /* 8.16 */
    return (smul32_16(u, (short)coef) + (1L << 11)) >> 12;  /* -> 1/16 */
}

static LONG chomp_term(LONG v)
{
    LONG d;
    if (v <= 2L * V_ONE)
        return 0;
    d = (v - 2L * V_ONE) >> 8;                              /* 8.16 */
    return -((smul32_16(d, 200) + (1L << 11)) >> 12);
}

#define PH(d) ((d) * RRAD_A)  /* a phase offset of d whole degrees in A units (exact) */
static const short whale_coef[8] = {105, 175, 259, 336, 420, 455, 455, 455};   /* mult x 70 */
static const LONG whale_ph[8] = {PH(0), PH(10), PH(15), PH(23), PH(28), PH(35), PH(40), PH(55)};
static const short dolph_coef[8] = {70, 140, 210, 70, 280, 315, 350, 420};
static const LONG dolph_ph[8] = {PH(0), PH(4), PH(6), PH(0), PH(10), PH(15), PH(20), PH(30)};
static const short shark_coef[4] = {30, 90, 150, 200};                         /* mult x 50 */
static const LONG shark_ph[4] = {PH(0), PH(45), PH(90), PH(110)};

void deform_offsets(const Fish *f, const MeshLod *lod, short *goff)
{
    LONG t[T_NTERMS], a0 = rsin_base(f->htail);
    int i, g;
    if (f->kind == K_SHARK) {
        for (i = 0; i < 4; i++)
            t[T_SEG1 + i] = term(f->v, sin_a_inl(a0 + shark_ph[i]), shark_coef[i]);
        /* segup = 50 v vtail (vtail in degrees, 16.16) */
        t[T_SEGUP] = (smul32_16(smul32_16(f->v >> 12, (short)(f->vtail >> 6)) >> 8, 50) + (1L << 9)) >> 10;   /* |vtail| <= 0.5 */
        t[T_CHOMP] = chomp_term(f->v);
    } else if (f->kind == K_WHALE) {
        for (i = 0; i < 8; i++)
            t[T_SEG0 + i] = term(f->v, sin_a_inl(a0 + whale_ph[i]), whale_coef[i]);
        t[T_CHOMP] = chomp_term(f->v);
    } else {
        for (i = 0; i < 8; i++)
            t[T_SEG0 + i] = term(f->v, sin_a_inl(a0 + dolph_ph[i]), dolph_coef[i]);
        t[T_CHOMP] = 100L * 16;
    }
    for (g = 0; g < lod->ngroups; g++) {
        const MeshGroup *gr = &lod->groups[g];
        LONG p = smul32_16(t[gr->term], gr->mult1000);      /* 1/16000 unit */
        goff[g] = (short)(p >= 0 ? udiv_q15(p + 8000, 16000) : -udiv_q15(-p + 8000, 16000));
    }
}

LONG deform_pitch(const Fish *f)
{
    LONG d;                                                 /* degrees, 28 fractional bits */
    if (f->kind == K_WHALE)
        d = smul32_16(f->v >> 10, rsin(f->htail, -160));
    else if (f->kind == K_DOLPHIN)
        d = smul32_16(f->v >> 10, rsin(f->htail, 180));
    else
        return 0;
    return smul32_16(186413L, (short)(d >> 18)) >> 10;      /* degrees (10 fractional bits) -> A; |d >> 18| < 2^14 */
}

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

/* (coef x v x s) in 1/16 unit: v 8.24, s 2.14 */
static LONG term(LONG v, short s, LONG coef)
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

static const short whale_coef[8] = {105, 175, 259, 336, 420, 455, 455, 455};   /* mult x 70 */
static const short whale_ph[8] = {0, 10, 15, 23, 28, 35, 40, 55};
static const short dolph_coef[8] = {70, 140, 210, 70, 280, 315, 350, 420};
static const short dolph_ph[8] = {0, 4, 6, 0, 10, 15, 20, 30};
static const short shark_coef[4] = {30, 90, 150, 200};                         /* mult x 50 */
static const short shark_ph[4] = {0, 45, 90, 110};

void deform_offsets(const Fish *f, const MeshLod *lod, short *goff)
{
    LONG t[T_NTERMS];
    int i, g;
    if (f->kind == K_SHARK) {
        for (i = 0; i < 4; i++)
            t[T_SEG1 + i] = term(f->v, rsin(f->htail, shark_ph[i]), shark_coef[i]);
        /* segup = 50 v vtail (vtail in degrees, 16.16) */
        t[T_SEGUP] = (smul32_16(smul32_16(f->v >> 12, (short)(f->vtail >> 6)) >> 8, 50) + (1L << 9)) >> 10;   /* |vtail| <= 0.5 */
        t[T_CHOMP] = chomp_term(f->v);
    } else if (f->kind == K_WHALE) {
        for (i = 0; i < 8; i++)
            t[T_SEG0 + i] = term(f->v, rsin(f->htail, whale_ph[i]), whale_coef[i]);
        t[T_CHOMP] = chomp_term(f->v);
    } else {
        for (i = 0; i < 8; i++)
            t[T_SEG0 + i] = term(f->v, rsin(f->htail, dolph_ph[i]), dolph_coef[i]);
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

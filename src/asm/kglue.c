/* kglue.c - the C parts of the M2 kernels' set-up (kernels.h): the reciprocal table that
 * k_xform reads (it lives in k_xform.s's work area, right after its locals) and the pen
 * records of k_blit_tri. Called once, not per frame. */
#include "kernels.h"

extern short kx_rtab[KX_RTABN];      /* k_xform.s */
extern short kx_rfocal;              /* focal of the table, 0 = none */
extern short kx_rn;                  /* entries in use: KX_RTABN or 0 */

void k_recip_init(short focal)
{
    short znear = (short)(focal / 2 + 1);
    long f14 = (long)focal << 14;
    int d;
    for (d = 0; d < KX_RTABN; d++)
        kx_rtab[d] = (short)(f14 / (d < znear ? znear : d));    /* = divs.w, d >= znear > 0 */
    kx_rfocal = focal;
    kx_rn = KX_RTABN;
}

void k_recip_off(void)
{
    kx_rfocal = 0;
    kx_rn = 0;
}

/* blit_quad's per-plane decision (spike/src/blitfill.s .cp): 0 -> D = ~A C, $FFFF -> D = A + C,
 * else the checkerboard D = A B + ~A C with B one row lower unless the word is $AAAA */
void k_pen_rec(const UWORD *pw, ULONG *rec, long bpr, int depth)
{
    int p;
    for (p = 0; p < depth; p++) {
        UWORD w = pw[p];
        if (w == 0) rec[p] = 0x0B0AUL << 16;
        else if (w == 0xFFFF) rec[p] = 0x0BFAUL << 16;
        else rec[p] = (0x0FCAUL << 16) | (w == 0xAAAA ? 0 : (UWORD)bpr);
    }
}

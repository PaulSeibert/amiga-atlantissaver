/* kstub.c - the red run of run_kfuzz.sh (KSTUB=1): the kernels' symbols with no work done.
 * k_fuzz must FAIL against these. Spike test code. */
#include "../src/blitcfg.h"
#include "../../src/asm/kernels.h"

short kx_rtab[KX_RTABN];
short kx_rfocal, kx_rn;

void k_xform(const short *in, int n, const short m[9], long tx, long ty, long tz,
             short focal, short cx, short cy, short *out)
{
    (void)in; (void)n; (void)m; (void)tx; (void)ty; (void)tz; (void)focal; (void)cx; (void)cy; (void)out;
}
void k_deform(const short *rest, int nv, short *out, const short *grp, int phase, int thrash)
{
    (void)rest; (void)nv; (void)out; (void)grp; (void)phase; (void)thrash;
}
void k_blit_init(const BlitCfg *cfg __asm("a0")) { (void)cfg; }
void k_blit_planes(UBYTE **planes __asm("a0")) { (void)planes; }
void k_blit_begin(void) { }
int k_blit_tri(const short *p0 __asm("a0"), const short *p1 __asm("a1"), const short *p2 __asm("a2"),
               const ULONG *pen __asm("a3"))
{
    (void)p0; (void)p1; (void)p2; (void)pen;
    return 1;
}
int k_cull(const short *xyz, const UBYTE *tri, const short *nrm, int np, const short *lobj,
           const UBYTE *pens, short *vt, short *vk, UBYTE *vp)
{
    (void)xyz; (void)tri; (void)nrm; (void)np; (void)lobj; (void)pens; (void)vt; (void)vk; (void)vp;
    return 0;
}
void k_blit_guard(UBYTE *gscr __asm("a0"), UWORD *growt __asm("a1"), long g __asm("d0"), long gbpr __asm("d1"))
{
    (void)gscr; (void)growt; (void)g; (void)gbpr;
}

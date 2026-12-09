/* kasm_stub.c - the red run of tests/run_kasm_test.sh (KSTUB=1): the assembly kernels' symbols doing
 * nothing, so test_kasm must FAIL. Test code. */
#include "kernels.h"
#include "blitcfg.h"

short k_qtab[16384];
UWORD k_qtab_n;
void k_xform_a(const XformCfg *c, const short (*v)[3], int n, short *sx) { (void)c; (void)v; (void)n; (void)sx; }
void k_deform_a(const MeshLod *lod __asm("a0"), const short *goff __asm("a1"), short (*out)[3] __asm("a2"))
{
    (void)lod; (void)goff; (void)out;
}
int k_cull_a(const MeshLod *lod, const short *sx, const short *sy, const short *sz, const short *lobj,
             int far_set, const UBYTE *penmap, LONG *key, UWORD *info)
{
    (void)lod; (void)sx; (void)sy; (void)sz; (void)lobj; (void)far_set; (void)penmap; (void)key; (void)info;
    return 0;
}

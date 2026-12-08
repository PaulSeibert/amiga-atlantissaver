/* blitcfg.h - M0 spike: the blitter filler's set-up, as Rubik's render.h BlitCfg (blitfill.s
 * uses the field offsets: keep them in step). */
#ifndef BLITCFG_H
#define BLITCFG_H
#include <exec/types.h>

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

int blit_quad(const short *x __asm("a0"), const short *y __asm("a1"), const UWORD *pw __asm("a2"),
              BlitCfg *bc __asm("a3"));
int fill_setup(UBYTE **planes __asm("a0"), const short *rcp __asm("a1"), long bpr __asm("d0"),
               long w __asm("d1"), long h __asm("d2"), long depth __asm("d3"));
int fill_quad_asm(const short *x __asm("a0"), const short *y __asm("a1"), const UWORD *pw __asm("a2"));
void fill_planes(UBYTE **planes __asm("a0"));

#endif

/* fillref.h - M0 spike: C reference polygon fillers (no Amiga headers needed).
 * fr_quad   = Rubik's fill_quad_c (rubik/src/render.c), the reference that fill.s matches.
 * fr_tri    = a straightforward triangle fill with the same edge rules (per row the min and
 *             max of each edge's 24.8 DDA value; horizontal edges add both end points).
 * Pattern words pw[parity][plane] as Rubik's RCfg.pw[t]. */
#ifndef FILLREF_H
#define FILLREF_H

#ifdef HOSTBUILD
#include <stdint.h>
typedef uint8_t UBYTE;
typedef uint16_t UWORD;
typedef uint32_t ULONG;
#else
#include <exec/types.h>
#endif

#define FR_MAXH 256

extern short fr_recip[FR_MAXH + 1];     /* 32767 / n, the table fill.s also uses */
extern UBYTE *fr_pl[4];

void fr_setup(UBYTE **planes, int bpr, int w, int h, int depth);
void fr_planes(UBYTE **planes);
void fr_pens(UWORD pw[2][4], int penA, int penB);
void fr_quad(const short *x, const short *y, const UWORD *pw);
void fr_tri(const short *x, const short *y, const UWORD *pw);

#endif

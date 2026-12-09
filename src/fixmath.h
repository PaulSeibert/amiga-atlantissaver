/* fixmath.h - angles and trigonometry in integers (no FPU, no libm).
 *
 * Angle format "A": a LONG with 2^26 units per turn = 1/1024 of a turn times 65536 (so
 * sintab's index is a >> 16).  0.4 degrees = 74565, 180 degrees = 2^25.  Additions wrap modulo
 * 2^32 (64 turns), which the sine and cosine do not mind. */
#ifndef FIXMATH_H
#define FIXMATH_H
#include "atl_types.h"

#define A_TURN 67108864L           /* 2^26 */
#define A_180  33554432L
#define A_90   16777216L
#define A_45    8388608L

extern const short sintab[1024];   /* build/sintab.c (tools/mksin.py): sin * 16384 */
extern const long atantab[257];    /* build/atantab.c (tools/mkatan.py) */
extern const unsigned short hyptab[257];
extern const long sin30q[257];     /* sin of the first quarter turn, 2.30 */

short sin_a(LONG a);               /* 2.14, linear interpolation between table entries (matrices) */
short cos_a(LONG a);
LONG sin30(LONG a);                /* 2.30 (error 5e-6): the simulation's heading components */
LONG cos30(LONG a);
LONG atan2_a(LONG y, LONG x);      /* result in (-A_180, A_180]; atan2(0, 0) = 0; error 0.0005 degree */
LONG hyp_l(LONG x, LONG y);        /* sqrt(x*x + y*y), relative error 2e-5 */
LONG a_wrap(LONG a);               /* normalise to [-A_180, A_180) */

#endif

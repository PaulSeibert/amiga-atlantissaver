/* ksim.h - software blitter for the vamos tests (see ksim.c). */
#ifndef KSIM_H
#define KSIM_H
#include <exec/types.h>

#define KSIM_MAXRANGE 16
extern UWORD ksim_regs[256];                  /* the fake $DFF000 .. $DFF1FF */
extern long ksim_blits, ksim_errors, ksim_lines, ksim_words;
void ksim_reset_ranges(void);
void ksim_range(const void *p, long len);     /* memory the blits may touch */
void ksim_go(void);                           /* perform the blit the registers describe */
void ksim_scramble(ULONG seed);               /* random register contents, blitter idle */

#endif

/* common.h - Amiga helpers (from the M0 spike): output to Work:, timing, the double-buffered 320x200x4
 * custom screen with Rubik's two swap methods and the UCopList water bands, and screenshot requests
 * to the WinUAE runner. V33 only. */
#ifndef COMMON_H
#define COMMON_H
#include <exec/types.h>
#include <graphics/gfx.h>
#include <intuition/screens.h>

extern struct IntuitionBase *IntuitionBase;
extern struct GfxBase *GfxBase;
extern const char *kk;                  /* "k13", "k31", or "kNN" from exec's version */

int libs_open(void);
void libs_close(void);
int out_open(const char *name);         /* Work:atl-NAME-KK.txt (stdout when Work: is absent) */
void out_close(void);
void pr(const char *fmt, ...);          /* %d %ld (long), %x (8 hex), %s, %q (long/10, 1 dec),
                                           %h (long/100, 2 dec) */
ULONG now_ticks(void);                  /* DateStamp: 1/50 s */
extern volatile ULONG vbcount;          /* own VERTB server */
void vb_add(void);
void vb_rem(void);
int beam(void);                         /* raster line now (VPOSR/VHPOSR) */
void shot(const char *name);            /* ask the runner for a screenshot and wait for it */
ULONG avail_chip(void);
ULONG avail_all(void);

/* the display: two 32000-byte chip buffers, each 4 contiguous 8000-byte planes */
#define SW 320
#define SH 200
#define PLSZ 8000L
extern struct Screen *scr;
extern struct BitMap sbm[2];
extern UBYTE *sbuf[2];
extern int back;                        /* the buffer being drawn (the hidden one) */
extern int swap_scroll;                 /* 1 = ScrollVPort + WaitTOF, 0 = MakeScreen + RethinkDisplay */
#define SWAP_ASYNC_DEFAULT 0             /* M5: 1 = the KS1.3 swap in its own task */
extern int swap_async;                  /* 1 (M5): below V39 MakeScreen + RethinkDisplay run in a swap task */
extern int scroll_v33;                  /* 1 (option SCROLL): ScrollVPort below V39 too; 0 (default): MakeScreen + RethinkDisplay */
extern int svp_lines, nstraddle, nskip;
extern long nvb;
typedef struct { short b0, b1, b2; } SwapLog;
int disp_open(const UWORD *pal16, int gradient);   /* shows sbm[0], back = 1; swap_scroll by graphics version;
                                                      gradient: at most this many copper changes of pen 0 for
                                                      the water (UCopList, render_water_copper); 0 = flat */
ULONG disp_cop_bpl1(void);                          /* BPL1PT in the running copper list (checks only) */
void disp_close(void);
void disp_swap(SwapLog *lg);            /* show sbm[back] (waits for the frame), then back ^= 1 */
void disp_swap_begin(SwapLog *lg);      /* the first half: hand sbm[back] to the display, back ^= 1 (no wait) */
void disp_swap_end(SwapLog *lg);        /* the second half: wait until it is shown (the new back is free) */

#endif

/* common.c - M0 spike helpers (see common.h). The swap is Rubik's (rubik/src/main.c
 * draw_frame): MakeScreen + RethinkDisplay below graphics V39, ScrollVPort from V39 on, the
 * ScrollVPort call kept between the screen top + 8 and line 300 minus the longest call seen. */
#include <stdarg.h>
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <hardware/intbits.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <graphics/copper.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include "common.h"
#include "render.h"

#define custom (*(struct Custom *)0xDFF000)

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
extern struct ExecBase *SysBase;
const char *kk = "k??";
static char kkbuf[8];

int libs_open(void)
{
    int v = SysBase->LibNode.lib_Version;
    if (v == 40 && (SysBase->AttnFlags & AFF_68020)) kk = "a12";   /* the A1200 preset (68020, KS3.1) */
    else if (v == 34) kk = "k13";
    else if (v == 40) kk = "k31";
    else { kkbuf[0] = 'k'; kkbuf[1] = (char)('0' + v / 10); kkbuf[2] = (char)('0' + v % 10); kkbuf[3] = 0; kk = kkbuf; }
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 33);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 33);
    return IntuitionBase && GfxBase;
}

void libs_close(void)
{
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    GfxBase = NULL; IntuitionBase = NULL;
}

/* ---------------------------------------------------------------- output */
static BPTR outf;
static int out_own;

int out_open(const char *name)
{
    char fn[64];
    int k = 0;
    const char *p = "Work:atl-";
    BPTR l = Lock((CONST_STRPTR)"Work:", ACCESS_READ);
    if (!l) { outf = Output(); out_own = 0; return 1; }
    UnLock(l);
    while (*p) fn[k++] = *p++;
    while (*name) fn[k++] = *name++;
    fn[k++] = '-';
    for (p = kk; *p; ) fn[k++] = *p++;
    for (p = ".txt"; *p; ) fn[k++] = *p++;
    fn[k] = 0;
    outf = Open((CONST_STRPTR)fn, MODE_NEWFILE);
    out_own = outf != 0;
    if (!outf) outf = Output();
    return 1;
}

void out_close(void)
{
    if (out_own && outf) Close(outf);
    outf = 0; out_own = 0;
}

static int fmtl(char *d, long v)
{
    char t[12]; int n = 0, k = 0;
    unsigned long u;
    if (v < 0) { d[k++] = '-'; u = (unsigned long)(-v); } else u = (unsigned long)v;
    if (u == 0) t[n++] = '0';
    while (u) { t[n++] = (char)('0' + u % 10); u /= 10; }
    while (n) d[k++] = t[--n];
    return k;
}

static int fmtfix(char *d, long v, int dec)       /* v / 10^dec with dec decimals */
{
    long div = dec == 1 ? 10 : 100, a;
    int k = 0, i;
    if (v < 0) { d[k++] = '-'; v = -v; }
    a = v / div;
    k += fmtl(d + k, a);
    d[k++] = '.';
    v %= div;
    for (i = dec - 1; i >= 0; i--) { long p = i ? 10 : 1; d[k++] = (char)('0' + (v / p) % 10); }
    return k;
}

void pr(const char *f, ...)
{
    static char ob[400];
    char *d = ob;
    va_list ap;
    va_start(ap, f);
    while (*f && d < ob + 360) {
        if (*f != '%') { *d++ = *f++; continue; }
        f++;
        if (*f == 'l') f++;
        switch (*f++) {
        case 'd': d += fmtl(d, va_arg(ap, long)); break;
        case 'q': d += fmtfix(d, va_arg(ap, long), 1); break;
        case 'h': d += fmtfix(d, va_arg(ap, long), 2); break;
        case 'x': {
            unsigned long v = va_arg(ap, unsigned long);
            int i;
            for (i = 28; i >= 0; i -= 4) *d++ = "0123456789ABCDEF"[(v >> i) & 15];
            break;
        }
        case 's': { const char *s = va_arg(ap, const char *); while (*s) *d++ = *s++; break; }
        default: *d++ = '%'; break;
        }
    }
    va_end(ap);
    Write(outf, ob, d - ob);
}

ULONG now_ticks(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    return (ULONG)ds.ds_Minute * 3000UL + (ULONG)ds.ds_Tick;
}

ULONG avail_chip(void) { return AvailMem(MEMF_CHIP); }
ULONG avail_all(void) { return AvailMem(MEMF_ANY); }

/* ---------------------------------------------------------------- vertical blanks, beam */
volatile ULONG vbcount;
static struct Interrupt vbint;
static int vbint_on;
static LONG vb_server(void)
{
    vbcount++;
    return 0;
}
void vb_add(void)
{
    if (vbint_on) return;
    vbint.is_Node.ln_Type = NT_INTERRUPT;
    vbint.is_Node.ln_Pri = 0;
    vbint.is_Node.ln_Name = (char *)"atl vblank";
    vbint.is_Data = NULL;
    vbint.is_Code = (void (*)())vb_server;
    AddIntServer(INTB_VERTB, &vbint);
    vbint_on = 1;
}
void vb_rem(void)
{
    if (vbint_on) { RemIntServer(INTB_VERTB, &vbint); vbint_on = 0; }
}

int beam(void)
{
    ULONG v = *(volatile ULONG *)0xDFF004;
    return (int)((v >> 8) & 0x1FF);
}

/* Work:atl-KK-shot-NAME.req: the runner grabs the WinUAE window and deletes the file */
void shot(const char *name)
{
    char fn[64];
    int k = 0, n;
    const char *p = "Work:atl-";
    BPTR fh;
    while (*p) fn[k++] = *p++;
    for (p = kk; *p; ) fn[k++] = *p++;
    for (p = "-shot-"; *p; ) fn[k++] = *p++;
    while (*name) fn[k++] = *name++;
    for (p = ".req"; *p; ) fn[k++] = *p++;
    fn[k] = 0;
    if (!(fh = Open((CONST_STRPTR)fn, MODE_NEWFILE))) return;
    Close(fh);
    for (n = 0; n < 60; n++) {                     /* up to 30 s */
        BPTR l;
        Delay(25);
        if (!(l = Lock((CONST_STRPTR)fn, ACCESS_READ))) break;
        UnLock(l);
    }
}

/* ---------------------------------------------------------------- display */
struct Screen *scr;
struct BitMap sbm[2];
UBYTE *sbuf[2];
int back;
int swap_scroll;
int scroll_v33;                        /* option SCROLL: ScrollVPort below graphics V39 too (M4: it reaches the copper
                                          list on KS1.3, but costs about 216 raster lines per call there) */
int svp_lines = 100, nstraddle, nskip;
long nvb;

static void swap_task_start(void);
static void swap_task_stop(void);

int disp_open(const UWORD *pal16, int gradient)
{
    static struct NewScreen ns;
    int k, p;
    for (k = 0; k < 2; k++) {
        sbuf[k] = (UBYTE *)AllocMem(4 * PLSZ, MEMF_CHIP | MEMF_CLEAR);
        if (!sbuf[k]) return 0;
        InitBitMap(&sbm[k], 4, SW, SH);
        for (p = 0; p < 8; p++) sbm[k].Planes[p] = p < 4 ? sbuf[k] + p * PLSZ : NULL;
    }
    ns.LeftEdge = 0; ns.TopEdge = 0; ns.Width = SW; ns.Height = SH; ns.Depth = 4;
    ns.DetailPen = 1; ns.BlockPen = 0; ns.ViewModes = 0;
    ns.Type = CUSTOMSCREEN | CUSTOMBITMAP | SCREENQUIET;
    ns.CustomBitMap = &sbm[0];
    ns.DefaultTitle = (UBYTE *)"Atlantissaver";
    if (!(scr = OpenScreen(&ns))) return 0;
    LoadRGB4(&scr->ViewPort, (UWORD *)pal16, 16);
    if (gradient) {                                 /* SPEC 5.5: pen 0 changes per line through an OS UCopList */
        static short wline[WATER_MAXCOP];
        static UWORD wcol[WATER_MAXCOP];
        int nw = render_water_copper(wline, wcol, WATER_MAXCOP);
        struct UCopList *ucl = (struct UCopList *)AllocMem(sizeof(struct UCopList), MEMF_PUBLIC | MEMF_CLEAR);
        if (nw > WATER_MAXCOP) nw = WATER_MAXCOP;
        if (nw > gradient) nw = gradient;          /* a shorter list (cost measurements) */
        if (ucl && !UCopperListInit(ucl, nw * 2 + 2)) {   /* one buffer for the whole list (no CBump overflow) */
            FreeMem(ucl, sizeof(struct UCopList));
            ucl = NULL;
        }
        if (ucl) {
            int b;
            for (b = 0; b < nw; b++) {             /* WAIT for the line, then pen 0 = that line's water */
                CWAIT(ucl, wline[b], 0);
                CMOVE(ucl, custom.color[0], wcol[b]);
            }
            CEND(ucl);
            Forbid();
            scr->ViewPort.UCopIns = ucl;            /* CloseScreen frees it (M0, AvailMem checked) */
            Permit();
            MakeScreen(scr);
            RethinkDisplay();
        }
    }
    back = 1;
    swap_scroll = GfxBase->LibNode.lib_Version >= 39 || scroll_v33;
    vb_add();
    if (!swap_scroll && swap_async) swap_task_start();
    return 1;
}

void disp_close(void)
{
    int k;
    swap_task_stop();
    if (scr) {
        if (scr->ViewPort.RasInfo->BitMap != &sbm[0]) {
            scr->ViewPort.RasInfo->BitMap = &sbm[0];
            MakeScreen(scr);
            RethinkDisplay();
        }
        CloseScreen(scr);
        scr = NULL;
        WaitTOF();
    }
    vb_rem();
    for (k = 0; k < 2; k++)
        if (sbuf[k]) { FreeMem(sbuf[k], 4 * PLSZ); sbuf[k] = NULL; }
}

#ifdef ATL_MEASURE
/* the first BPL1PT the running (long-frame) hardware copper list loads, 0 if none: read only, for checks */
ULONG disp_cop_bpl1(void)
{
    struct cprlist *c = GfxBase->ActiView ? GfxBase->ActiView->LOFCprList : NULL;
    UWORD *p;
    ULONG hi = 0, lo = 0;
    int n, got = 0;
    if (!c || !c->start) return 0;
    for (p = c->start, n = 0; n < c->MaxCount && n < 4000; n++, p += 2) {
        if (p[0] == 0xFFFF && p[1] == 0xFFFE) break;
        if (p[0] == 0x0E0 && !(got & 1)) { hi = p[1]; got |= 1; }
        if (p[0] == 0x0E2 && !(got & 2)) { lo = p[1]; got |= 2; }
    }
    return got == 3 ? (hi << 16) | lo : 0;
}
#endif

/* M5, the KS1.3 swap: MakeScreen + RethinkDisplay take a whole frame there (M4: 312 raster lines, the call waits
   for the vertical blank). A small task of priority main + 1 makes that call, so the main task can run the next
   frame's simulation ticks while it waits; if the call spins instead of sleeping, the main task simply waits as
   before (the task has the higher priority). swap_async = 0 (FLICKER's M4 pass) keeps the call in the main task. */
int swap_async = SWAP_ASYNC_DEFAULT;
static struct Task *st_tcb, *st_main;
static UBYTE *st_stack;
#define ST_STACK 8192
static BYTE st_done = -1;              /* main's signal: the task is ready / finished a swap / ended */
static volatile BYTE st_go = -1;       /* the task's signal: swap now */
static volatile int st_quit, st_b1;
static volatile ULONG st_vb;

static void swap_task_main(void)
{
    BYTE go = AllocSignal(-1);
    st_go = go;
    Signal(st_main, 1UL << st_done);                         /* ready (or failed: st_go < 0) */
    if (go >= 0) {
        for (;;) {
            Wait(1UL << go);
            if (st_quit) break;
            MakeScreen(scr);
            RethinkDisplay();
            st_b1 = beam();
            Signal(st_main, 1UL << st_done);
        }
        FreeSignal(go);
    }
    Forbid();                                                /* main frees our memory only after RemTask: */
    Signal(st_main, 1UL << st_done);                         /* we return under Forbid, exec removes us */
}

static void swap_task_stop(void)
{
    if (!st_tcb) return;
    if (st_go >= 0) {
        st_quit = 1;
        Signal(st_tcb, 1UL << st_go);
        Wait(1UL << st_done);
    }
    FreeMem(st_stack, ST_STACK);
    FreeMem(st_tcb, sizeof(struct Task));
    st_tcb = NULL; st_stack = NULL;
    FreeSignal(st_done);
    st_done = -1;
}

static void swap_task_start(void)
{
    st_main = FindTask(NULL);
    st_quit = 0; st_go = -1;
    if ((st_done = AllocSignal(-1)) < 0) return;
    SetSignal(0, 1UL << st_done);
    st_tcb = (struct Task *)AllocMem(sizeof(struct Task), MEMF_PUBLIC | MEMF_CLEAR);
    st_stack = (UBYTE *)AllocMem(ST_STACK, MEMF_CLEAR);
    if (!st_tcb || !st_stack) {
        if (st_tcb) FreeMem(st_tcb, sizeof(struct Task));
        if (st_stack) FreeMem(st_stack, ST_STACK);
        st_tcb = NULL; st_stack = NULL;
        FreeSignal(st_done); st_done = -1;
        return;
    }
    st_tcb->tc_Node.ln_Type = NT_TASK;
    st_tcb->tc_Node.ln_Pri = (BYTE)(st_main->tc_Node.ln_Pri + 1);
    st_tcb->tc_Node.ln_Name = (char *)"atlantissaver swap";
    st_tcb->tc_SPLower = st_stack;
    st_tcb->tc_SPUpper = st_stack + ST_STACK;
    st_tcb->tc_SPReg = st_stack + ST_STACK;
    AddTask(st_tcb, (APTR)swap_task_main, NULL);
    Wait(1UL << st_done);
    if (st_go < 0) {                                         /* no signal in the task: it ended; work inline */
        FreeMem(st_stack, ST_STACK); FreeMem(st_tcb, sizeof(struct Task));
        st_tcb = NULL; st_stack = NULL;
        FreeSignal(st_done); st_done = -1;
    }
}

/* M5: the swap in two halves, so that the caller can run the next frame's simulation while the frame flips:
   disp_swap_begin hands sbm[back] to the display (ScrollVPort, or MakeScreen + RethinkDisplay), and
   disp_swap_end waits until the display shows it, i.e. until a vertical blank has passed since the copper list
   took the new bitmap (the old buffer is free from then on). M4 waited at once (WaitTOF after ScrollVPort). The
   buffer that back points to after begin is the one still on screen until end returns: draw into it only then. */
static ULONG swap_vb1;                 /* vbcount when the new copper list was in place */
static SwapLog *swap_lg_task;
static ULONG swap_vb0;

void disp_swap_begin(SwapLog *lg)
{
    swap_vb0 = vbcount;
    if (lg) lg->b0 = (short)beam();
    scr->ViewPort.RasInfo->BitMap = &sbm[back];
    if (swap_scroll) {
        int top = GfxBase->ActiView->DyOffset + scr->ViewPort.DyOffset, b0, b1, dl;
        int last = 300 - svp_lines;
        if (last < top + 9) last = top + 9;
        for (;;) {
            while ((b0 = beam()) < top + 8 || b0 > last)
                ;
            Forbid();
            b0 = beam();
            if (b0 >= top + 8 && b0 <= last) break;
            Permit();
        }
        ScrollVPort(&scr->ViewPort);
        b1 = beam();
        swap_vb1 = vbcount;
        Permit();
        dl = b1 - b0;
        if (dl < 0) { dl += 313; nstraddle++; }
        if (dl > svp_lines) svp_lines = dl;
        if (lg) { lg->b0 = (short)b0; lg->b1 = (short)b1; }
    } else if (st_tcb) {
        swap_lg_task = lg;
        Signal(st_tcb, 1UL << st_go);                        /* the task (higher priority) starts at once */
        swap_vb1 = swap_vb0;
    } else {
        MakeScreen(scr);
        RethinkDisplay();
        swap_vb1 = swap_vb0;           /* RethinkDisplay: the new list counts from a frame start inside the call */
        if (lg) lg->b1 = (short)beam();
    }
    back ^= 1;
}

void disp_swap_end(SwapLog *lg)
{
    if (!swap_scroll && st_tcb) {
        Wait(1UL << st_done);                                /* the task's MakeScreen + RethinkDisplay returned */
        if (swap_lg_task) swap_lg_task->b1 = (short)st_b1;
        swap_lg_task = NULL;
    }
    if (vbcount == swap_vb1) WaitTOF();
    else if (!swap_scroll) nskip++;
    nvb += vbcount - swap_vb0;
    if (lg) lg->b2 = (short)beam();
}

void disp_swap(SwapLog *lg)
{
    disp_swap_begin(lg);
    disp_swap_end(lg);
}

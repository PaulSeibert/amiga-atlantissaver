/* atlucop - Atlantissaver milestone M0 spike (C): an OS user copper list (UCopList) water
 * gradient on a 320x200x4 custom screen, V33 calls only (CINIT/CWAIT/CMOVE/CEND, MakeScreen,
 * RethinkDisplay). Checks, written to Work:atl-ucop-KK.txt:
 *   1. the 10 band colours are in the copper list the hardware runs (GfxBase->ActiView->
 *      LOFCprList) after attaching, and after every double-buffer swap, with Rubik's two swap
 *      methods (MakeScreen + RethinkDisplay; ScrollVPort + WaitTOF), 150 frames each, the
 *      buffer cleared to pen 0 by BltClear and fish polygons drawn in pens 1..8 every frame;
 *   2. raster lines of every swap (Rubik's FLICKER log);
 *   3. CloseScreen frees the UCopList: AvailMem before / after open-close cycles;
 *   4. screenshots (Work:atl-KK-shot-*.req -> the runner) to look at. Spike code. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <graphics/copper.h>
#include <graphics/gfxmacros.h>
#include <hardware/custom.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "common.h"
#include "fillref.h"
#include "blitcfg.h"

extern struct ExecBase *SysBase;
extern const short sintab[1024];
#define custom (*(struct Custom *)0xDFF000)

static const char version[] __attribute__((used)) = "$VER: atlucop 0.1 (8.12.2026) M0 spike";

static const UWORD pal[16] = {0x024, 0x123, 0x234, 0x345, 0x456, 0x568, 0x679, 0x78A, 0x9BC,
                              0x035, 0x046, 0x057, 0x068, 0x079, 0x08A, 0xFFF};
#define NB 10
static const UWORD band[NB] = {0x3AE, 0x39D, 0x38C, 0x27B, 0x26A, 0x259, 0x148, 0x137, 0x126, 0x015};
static UWORD pw[9][2][4];

static struct UCopList *ucl;

static int attach_ucl(void)
{
    int b;
    ucl = (struct UCopList *)AllocMem(sizeof(struct UCopList), MEMF_PUBLIC | MEMF_CLEAR);
    if (!ucl) return 0;
    CINIT(ucl, NB * 2 + 2);
    for (b = 0; b < NB; b++) {
        CWAIT(ucl, b * (SH / NB), 0);
        CMOVE(ucl, custom.color[0], band[b]);
    }
    CEND(ucl);
    Forbid();
    scr->ViewPort.UCopIns = ucl;
    Permit();
    MakeScreen(scr);
    RethinkDisplay();
    return 1;
}

/* how many of the band colours (in order) are MOVEs to COLOR00 in the running copper list */
static int cop_bands(int *nmoves)
{
    struct cprlist *cl = GfxBase->ActiView ? GfxBase->ActiView->LOFCprList : NULL;
    UWORD *p;
    int i, n, b = 0;
    *nmoves = 0;
    if (!cl || !cl->start) return -1;
    p = cl->start; n = cl->MaxCount;
    for (i = 0; i < n; i++, p += 2) {
        if (p[0] == 0xFFFF && p[1] == 0xFFFE) break;
        if (!(p[0] & 1) && (p[0] & 0x1FE) == 0x180) {
            (*nmoves)++;
            if (b < NB && p[1] == band[b]) b++;
        }
    }
    return b;
}

/* a few fish-like polygons: body (two quads), tail (triangle as a quad, top vertex repeated) */
static void draw_fish(int f)
{
    int i;
    for (i = 0; i < 6; i++) {
        int cx = 20 + ((f * (2 + i) + i * 53) % 280), cy = 20 + i * 30 + ((sintab[(f * 8 + i * 100) & 1023] * 6L) >> 14);
        short bx[4] = {(short)(cx - 18), (short)cx, (short)(cx + 18), (short)cx};
        short by[4] = {(short)cy, (short)(cy - 8), (short)cy, (short)(cy + 8)};
        short tx[4] = {(short)(cx - 18), (short)(cx - 18), (short)(cx - 30), (short)(cx - 30)};
        short ty[4] = {(short)cy, (short)cy, (short)(cy + 7), (short)(cy - 7)};
        const UWORD *pp = &pw[1 + (i + f / 25) % 8][0][0];
        if (fill_quad_asm(bx, by, pp)) fr_quad(bx, by, pp);
        if (fill_quad_asm(tx, ty, pp)) fr_quad(tx, ty, pp);
    }
}

static void target(void)
{
    fr_planes((UBYTE **)sbm[back].Planes);
    fill_planes((UBYTE **)sbm[back].Planes);
}

static int run_method(int method, int frames)
{
    static SwapLog lg[160];
    int i, ok = 0, bad_first = -1, lo = 999, hi = -1, nm = 0, nmmin = 999;
    long sum = 0;
    ULONG vb0, t0, t;
    char nm_shot[24] = "ucop-m0-mid";
    swap_scroll = method;
    nstraddle = nskip = 0; nvb = 0;
    vb0 = vbcount;
    t0 = now_ticks();
    for (i = 0; i < frames; i++) {
        int b;
        BltClear(sbuf[back], 4 * PLSZ, 1);         /* pen 0 everywhere: the bands show through */
        draw_fish(i + method * 1000);
        disp_swap(&lg[i]);
        target();
        b = cop_bands(&nm);
        if (nm < nmmin) nmmin = nm;
        if (b == NB) ok++;
        else if (bad_first < 0) bad_first = i;
        if (i == frames / 2) {                  /* the screenshot pause is not counted */
            ULONG p0 = vbcount, q0 = now_ticks();
            nm_shot[6] = (char)('0' + method);
            shot(nm_shot);
            WaitTOF();
            vb0 += vbcount - p0;
            t0 += now_ticks() - q0;
        }
    }
    t = now_ticks() - t0;
    for (i = 0; i < frames; i++) {
        int dl = lg[i].b1 - lg[i].b0;
        if (dl < 0) dl += 313;
        if (dl < lo) lo = dl;
        if (dl > hi) hi = dl;
        sum += dl;
    }
    pr("%s: %ld frames (screenshot pause excluded), all %ld bands in the running copper list after %ld/%ld swaps%s",
       method ? "ScrollVPort + WaitTOF" : "MakeScreen + RethinkDisplay", (long)frames, (long)NB, (long)ok,
       (long)frames, bad_first >= 0 ? " FIRST MISSING at frame " : "");
    if (bad_first >= 0) pr("%ld", (long)bad_first);
    pr("\n  COLOR00 moves in the list min %ld; swap call took %ld/%ld/%ld raster lines (min/avg/max), "
       "started at line %ld..%ld; vertical blanks per swap %h",
       (long)nmmin, (long)lo, sum / frames, (long)hi, (long)lg[0].b0, (long)lg[frames - 1].b0,
       (long)(vbcount - vb0) * 100 / frames);
    if (method) pr(", calls that ran into the next frame %ld/%ld\n", (long)nstraddle, (long)frames);
    else pr(", RethinkDisplay spanned a vertical blank %ld/%ld\n", (long)nskip, (long)frames);
    pr("R ucop method=%ld frames=%ld ok=%ld straddle=%ld ticks=%ld vb=%ld\n", (long)method, (long)frames,
       (long)ok, (long)nstraddle, (long)t, (long)(vbcount - vb0));
    return ok == frames;
}

static ULONG mchip, mall;
static void mem_now(void) { mchip = avail_chip(); mall = avail_all(); }

/* open + (optional) UCopList + close; returns chip/all deltas while open */
static int cycle(int with_ucl, int test, long *dchip_open, long *dall_open, int *pass)
{
    ULONG c0 = avail_chip(), a0 = avail_all();
    int k;
    if (!disp_open(pal)) return 0;
    fr_setup((UBYTE **)sbm[back].Planes, SW / 8, SW, SH, 4);
    if (!fill_setup((UBYTE **)sbm[back].Planes, fr_recip, SW / 8, SW, SH, 4)) { disp_close(); return 0; }
    for (k = 1; k <= 8; k++) fr_pens(pw[k], k, k);
    if (with_ucl && !attach_ucl()) { disp_close(); return 0; }
    *dchip_open = (long)(c0 - avail_chip());
    *dall_open = (long)(a0 - avail_all());
    if (test) {
        int nm, b = cop_bands(&nm);
        pr("after CINIT/CWAIT/CMOVE/CEND + MakeScreen + RethinkDisplay: %ld of %ld bands in the running copper list (%ld COLOR00 moves)\n",
           (long)b, (long)NB, (long)nm);
        pr("R ucop attach bands=%ld\n", (long)b);
        BltClear(sbuf[back], 4 * PLSZ, 1);
        draw_fish(0);
        disp_swap(NULL);
        target();
        shot("ucop-start");
        *pass = (b == NB);
        *pass &= run_method(0, 150);
        *pass &= run_method(1, 150);
        shot("ucop-end");
    }
    disp_close();                               /* CloseScreen: must free the UCopList */
    ucl = NULL;
    return 1;
}

int main(void)
{
    long dc, da, dc_plain, da_plain, dc_ucl, da_ucl;
    ULONG c_base, a_base;
    int pass = 0, ok = 1;
    if (!libs_open()) { libs_close(); return 20; }
    out_open("ucop");
    pr("atlucop: exec %ld.%ld graphics %ld.%ld, UCopList %ld bytes\n", (long)SysBase->LibNode.lib_Version,
       (long)SysBase->SoftVer, (long)GfxBase->LibNode.lib_Version, (long)GfxBase->LibNode.lib_Revision,
       (long)sizeof(struct UCopList));
    ok &= cycle(1, 0, &dc, &da, &pass);             /* warm-up: first-use allocations settle */
    Delay(10);
    mem_now(); c_base = mchip; a_base = mall;
    ok &= cycle(0, 0, &dc_plain, &da_plain, &pass);
    ok &= cycle(1, 1, &dc_ucl, &da_ucl, &pass);
    Delay(10);
    mem_now();
    pr("memory while open: plain screen chip %ld / all %ld bytes; with the UCopList chip %ld / all %ld "
       "(after the test frames)\n", dc_plain, da_plain, dc_ucl, da_ucl);
    pr("AvailMem before the two open/close cycles chip %ld all %ld, after chip %ld all %ld: %s\n",
       (long)c_base, (long)a_base, (long)mchip, (long)mall,
       (c_base == mchip && a_base == mall) ? "equal" : "DIFFERENT");
    pr("R ucop mem chip0=%ld all0=%ld chip1=%ld all1=%ld openplain=%ld openucl=%ld\n", (long)c_base,
       (long)a_base, (long)mchip, (long)mall, da_plain, da_ucl);
    ok &= cycle(1, 0, &dc, &da, &pass) && cycle(1, 0, &dc, &da, &pass);
    Delay(10);
    pr("after two more open/attach/close cycles: chip %ld all %ld (%s)\n", (long)avail_chip(), (long)avail_all(),
       (avail_chip() == c_base && avail_all() == a_base) ? "equal to before" : "DIFFERENT");
    pr("R ucop mem2 chip=%ld all=%ld\n", (long)avail_chip(), (long)avail_all());
    pr("UCopList check: %s\n", (ok && pass && c_base == mchip && a_base == mall) ? "PASS" : "FAIL");
    out_close();
    libs_close();
    return 0;
}

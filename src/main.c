/* atlantissaver - swimming sharks, a dolphin and whales (after the xscreensaver "atlantis" hack) for
 * the Amiga: Intuition window, F for a full-screen 320x200x4 double-buffered screen with an OS
 * UCopList water gradient, blitter fill. V33 APIs only, 68000, no FPU (SPEC 3, 5).
 *
 *   atlantissaver [FULL] [NOBLIT] [NOKERNEL] [SCENE 3|5|7] [SEED n] [LOD n] [WATER 2|3] [SCROLL]    the scene
 *                             SCENE 3 (default, D1): one shark (the original's -num_sharks 1), the dolphin
 *                             and the mother whale; 5: three sharks too; 7: four sharks and the baby.
 *                             NOKERNEL: the C reference kernels instead of the 68000 ones
 *                             WATER: the full-screen water gradient (render.c): 2 dithered per line along a
 *                             hue-keeping path (97 copper changes; default with ScrollVPort, V39+), 3 the same
 *                             path with 9 changes (default below V39: RethinkDisplay merges the list per frame)
 *                             SCROLL: swap by ScrollVPort below V39 too, with the full gradient (slower on KS1.3)
 *   atlantissaver REPORT      deterministic self-test text (report.c), Work:atl-report-KK.txt
 *   atlantissaver BENCH       renderer timing, Work:atl-bench-KK.txt
 *   atlantissaver FLICKER     swap timing in full screen, Work:atl-flicker-KK.txt
 *   atlantissaver SHOTS       screenshot requests for the WinUAE runner (test hook)
 *   atlantissaver DONE        writes the done marker (test hook)
 * Keys: F window / full screen, Space pause, Esc or Q quit; a mouse click quits in full screen. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include "common.h"
#include "render.h"
#include "report.h"
#include "kernels.h"
#include "fixmath.h"

extern struct ExecBase *SysBase;
static const char version[] __attribute__((used)) = "$VER: atlantissaver 0.2 (9.12.2026) M2";

static int fullscreen, noblit, seed = 1, lodarg = -1, paused, demo, scene_n = 3;
static int water_arg = -1;             /* WATER n, -1: by the swap method (2 with ScrollVPort, 3 without) */
static int water = WATER_MAXCOP;        /* full screen: copper changes for the water gradient (UCopList); 0 = flat pen 0 */
#define CATCHUP 8                      /* sim ticks per frame at most: 100 percent real time down to 6.25 fps */
static Sim sim;
static RenderCfg cfg;
static UWORD pal[16];

/* ---------------------------------------------------------------- bench / demo poses */
/* Three creatures in view at once (the real simulation sends them away): the shark, the dolphin and
   the mother whale at fixed places, swimming in place (only htail and v move). */
static void pose_init(Sim *s)
{
    int i;
    UBYTE *p = (UBYTE *)s;
    for (i = 0; i < (int)sizeof(Sim); i++) p[i] = 0;
    s->f[F_SHARK0].kind = K_SHARK;
    s->f[F_SHARK0].x = 15000L * 256; s->f[F_SHARK0].y = -1500L * 256; s->f[F_SHARK0].z = 900L * 256;
    s->f[F_SHARK0].psi = 70L * 186413L; s->f[F_SHARK0].v = 2L << 24;
    s->f[F_DOLPHIN].kind = K_DOLPHIN;
    s->f[F_DOLPHIN].x = 20000L * 256; s->f[F_DOLPHIN].y = 2400L * 256; s->f[F_DOLPHIN].z = -900L * 256;
    s->f[F_DOLPHIN].psi = -80L * 186413L; s->f[F_DOLPHIN].phi = -20L * 186413L; s->f[F_DOLPHIN].v = 6L << 24;
    s->f[F_MOM].kind = K_WHALE;
    s->f[F_MOM].x = 60000L * 256; s->f[F_MOM].y = -6000L * 256; s->f[F_MOM].z = 3000L * 256;
    s->f[F_MOM].psi = 90L * 186413L; s->f[F_MOM].phi = -20L * 186413L; s->f[F_MOM].v = 3L << 24;
}

static void pose_step(Sim *s, int frame)
{
    s->f[F_SHARK0].htail = ((long)(frame * 12) % 360) << 16;
    s->f[F_DOLPHIN].htail = ((long)(frame * 20) % 360) << 16;
    s->f[F_MOM].htail = ((long)(frame * 8) % 360) << 16;
    s->f[F_SHARK0].vtail = ((frame & 31) < 16 ? 20000L : -20000L);
}

/* the scene: creatures simulated (sim_init_scene) and drawn (cfg.shown) */
static void scene_sim(Sim *s, int n, ULONG sd)
{
    if (n >= 7) sim_init_scene(s, sd, 4, 1);
    else sim_init_scene(s, sd, n >= 5 ? 3 : 1, 0);
}

static void scene_show(RenderCfg *c, int n)
{
    int i;
    for (i = 0; i < NFISH; i++)
        c->shown[i] = (UBYTE)(n >= 7 || (n >= 5 ? i != F_SHARK0 + 3 && i != F_BABY : i == F_SHARK0 || i == F_DOLPHIN || i == F_MOM));
}

static void init_scene(void)
{
    if (demo) { pose_init(&sim); pose_step(&sim, 0); }
    else scene_sim(&sim, scene_n, (ULONG)seed);
    deform_init();
}

/* ---------------------------------------------------------------- display */
static struct Window *win;
static struct BitMap wbm;                       /* window mode: the off-screen bitmap */
static struct RastPort wrp;
static UBYTE *wplanes[4];
static int wdepth, wbw, wbh, offx, offy;
static UWORD *chipmem;                          /* 16 bytes: blank pointer */
static int fill_blit;

static int nearest_pens(struct ViewPort *vp, int ncol, UWORD want, UBYTE *pa, UBYTE *pb)
{
    int i, j, best = 1 << 30;
    int wr = (want >> 8) & 15, wg = (want >> 4) & 15, wb = want & 15;
    for (i = 0; i < ncol; i++) {
        UWORD ci = GetRGB4(vp->ColorMap, i);
        for (j = i; j < ncol; j++) {
            UWORD cj = GetRGB4(vp->ColorMap, j);
            int r = (((ci >> 8) & 15) + ((cj >> 8) & 15)) - 2 * wr;
            int g = (((ci >> 4) & 15) + ((cj >> 4) & 15)) - 2 * wg;
            int b = ((ci & 15) + (cj & 15)) - 2 * wb;
            int e = r * r + g * g + b * b + (i != j);     /* prefer solid pens on a tie */
            if (e < best) { best = e; *pa = (UBYTE)i; *pb = (UBYTE)j; }
        }
    }
    return best;
}

static void close_display(void)
{
    int i;
    k_fill_close();
    if (win) { CloseWindow(win); win = NULL; }
    if (fullscreen || scr) disp_close();
    for (i = 0; i < 4; i++)
        if (wplanes[i]) { FreeRaster(wplanes[i], wbw, wbh); wplanes[i] = NULL; }
}

static int open_display(void)
{
    static struct NewWindow nw;
    int i;
    wbw = wbh = 0;
    render_default_cfg(&cfg, 0);
    if (!demo) scene_show(&cfg, scene_n);
    if (lodarg >= 0) cfg.lod = (short)lodarg;
    render_palette(pal);
    if (!fullscreen) {
        static struct Screen info;
        UWORD modes;
        UBYTE pa = 0, pb = 0;
        if (!GetScreenData((APTR)&info, sizeof(info), WBENCHSCREEN, NULL))
            return 0;
        modes = info.ViewPort.Modes;
        cfg.xshift = ((modes & HIRES) && !(modes & LACE)) ? 1 : 0;
        wbh = 160; wbw = 256 << cfg.xshift;
        cfg.focal = 220; cfg.cx = (short)(wbw / 2); cfg.cy = (short)(wbh / 2);
        wdepth = info.BitMap.Depth;
        if (wdepth < 1) wdepth = 2;
        if (wdepth > 4) wdepth = 4;
        nw.LeftEdge = 20; nw.TopEdge = 14;
        nw.Width = wbw + 40; nw.Height = wbh + 30;
        nw.DetailPen = (UBYTE)-1; nw.BlockPen = (UBYTE)-1;
        nw.IDCMPFlags = CLOSEWINDOW | RAWKEY | MOUSEBUTTONS;
        nw.Flags = WINDOWDRAG | WINDOWDEPTH | WINDOWCLOSE | ACTIVATE | SMART_REFRESH | NOCAREREFRESH;
        nw.Title = (UBYTE *)"Atlantissaver";
        nw.Type = WBENCHSCREEN;
        if (!(win = OpenWindow(&nw))) return 0;
        offx = win->BorderLeft; offy = win->BorderTop;
        SizeWindow(win, (offx + wbw + win->BorderRight) - win->Width,
                        (offy + wbh + win->BorderBottom) - win->Height);
        InitBitMap(&wbm, wdepth, wbw, wbh);
        for (i = 0; i < 8; i++) wbm.Planes[i] = NULL;
        for (i = 0; i < wdepth; i++) {
            if (!(wplanes[i] = AllocRaster(wbw, wbh))) return 0;
            wbm.Planes[i] = wplanes[i];
        }
        InitRastPort(&wrp);
        wrp.BitMap = &wbm;
        for (i = 0; i < 16; i++) {
            nearest_pens(&win->WScreen->ViewPort, 1 << wdepth, pal[i], &pa, &pb);
            if (i == 0) pb = pa;                              /* the water is a solid pen */
            k_fill_pen(i, pa, pb);
            cfg.penmap[i] = (UBYTE)i;
            if (i == 0) SetAPen(&wrp, pa);
        }
        k_fill_open(wplanes, wbm.BytesPerRow, wbw, wbh, wdepth, 0);
        k_xform_prepare(cfg.focal);
    } else {
        struct Screen *s;
        int wh;
        cfg.focal = 275; cfg.cx = 160; cfg.cy = 100; cfg.xshift = 0;
        render_water_style = water_arg >= 0 ? water_arg : (GfxBase->LibNode.lib_Version >= 39 || scroll_v33) ? 2 : 3;
        if (!disp_open(pal, water)) return 0;          /* water: copper changes allowed */
        s = scr;
        wh = SH - (s->BarHeight + 1);
        (void)wh;
        nw.LeftEdge = 0; nw.TopEdge = 0; nw.Width = SW; nw.Height = SH;
        nw.DetailPen = 0; nw.BlockPen = 1;
        nw.IDCMPFlags = RAWKEY | MOUSEBUTTONS;
        nw.Flags = BACKDROP | BORDERLESS | ACTIVATE | SMART_REFRESH | NOCAREREFRESH;
        nw.Title = NULL; nw.Type = CUSTOMSCREEN; nw.Screen = scr;
        if (!(win = OpenWindow(&nw))) return 0;
        SetPointer(win, chipmem + 2, 1, 16, 0, 0);            /* blank pointer */
        for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
        fill_blit = k_fill_open((UBYTE **)sbm[back].Planes, SW / 8, SW, SH, 4, !noblit);
        k_xform_prepare(cfg.focal);
    }
    return 1;
}

/* swap, then aim the filler at the new hidden buffer */
static void present(SwapLog *lg)
{
    if (fullscreen) {
        disp_swap(lg);
        k_fill_target((UBYTE **)sbm[back].Planes);
    } else {
        WaitTOF();
        BltBitMapRastPort(&wbm, 0, 0, win->RPort, offx, offy, wbw, wbh, 0xC0);
    }
}

static void draw_frame(RenderStats *st, SwapLog *lg)
{
    if (fullscreen) k_clear(sbuf[back], 4 * PLSZ);
    else { SetRast(&wrp, wrp.FgPen); }
    k_fill_begin();
    render_frame(&sim, &cfg, st);
    k_fill_end();
    present(lg);
}

static void set_title(int fps10)
{
    static char buf[48];
    char *d = buf;
    const char *p = "Atlantissaver ";
    long v = fps10 / 10;
    char t[8];
    int n = 0;
    while (*p) *d++ = *p++;
    if (!v) t[n++] = '0';
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) *d++ = t[--n];
    *d++ = '.'; *d++ = (char)('0' + fps10 % 10);
    for (p = " fps  F=full screen"; *p; ) *d++ = *p++;
    *d = 0;
    if (win && !fullscreen) SetWindowTitles(win, (UBYTE *)buf, (UBYTE *)-1);
}

static int run(void)
{
    int running = 1, frames = 0, fr = 0;
    ULONG last = now_ticks(), mark = last;
    RenderStats st;
    while (running) {
        struct IntuiMessage *msg;
        ULONG now;
        int dt, k;
        while ((msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
            ULONG cls = msg->Class; UWORD code = msg->Code;
            ReplyMsg((struct Message *)msg);
            if (cls == CLOSEWINDOW) running = 0;
            else if (cls == MOUSEBUTTONS && fullscreen && (code & IECODE_UP_PREFIX)) running = 0;
            else if (cls == RAWKEY && !(code & IECODE_UP_PREFIX)) {
                if (code == 0x45 || code == 0x10) running = 0;            /* Esc, Q */
                else if (code == 0x40) paused = !paused;                  /* Space */
                else if (code == 0x23) {                                  /* F */
                    close_display();
                    fullscreen = !fullscreen;
                    if (!open_display()) {
                        close_display();
                        fullscreen = 0;
                        if (!open_display()) return 0;
                    }
                    last = mark = now_ticks(); frames = 0;
                }
            }
        }
        now = now_ticks();
        dt = (int)(now - last);
        if (dt < 0 || dt > 50) dt = 1;
        last = now;
        if (!paused) {
            if (demo) { fr++; pose_step(&sim, fr); }
            else for (k = 0; k < dt && k < CATCHUP; k++) sim_tick(&sim);   /* catch up, at most CATCHUP ticks per frame */
        }
        draw_frame(&st, NULL);
        frames++;
        if (now - mark >= 100) {                                      /* every 2 s */
            set_title((int)(frames * 500L / (long)(now - mark)));
            mark = now; frames = 0;
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- REPORT */
static void rep_out(const char *s) { pr("%s", s); }

static int do_report(void)
{
    UBYTE *mem = (UBYTE *)AllocMem(4 * 8000L, MEMF_PUBLIC | MEMF_CLEAR);
    UBYTE *planes[4];
    int i;
    if (!mem) return 20;
    for (i = 0; i < 4; i++) planes[i] = mem + i * 8000L;
    out_open("report");
    report_run(rep_out, planes);
    out_close();
    FreeMem(mem, 4 * 8000L);
    return 0;
}

/* ---------------------------------------------------------------- FILLDIAG: fill.s against the C filler, quad by quad */
extern UBYTE *diag_b[4];
extern long diag_n, diag_bad;
extern short diag_xy[4][12];

static int do_filldiag(void)
{
    UBYTE *mem = (UBYTE *)AllocMem(8 * 8000L, MEMF_PUBLIC | MEMF_CLEAR);
    UBYTE *planes[4];
    RenderStats st;
    int i, a, b;
    static const long ftick[] = {0, 40, 250};
    if (!mem) return 20;
    for (i = 0; i < 4; i++) { planes[i] = mem + i * 8000L; diag_b[i] = mem + (4 + i) * 8000L; }
    out_open("filldiag");
    deform_init();
    k_fill_open(planes, 40, 320, 200, 4, 0);
    for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
    for (a = 1; a <= 3; a++)
        for (b = 0; b < 3; b++) {
            long q, n;
            sim_init(&sim, (ULONG)a);
            for (q = 0; q < ftick[b]; q++) sim_tick(&sim);
            render_default_cfg(&cfg, 0);
            for (n = 0; n < 8 * 8000L; n++) mem[n] = 0;
            diag_n = diag_bad = 0;
            render_frame(&sim, &cfg, &st);
            pr("seed %ld tick %ld: %ld quads, %ld differ (asm vs C)\n", (long)a, ftick[b], diag_n, diag_bad);
            for (i = 0; i < (diag_bad < 4 ? (int)diag_bad : 4); i++)
                pr("  quad %d pen %d x %d %d %d %d y %d %d %d %d at byte %d plane %d\n", (int)diag_xy[i][8], (int)diag_xy[i][9],
                   (int)diag_xy[i][0], (int)diag_xy[i][1], (int)diag_xy[i][2], (int)diag_xy[i][3],
                   (int)diag_xy[i][4], (int)diag_xy[i][5], (int)diag_xy[i][6], (int)diag_xy[i][7],
                   (int)diag_xy[i][10], (int)diag_xy[i][11] - 1);
        }
    out_close();
    diag_b[0] = NULL;
    k_fill_close();
    FreeMem(mem, 8 * 8000L);
    return 0;
}

/* ---------------------------------------------------------------- BENCH */
static long tdiff(ULONG t0) { return (long)(now_ticks() - t0); }

/* frames per second x 10 from ticks (1/50 s) over n frames */
static long fps10(long ticks, long n) { return ticks ? (n * 500L + ticks / 2) / ticks : 0; }

#define BN 40            /* frames per timing */

static UBYTE *bplanes[4];

static long time_frames(int what, RenderStats *st)
{
    /* what 0 = full frame (clear + render + fill), 1 = without fills, 2 = project only, 3 = clear only */
    int i;
    ULONG t0;
    static Proj pj;
    k_skip_fill = (what == 1);
    t0 = now_ticks();
    for (i = 0; i < BN; i++) {
        pose_step(&sim, i);
        if (what == 2) {
            render_project(&sim.f[F_SHARK0], &cfg, &pj);
            render_project(&sim.f[F_DOLPHIN], &cfg, &pj);
            render_project(&sim.f[F_MOM], &cfg, &pj);
            continue;
        }
        k_clear(bplanes[0], 4 * PLSZ);
        if (what == 3) { WaitBlit(); continue; }
        k_fill_begin();
        render_frame(&sim, &cfg, st);
        k_fill_end();
    }
    WaitBlit();
    k_skip_fill = 0;
    return tdiff(t0);
}

static int do_bench(void)
{
    static const struct { const char *nm; int lod; int blit; } cases[] = {
        {"L2 blitter", 2, 1}, {"L2 CPU fill", 2, 0}, {"L1 blitter", 1, 1}, {"L0 blitter", 0, 1},
        {"L3 blitter", 3, 1}, {"auto blitter", -1, 1}, {"L2 blitter, C kernels (NOKERNEL)", 2, 1},
    };
    RenderStats st;
    int c, i, sub, asm_arg = k_asm;
    long t, tsim;
    ULONG t0;
    UBYTE *mem = (UBYTE *)AllocMem(4 * PLSZ, MEMF_CHIP | MEMF_CLEAR);
    if (!mem) return 20;
    for (i = 0; i < 4; i++) bplanes[i] = mem + i * PLSZ;
    out_open("bench");
    k_xform_prepare(275);
    pr("atlantissaver BENCH, Kickstart %s, %d frames per timing, 3 creatures (shark, dolphin, mother whale) in view, kernels %s\n",
       kk, (long)BN, k_asm ? "68000" : "C (NOKERNEL)");
    pr("sim: ");
    pose_init(&sim);
    sim_init(&sim, 1);
    t0 = now_ticks();
    for (i = 0; i < 500; i++) sim_tick(&sim);
    tsim = tdiff(t0);
    pr("500 ticks of all 7 creatures: %ld ticks = %q us per tick\n", tsim, tsim * 400L);
    pr("R simtick scene=7 us=%ld\n", tsim * 40L);
    for (c = 3; c <= 5; c += 2) {
        scene_sim(&sim, c, 1);
        t0 = now_ticks();
        for (i = 0; i < 500; i++) sim_tick(&sim);
        tsim = tdiff(t0);
        pr("   scene %ld: 500 ticks in %ld ticks = %q us per tick\n", (long)c, tsim, tsim * 400L);
        pr("R simtick scene=%ld us=%ld\n", (long)c, tsim * 40L);
    }
    {   /* what a tick is made of: 400 calls each of the fixed-point helpers (us per call) */
        long acc = 0;
        t0 = now_ticks();
        for (i = 0; i < 400; i++) acc += atan2_a(1000000L + i * 7919L, 3000000L - i * 104729L);
        pr("   atan2_a %q us, ", tdiff(t0) * 500L);
        t0 = now_ticks();
        for (i = 0; i < 400; i++) acc += hyp_l(1000000L + i * 7919L, 3000000L - i * 104729L);
        pr("hyp_l %q us, ", tdiff(t0) * 500L);
        t0 = now_ticks();
        for (i = 0; i < 400; i++) acc += sin30(i * 1000003L) + cos30(i * 999983L);
        pr("sin30+cos30 %q us per call pair (checksum %ld)\n", tdiff(t0) * 500L, acc);
    }
    for (c = 0; c < 7; c++) {
        if (c == 6) k_asm = 0;                                        /* the L2 blitter case again, C kernels */
        render_default_cfg(&cfg, 0);
        cfg.lod = (short)cases[c].lod;
        pose_init(&sim);
        k_fill_pen(0, 0, 0);
        fill_blit = k_fill_open(bplanes, SW / 8, SW, SH, 4, cases[c].blit);
        for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
        if (cases[c].blit && !fill_blit) pr("(blitter filler not available)\n");
        t = time_frames(0, &st);
        pr("%s: %ld frames in %ld ticks = %q fps; %d creatures, %d polygons, %d filled, %ld vertices per frame\n",
           cases[c].nm, (long)BN, t, fps10(t, BN), (long)st.creatures, (long)st.polys, (long)st.drawn, st.verts);
        pr("   ticks per 20 frames: %ld\n", t * 20 / BN);
        pr("R render case=%ld lod=%ld asm=%ld ticks=%ld frames=%ld drawn=%ld\n", (long)c, (long)cases[c].lod, (long)k_asm, t, (long)BN,
           (long)st.drawn);
        if (c == 0) {
            long tp = time_frames(2, &st), tn = time_frames(1, &st), tc = time_frames(3, &st);
            long ms = 1;
            (void)ms;
            pr("   time split per frame (us): transform + deform %ld, clear %ld, cull + shade + sort %ld, fill %ld\n",
               tp * 20000L / BN, tc * 20000L / BN, (tn - tp - tc) * 20000L / BN, (t - tn) * 20000L / BN);
            sub = 0;
            (void)sub;
        }
        k_fill_close();
    }
    k_asm = asm_arg;
    pr("kernel counters: blitter polygons %ld, CPU polygons %ld\n", k_fills_blit, k_fills_cpu);
    for (sub = 0; sub < 9; sub++) {   /* the real loop: seeded simulation in 1/50 s ticks (catch-up capped at CATCHUP) + draw, as run() */
        static const int sc[9] = {3, 3, 3, 5, 5, 7, 7, 3, 3};
        static Sim posesim;
        int fr, simticks = 0, wanted = 0, sn = sc[sub], nfr = (sub < 3 || sub >= 7) ? 250 : 60, posed = sub >= 7;
        long drawn = 0, wmax = 0;
        ULONG last, t1, w0;
        if (sub == 1 || sub == 4 || sub == 6 || sub == 8) k_asm = 0;  /* the same scene with the C kernels */
        else k_asm = asm_arg;
        render_default_cfg(&cfg, 0);
        scene_show(&cfg, sn);
        scene_sim(&sim, sn, sub == 2 ? 2 : 1);
        deform_init();
        fill_blit = k_fill_open(bplanes, SW / 8, SW, SH, 4, 1);
        for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
        last = t0 = now_ticks();
        if (posed) pose_init(&posesim);               /* the worst case: all three in view, the D1 sim ticking behind */
        w0 = t0;
        for (fr = 0; fr < nfr; fr++) {
            ULONG now = now_ticks();
            int dt = (int)(now - last), k;
            if (fr && fr % 50 == 0) { if ((long)(now - w0) > wmax) wmax = (long)(now - w0); w0 = now; }
            if (dt < 0 || dt > 50) dt = 1;
            last = now;
            wanted += dt;
            for (k = 0; k < dt && k < CATCHUP; k++) { sim_tick(&sim); simticks++; }
            k_clear(bplanes[0], 4 * PLSZ);
            k_fill_begin();
            if (posed) { pose_step(&posesim, fr); render_frame(&posesim, &cfg, &st); }
            else render_frame(&sim, &cfg, &st);
            k_fill_end();
            drawn += st.drawn;
        }
        WaitBlit();
        t1 = now_ticks();
        if ((long)(t1 - w0) > wmax) wmax = (long)(t1 - w0);
        pr("real loop, scene %ld%s, seed %ld, kernels %s: %ld frames in %ld ticks = %q fps (slowest 50 frames %q fps); %ld sim ticks run of %ld due (%ld percent of real time); %ld polygons drawn per frame\n",
           (long)sn, posed ? " posed (all three in view)" : "", (long)(sub == 2 ? 2 : 1), k_asm ? "68000" : "C", (long)nfr,
           (long)(t1 - t0), fps10((long)(t1 - t0), nfr), fps10(wmax, 50), (long)simticks,
           (long)wanted, wanted ? (long)simticks * 100 / wanted : 0L, drawn / nfr);
        pr("R realloop scene=%ld posed=%ld asm=%ld ticks=%ld frames=%ld slow50=%ld sim=%ld due=%ld drawn=%ld\n", (long)sn, (long)posed,
           (long)k_asm, (long)(t1 - t0), (long)nfr, wmax, (long)simticks, (long)wanted, drawn / nfr);
        k_fill_close();
    }
    k_asm = asm_arg;
    out_close();
    FreeMem(mem, 4 * PLSZ);
    return 0;
}

/* ---------------------------------------------------------------- FLICKER */
#ifdef ATL_MEASURE
#define NLIVE 5                /* + D1 as M3 ran it, + D1 gradient without ScrollVPort below V39 */
#define NSHOTS 9               /* + the poses with water styles 0 and 2, the 2nd frame after opening, SCROLL */
#else
#define NLIVE 3
#define NSHOTS 5
#endif
static int do_flicker(void)
{
    static SwapLog lg[160];
    int method, i, n = 150, rc = 20;
    RenderStats st;
    out_open("flicker");
    fullscreen = 1; demo = 1;
    for (method = 0; method < 2; method++) {
        ULONG t0, t1;
        int lo = 999, hi = 0, top;
        long sum = 0;
        if (method == 1 && GfxBase->LibNode.lib_Version < 39 && !scroll_v33) {
            pr("ScrollVPort below V39 is off (option SCROLL): skipped on this Kickstart\n");
            continue;
        }
        if (!open_display()) { pr("FAIL: cannot open the screen\n"); close_display(); goto done; }
        swap_scroll = method;
        nstraddle = nskip = 0; nvb = 0; svp_lines = 100;
        init_scene();
        k_fill_target((UBYTE **)sbm[back].Planes);
        top = GfxBase->ActiView->DyOffset + scr->ViewPort.DyOffset;
        t0 = now_ticks();
        for (i = 0; i < n; i++) {
            pose_step(&sim, i);
            draw_frame(&st, &lg[i]);
        }
        t1 = now_ticks();
        for (i = 0; i < n; i++) {
            int dl = lg[i].b1 - lg[i].b0;
            if (dl < 0) dl += 313;
            if (dl < lo) lo = dl;
            if (dl > hi) hi = dl;
            sum += dl;
        }
        pr("%s: %ld frames in %ld ticks = %q fps (blitter filler %s), screen top at raster line %ld\n",
           method ? "double-buffered, ScrollVPort + WaitTOF" : "double-buffered, MakeScreen + RethinkDisplay",
           (long)n, (long)(t1 - t0), fps10((long)(t1 - t0), n), fill_blit ? "on" : "off", (long)top);
        pr("  swap call (start -> done) takes %ld/%ld/%ld raster lines min/avg/max, starts at lines %ld..%ld\n",
           (long)lo, sum / n, (long)hi, (long)lg[0].b0, (long)lg[n - 1].b0);
        pr("  vertical blanks per swap %h; ", nvb * 100 / n);
        if (method) pr("ScrollVPort calls that ran into the next frame: %ld/%ld -> %s\n", (long)nstraddle, (long)n,
                       nstraddle ? "FLICKER risk" : "FLICKER clean");
        else pr("RethinkDisplay spanned a vertical blank (no extra WaitTOF): %ld/%ld -> FLICKER clean (new copper list takes effect at a frame start)\n",
                (long)nskip, (long)n);
        close_display();
    }
    {   /* the saver as it runs: full screen, the scene simulated in real time (catch-up CATCHUP), swap every frame */
        int sn, pass;
        for (pass = 0; pass < NLIVE; pass++) {                        /* scenes 3, 5, 7; then 3 as M3 ran it (ten bands,
                                                                     and MakeScreen + RethinkDisplay below V39); then 3
                                                                     with the gradient and MakeScreen + RethinkDisplay */
            ULONG t0, t1, last;
            long due = 0, ran = 0, drawn = 0;
            int lo = 999, hi = 0;
            sn = pass < 3 ? 3 + 2 * pass : 3;
            water_arg = pass == 3 ? 0 : -1;
            scroll_v33 = pass == 4;
            demo = 0; scene_n = sn;
            if (!open_display()) { pr("FAIL: cannot open the screen\n"); close_display(); break; }
            nstraddle = nskip = 0; nvb = 0; svp_lines = 100;
            init_scene();
            k_fill_target((UBYTE **)sbm[back].Planes);
            t0 = last = now_ticks();
            for (i = 0; i < n; i++) {
                ULONG now = now_ticks();
                int dt = (int)(now - last), k, dl;
                if (dt < 0 || dt > 50) dt = 1;
                last = now;
                due += dt;
                for (k = 0; k < dt && k < CATCHUP; k++) { sim_tick(&sim); ran++; }
                draw_frame(&st, &lg[i]);
                drawn += st.drawn;
                dl = lg[i].b1 - lg[i].b0;
                if (dl < 0) dl += 313;
                if (dl < lo) lo = dl;
                if (dl > hi) hi = dl;
            }
            t1 = now_ticks();
            pr("live scene %ld%s (sim in real time, swap by %s): %ld frames in %ld ticks = %q fps; %ld sim ticks run of %ld due (%ld percent of real time); %ld polygons drawn per frame; swap call %ld..%ld lines; %s %ld/%ld\n",
               (long)sn, pass == 3 ? ", as M3" : pass == 4 ? ", SCROLL (full gradient)" : "", swap_scroll ? "ScrollVPort" : "MakeScreen + RethinkDisplay", (long)n, (long)(t1 - t0), fps10((long)(t1 - t0), n),
               ran, due, due ? ran * 100 / due : 0L, drawn / n, (long)lo, (long)hi,
               swap_scroll ? "ScrollVPort calls into the next frame" : "RethinkDisplay spanned a vertical blank",
               swap_scroll ? (long)nstraddle : (long)nskip, (long)n);
            pr("R live scene=%ld water=%ld scroll=%ld ticks=%ld frames=%ld sim=%ld due=%ld drawn=%ld straddle=%ld\n", (long)sn, (long)render_water_style, (long)swap_scroll,
               (long)(t1 - t0), (long)n, ran, due, drawn / n, (long)nstraddle);
            close_display();
        }
        scene_n = 3; demo = 1;
        water_arg = -1;
        scroll_v33 = 0;
    }
#ifdef ATL_MEASURE   /* measurement build (tests/emu/run.sh, ATL_MEASURE=1 ./build.sh): not in the release binary */
    {   /* what the per-line water costs a MakeScreen + RethinkDisplay swap (the KS1.3 path: MrgCop merges the UCopList
           every time), and the memory it takes: the same screen with the gradient and with a flat pen 0 */
        int w;
        static const short lim[8] = {WATER_MAXCOP, 75, 50, 35, 25, 10, WATER_MAXCOP, 0};   /* copper pairs allowed */
        for (w = 0; w < 8; w++) {
            ULONG c0 = avail_chip(), a0 = avail_all(), t0, t1;
            long chip, any, lines = 0;
            water = lim[w];
            water_arg = w == 6 ? 0 : 2;
            if (!open_display()) { pr("FAIL: cannot open the screen\n"); close_display(); break; }
            chip = (long)(c0 - avail_chip()); any = (long)(a0 - avail_all());
            WaitTOF();
            t0 = now_ticks();
            for (i = 0; i < 100; i++) {                           /* raster lines from the call to its return */
                ULONG v0 = vbcount;
                int b0 = beam(), b1;
                MakeScreen(scr); RethinkDisplay();
                b1 = beam();
                lines += (long)(vbcount - v0) * 313 + b1 - b0;
            }
            t1 = now_ticks();
            pr("water %s, %ld copper pairs allowed: screen open takes %ld bytes (%ld chip); MakeScreen + RethinkDisplay %ld raster lines each (%ld ticks for 100)\n",
               w == 6 ? "M3 bands" : w == 7 ? "flat" : "style 2", (long)lim[w], any, chip, lines / 100, (long)(t1 - t0));
            pr("R rethink style=%ld limit=%ld lines=%ld ticks=%ld calls=100 bytes=%ld chip=%ld\n", (long)render_water_style,
               (long)lim[w], lines / 100, (long)(t1 - t0), any, chip);
            close_display();
        }
        water = WATER_MAXCOP;
        water_arg = -1;
    }
    {   /* open, draw, close three times (as F and quit-restart do), by default and with SCROLL: memory back? */
        int r, f;
        RenderStats st;
        for (r = 0; r < 2; r++) {
            ULONG m0 = avail_all(), c0 = avail_chip();
            int k;
            scroll_v33 = r;
            for (k = 0; k < 3; k++) {
                if (!open_display()) { pr("FAIL: cannot open the screen\n"); close_display(); break; }
                k_fill_target((UBYTE **)sbm[back].Planes);
                for (f = 0; f < 5; f++) { pose_step(&sim, f); draw_frame(&st, NULL); }
                close_display();
            }
            pr("open + 5 frames + close x3 (%s): memory %ld bytes, chip %ld bytes not returned\n",
               r ? "SCROLL" : "default swap", (long)(m0 - avail_all()), (long)(c0 - avail_chip()));
            pr("R memtrip scroll=%ld any=%ld chip=%ld\n", (long)r, (long)(m0 - avail_all()), (long)(c0 - avail_chip()));
        }
        scroll_v33 = 0;
    }
    if (open_display()) {
        /* does ScrollVPort put the new RasInfo bitmap into the running copper list (also below V39, M4)? */
        long lines = 0;
        int ok = 0, k;
        for (k = 0; k < 4; k++) {
            ULONG v0 = vbcount;
            int b0 = beam(), b1;
            scr->ViewPort.RasInfo->BitMap = &sbm[(k + 1) & 1];
            ScrollVPort(&scr->ViewPort);
            b1 = beam();
            lines += (long)(vbcount - v0) * 313 + b1 - b0;
            WaitTOF(); WaitTOF();
            ok += disp_cop_bpl1() == (ULONG)sbm[(k + 1) & 1].Planes[0];
            pr("ScrollVPort probe %ld: copper BPL1PT %lx, buffer 0 %lx, buffer 1 %lx\n", (long)k, disp_cop_bpl1(),
               (ULONG)sbm[0].Planes[0], (ULONG)sbm[1].Planes[0]);
        }
        pr("ScrollVPort: %ld of 4 swaps reached the copper list, %ld raster lines per call\n", (long)ok, lines / 4);
        pr("R scrollprobe ok=%ld lines=%ld\n", (long)ok, lines / 4);
        close_display();
    }
#endif
    rc = 0;
done:
    out_close();
    return rc;
}

/* ---------------------------------------------------------------- SHOTS / DONE (test hooks) */
static int do_shots(void)
{
    RenderStats st;
    int i, m;
    demo = 1;
    for (m = 0; m < NSHOTS; m++) {                                     /* window, full screen poses, simulation, then the */
        fullscreen = (m != 0);                                    /* poses with palette styles 0 (M2) and 2, and with */
        render_palette_style = m == 3 ? 0 : m == 4 ? 2 : 1;       /* water styles 0 (M3 bands) and 1 */
        water_arg = m == 5 ? 0 : m == 6 ? 2 : -1;
        scroll_v33 = m == 8;
        init_scene();
        if (m == 2) { demo = 0; scene_sim(&sim, scene_n, (ULONG)seed); }
        if (!open_display()) { close_display(); continue; }
        if (fullscreen) k_fill_target((UBYTE **)sbm[back].Planes);
        for (i = 0; i < (m == 7 ? 2 : 30); i++) {
            if (demo) pose_step(&sim, i);
            else { int k; for (k = 0; k < 3; k++) sim_tick(&sim); }
            draw_frame(&st, NULL);
        }
        shot(m == 0 ? "window" : m == 1 ? "full-poses" : m == 2 ? "full-sim" : m == 3 ? "full-poses-style0" :
             m == 4 ? "full-poses-style2" : m == 5 ? "full-poses-water0" : m == 6 ? "full-poses-water2" :
             m == 7 ? "full-first" : "full-scroll");
        close_display();
        demo = 1;
    }
    render_palette_style = 1;
    water_arg = -1;
    scroll_v33 = 0;
    return 0;
}

static int do_done(void)
{
    BPTR f;
    char fn[48];
    int k = 0;
    const char *p = "Work:atl-";
    while (*p) fn[k++] = *p++;
    for (p = kk; *p; ) fn[k++] = *p++;
    for (p = "-done.txt"; *p; ) fn[k++] = *p++;
    fn[k] = 0;
    if ((f = Open((CONST_STRPTR)fn, MODE_NEWFILE))) { Write(f, "done\n", 5); Close(f); }
    return 0;
}

static int arg_is(const char *a, const char *w)           /* case-insensitive, whole word */
{
    while (*a && *w) {
        if ((*a & ~0x20) != (*w & ~0x20)) return 0;
        a++; w++;
    }
    return !*a && !*w;
}

static long arg_num(const char *s)
{
    long v = 0;
    while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
    return v;
}

int main(int argc, char **argv)
{
    int rc = 20, i, cmd = 0;
    if (!libs_open()) { libs_close(); return 20; }
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (arg_is(a, "REPORT")) cmd = 1;
        else if (arg_is(a, "BENCH")) cmd = 2;
        else if (arg_is(a, "FLICKER")) cmd = 3;
        else if (arg_is(a, "SHOTS")) cmd = 4;
        else if (arg_is(a, "DONE")) cmd = 5;
        else if (arg_is(a, "FILLDIAG")) cmd = 6;
        else if (arg_is(a, "FULL")) fullscreen = 1;
        else if (arg_is(a, "NOBLIT")) noblit = 1;
        else if (arg_is(a, "NOKERNEL")) k_asm = 0;
        else if (arg_is(a, "SCENE") && i + 1 < argc) scene_n = (int)arg_num(argv[++i]);
        else if (arg_is(a, "DEMO")) demo = 1;
        else if (arg_is(a, "SEED") && i + 1 < argc) seed = (int)arg_num(argv[++i]);
        else if (arg_is(a, "LOD") && i + 1 < argc) lodarg = (int)arg_num(argv[++i]);
        else if (arg_is(a, "SCROLL")) scroll_v33 = 1;
        else if (arg_is(a, "WATER") && i + 1 < argc) water_arg = (int)arg_num(argv[++i]) == 3 ? 3 : 2;
        else {
            static const char usage[] = "Atlantissaver 0.2 (c) 2026 Desert Palms Software. Freeware.\n"
                  "Usage: atlantissaver [FULL] [NOBLIT] [NOKERNEL] [SCENE 3|5|7] [SEED n] [LOD n] [WATER 2|3]\n"
                  "       [SCROLL] | REPORT | BENCH | FLICKER\n"
                  "Keys: F full screen, Space pause, Esc or Q quit\n";
            Write(Output(), (APTR)usage, sizeof usage - 1);
            libs_close();
            return 5;
        }
    }
    chipmem = (UWORD *)AllocMem(16, MEMF_CHIP | MEMF_CLEAR);
    if (!chipmem) { libs_close(); return 20; }
    switch (cmd) {
    case 1: rc = do_report(); break;
    case 2: rc = do_bench(); break;
    case 3: rc = do_flicker(); break;
    case 4: rc = do_shots(); break;
    case 5: rc = do_done(); break;
    case 6: rc = do_filldiag(); break;
    default:
        init_scene();
        if (open_display()) {
            if (fullscreen) k_fill_target((UBYTE **)sbm[back].Planes);
            if (run()) rc = 0;
        }
        close_display();
    }
    FreeMem(chipmem, 16);
    libs_close();
    return rc;
}

/* atlantissaver - swimming sharks, a dolphin and whales (after the xscreensaver "atlantis" hack) for
 * the Amiga: Intuition window, F for a full-screen 320x200x4 double-buffered screen with an OS
 * UCopList water gradient, blitter fill. V33 APIs only, 68000, no FPU (SPEC 3, 5).
 *
 *   atlantissaver [FULL] [NOBLIT] [NOKERNEL] [SCENE 1..7] [SEED n] [LOD n] [WATER 2|3] [SCROLL]    the scene
 *                             SCENE n: n creatures (keys.c keys_scene); 3 (default, D1): one shark (the
 *                             original's -num_sharks 1), the dolphin and the mother whale; 5: three sharks
 *                             too; 7: four sharks and the baby; 1 the shark, 2 the shark and the dolphin.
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
 *   atlantissaver KEYS        scripted hotkeys through input.device, Work:atl-keys-KK.txt (measurement build)
 * Keys (keys.h): 1..7 and + - creatures, L detail, P palette, G water, H / Help / ? help, F window / full
 * screen, Space pause, Esc or Q quit; a mouse click quits in full screen. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/view.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#ifdef ATL_MEASURE
#include <exec/ports.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#endif
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#define IconBase OsIconBase                /* not libnix's name: its auto-open makes start-up fail where icon.library is missing */
#include <proto/icon.h>
#include "common.h"
#include "version.h"
#include "wbargs.h"
#include "render.h"
#include "report.h"
#include "kernels.h"
#include "fixmath.h"
#include "keys.h"

extern struct ExecBase *SysBase;
/* the AmigaOS version string (C:Version). It must be read from code: --gc-sections drops an unused data section even
 * with __attribute__((used)) (OasisSync shipped without it once); tests/check-release.sh looks for it in the binary. */
static const char version[] __attribute__((used)) =
    "$VER: Atlantissaver " ATL_VER " (" ATL_DATE ") " ATL_COPY;
static char first_version_char(void)
{
    const volatile char *p = version;               /* volatile: the compiler may not fold the test away */
    return p[0];
}

struct Library *IconBase;
static KeySet ks;                      /* the hotkey settings (keys.c); main's globals below follow them */
static struct TextFont *ofont;         /* ROM topaz 8 (OpenFont, no diskfont): 8 pixels a character on every
                                          Kickstart; m5-r2 (A1200, KS3.1) drew GfxBase->DefaultFont wider than that */
static struct TextAttr otopaz = {(STRPTR)"topaz.font", 8, 0, 0};
static ULONG help_until, status_until; /* now_ticks() until which the help text / the status line shows */
#define HELP_TICKS 500                 /* 10 s */
#define STATUS_TICKS 150               /* 3 s */
static int help_cli = 1;               /* H also prints the keys in the CLI (the memory round trip turns it off) */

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

/* the scene of n creatures (keys_scene): simulated (sim_init_scene, live) and drawn (cfg.shown) */
static void scene_sim(Sim *s, int n, ULONG sd)
{
    int ns, baby, i;
    UBYTE shown[NFISH], live[NFISH];
    keys_scene(n, &ns, &baby, shown, live);
    sim_init_scene(s, sd, ns, baby);
    for (i = 0; i < NFISH; i++) s->live[i] &= live[i];
}

static void scene_show(RenderCfg *c, int n)
{
    int ns, baby;
    UBYTE live[NFISH];
    keys_scene(n, &ns, &baby, c->shown, live);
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

/* window mode: each of the 16 pens as the nearest Workbench pen or a checker of two (k_fill_pen) */
static void window_pens(void)
{
    int i;
    UBYTE pa = 0, pb = 0;
    for (i = 0; i < 16; i++) {
        nearest_pens(&win->WScreen->ViewPort, 1 << wdepth, pal[i], &pa, &pb);
        if (i == 0) pb = pa;                              /* the water is a solid pen */
        k_fill_pen(i, pa, pb);
        cfg.penmap[i] = (UBYTE)i;
        if (i == 0) SetAPen(&wrp, pa);
    }
}

static void present_end(void);

static void close_display(void)
{
    int i;
    present_end();
    if (ofont) { CloseFont(ofont); ofont = NULL; }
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
        window_pens();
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

/* swap, then aim the filler at the new hidden buffer. M5: in two halves (common.c disp_swap_begin / _end), so the
   loop can run the next frame's simulation ticks while the display waits for the frame to flip */
static SwapLog *swap_lg;
static int swap_open;                  /* a swap has begun and not ended */
int swap_overlap = 1;                  /* 1: run() and FLICKER's live passes tick the sim inside the swap (M5); 0: M4 */

static void present_end(void)
{
    if (swap_open) { disp_swap_end(swap_lg); swap_open = 0; }
}

static void present_begin(SwapLog *lg)
{
    if (fullscreen) {
        disp_swap_begin(lg);
        k_fill_target((UBYTE **)sbm[back].Planes);
        swap_lg = lg; swap_open = 1;
    } else {
        WaitTOF();
        BltBitMapRastPort(&wbm, 0, 0, win->RPort, offx, offy, wbw, wbh, 0xC0);
    }
}

/* full screen: the help text and the status line, drawn into the hidden buffer after the fills (the OS Text()
   uses the blitter, which k_fill_end has given back); costs nothing while neither is up */
static struct RastPort orp;

static int overlay_lines(void)
{
    ULONG now = now_ticks();
    if (help_until && (LONG)(now - help_until) > 0) { help_until = 0; ks.help = 0; }
    if (status_until && (LONG)(now - status_until) > 0) status_until = 0;
    return (help_until ? KEYS_NHELP : 0) + (status_until ? 1 : 0);
}

static void overlay_text(int y, const char *s, int n)
{
    while (n > 0 && TextLength(&orp, (STRPTR)s, n) > SW - 16)   /* no layer, so no clipping: a line past x 319 */
        n--;                                                    /* would wrap into the next raster row */
    Move(&orp, 8, y);
    Text(&orp, (STRPTR)s, n);
}

static void overlay(void)
{
    int i, lh;
    char buf[48];
    if (!fullscreen || !overlay_lines()) return;
    if (!ofont) ofont = OpenFont(&otopaz);
    InitRastPort(&orp);
    orp.BitMap = &sbm[back];
    SetFont(&orp, ofont ? ofont : GfxBase->DefaultFont);
    SetAPen(&orp, PEN_TEXT); SetBPen(&orp, 0); SetDrMd(&orp, JAM2);
    lh = orp.TxHeight + 3;
    if (help_until)
        for (i = 0; i < KEYS_NHELP; i++) {
            const char *s = keys_help[i];
            int n = 0;
            while (s[n]) n++;
            overlay_text(24 + i * lh, s, n);
        }
    if (status_until)
        overlay_text(SH - 10, buf, keys_status(&ks, buf));
}

/* draw the next frame and start showing it; the swap of the frame before ends first (its buffer is this one) */
static void draw_frame_begin(RenderStats *st, SwapLog *lg)
{
    present_end();
    if (fullscreen) k_clear(sbuf[back], 4 * PLSZ);
    else { SetRast(&wrp, wrp.FgPen); }
    render_frame(&sim, &cfg, st);      /* k_fill_begin: render.c, after the first creature's math (the clear runs) */
    k_fill_end();
    overlay();
    present_begin(lg);
}

static void draw_frame(RenderStats *st, SwapLog *lg)   /* the whole frame, swap included (M4's order) */
{
    draw_frame_begin(st, lg);
    present_end();
}

static int fps_now = -1;               /* fps x 10 of the last 2 s, -1 before the first */

/* window title: "Atlantissaver 8.6 fps  H=help"; the status line for 3 s after a setting key; the keys while
   the help is up */
static void set_title(void)
{
    static char buf[96];
    char *d = buf;
    const char *p = "Atlantissaver ";
    if (!win || fullscreen) return;
    overlay_lines();
    while (*p) *d++ = *p++;
    if (fps_now >= 0) {
        long v = fps_now / 10;
        char t[8];
        int n = 0;
        if (!v) t[n++] = '0';
        while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
        while (n) *d++ = t[--n];
        *d++ = '.'; *d++ = (char)('0' + fps_now % 10);
        for (p = " fps  "; *p; ) *d++ = *p++;
    }
    if (help_until) p = keys_title_help;
    else if (status_until) { d += keys_status(&ks, d); p = ""; }
    else p = "H=help";
    while (*p) *d++ = *p++;
    *d = 0;
    SetWindowTitles(win, (UBYTE *)buf, (UBYTE *)-1);
}

static int reopen(void)                /* F and G: the display again with the current settings */
{
    close_display();
    if (!open_display()) {
        close_display();
        fullscreen = 0;
        if (!open_display()) return 0;
    }
    if (fullscreen) k_fill_target((UBYTE **)sbm[back].Planes);
    return 1;
}

#ifdef ATL_MEASURE
static void (*key_hook)(int raw, int act);      /* KEYS test: log what a key did */
static void (*frame_hook)(int frame, RenderStats *st);   /* KEYS test: inject the next key */
#endif

/* one key down (keys.c), then what it asks for; returns 0 to quit, -1 when the display cannot open */
static int apply_key(int raw, int shift)
{
    int a = keys_apply(&ks, raw, shift);
    if (a & KA_QUIT) return 0;
    if (a & KA_SCENE) { scene_n = ks.count; init_scene(); if (!demo) scene_show(&cfg, scene_n); }
    if (a & KA_LOD) cfg.lod = (short)(lodarg = ks.lod);
    if (a & KA_PALETTE) {
        render_palette_style = ks.palette;
        render_palette(pal);
        if (fullscreen) LoadRGB4(&scr->ViewPort, pal, 16);
        else window_pens();
    }
    if (a & KA_PAUSE) paused = ks.paused;
    if (a & KA_WATER) { water_arg = ks.water; scroll_v33 = ks.scroll; }
    if (a & KA_FULL) fullscreen = !fullscreen;
    if (((a & KA_WATER) && fullscreen) || (a & KA_FULL))
        if (!reopen()) return -1;
    if (a & KA_HELP) {
        help_until = ks.help ? now_ticks() + HELP_TICKS : 0;
        if (ks.help && help_cli && ((struct Process *)FindTask(NULL))->pr_CLI) {   /* started from a CLI: the keys there too */
            int i;
            for (i = 0; i < KEYS_NHELP; i++) {
                const char *s = keys_help[i];
                int n = 0;
                while (s[n]) n++;
                Write(Output(), (APTR)s, n);
                Write(Output(), (APTR)"\n", 1);
            }
        }
    }
    if (a & (KA_SCENE | KA_LOD | KA_PALETTE | KA_WATER)) status_until = now_ticks() + STATUS_TICKS;
    if (a & (KA_SCENE | KA_LOD | KA_PALETTE | KA_WATER | KA_HELP)) set_title();
#ifdef ATL_MEASURE
    if (key_hook) key_hook(raw, a);
#endif
    return 1;
}

static int quit_why;                   /* 1 key, 2 mouse click, 3 close gadget (the KEYS test reads it) */

static int run(void)
{
    int running = 1, frames = 0, fr = 0, nfr = 0;
    ULONG last = now_ticks(), mark = last;
    RenderStats st;
    quit_why = 0;
    while (running) {
        struct IntuiMessage *msg;
        ULONG now = now_ticks();
        int dt = (int)(now - last), k;
        if (dt < 0 || dt > 50) dt = 1;
        last = now;
        if (!paused) {                 /* M5: these ticks run while the last frame's swap waits for the display */
            if (demo) { fr++; pose_step(&sim, fr); }
            else for (k = 0; k < dt && k < CATCHUP; k++) sim_tick(&sim);   /* catch up, at most CATCHUP ticks per frame */
        }
        present_end();                 /* the frame shows; nothing below may race the swap task's RethinkDisplay */
#ifdef ATL_MEASURE
        if (frame_hook) frame_hook(nfr, &st);
#endif
        while (running && (msg = (struct IntuiMessage *)GetMsg(win->UserPort))) {
            ULONG cls = msg->Class; UWORD code = msg->Code, qual = msg->Qualifier;
            struct Window *w0 = win;
            ReplyMsg((struct Message *)msg);
            if (cls == CLOSEWINDOW) { running = 0; quit_why = 3; }
            else if (cls == MOUSEBUTTONS && fullscreen && (code & IECODE_UP_PREFIX)) { running = 0; quit_why = 2; }
            else if (cls == RAWKEY && !(code & IECODE_UP_PREFIX)) {
                int r = apply_key(code, (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) != 0);
                if (r < 0) return 0;
                if (!r) { running = 0; quit_why = 1; }
                else if (win != w0) { last = mark = now_ticks(); frames = 0; }   /* F or G opened a new display */
            }
        }
        if (!running) break;
        if (swap_overlap) draw_frame_begin(&st, NULL);              /* the swap ends after the next ticks */
        else draw_frame(&st, NULL);
        frames++; nfr++;
        if (now - mark >= 100) {                                      /* every 2 s */
            fps_now = (int)(frames * 500L / (long)(now - mark));
            set_title();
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
        {"L2 blitter, 68020 with Rubik's rule (k_blit020 0: the CPU filler)", 2, 1},
    };
    int ncases = (SysBase->AttnFlags & AFF_68020) ? 8 : 7;     /* the last one only where the blitter is off by default */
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
    for (c = 0; c < ncases; c++) {
        if (c == 6) k_asm = 0;                                        /* the L2 blitter case again, C kernels */
        if (c == 7) { k_asm = asm_arg; k_blit020 = 0; }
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
    k_asm = asm_arg; k_blit020 = 1;
    pr("kernel counters: blitter polygons %ld, CPU polygons %ld\n", k_fills_blit, k_fills_cpu);
    for (sub = 0; sub < ((SysBase->AttnFlags & AFF_68020) ? 10 : 9); sub++) {   /* the real loop: seeded simulation in 1/50 s ticks
                                                   (catch-up capped at CATCHUP) + draw, as run(); 9: D1 with the CPU filler on a 68020 */
        static const int sc[10] = {3, 3, 3, 5, 5, 7, 7, 3, 3, 3};
        static Sim posesim;
        int fr, simticks = 0, wanted = 0, sn = sc[sub], nfr = (sub < 3 || sub >= 7) ? 250 : 60, posed = sub >= 7;
        long drawn = 0, wmax = 0;
        ULONG last, t1, w0;
        if (sub == 1 || sub == 4 || sub == 6 || sub == 8) k_asm = 0;  /* the same scene with the C kernels */
        else k_asm = asm_arg;
        k_blit020 = sub != 9;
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
        if (sub == 9) pr("   (the loop above: Rubik's 68020 rule, k_blit020 0; filler %s)\n", fill_blit ? "blitter" : "CPU");
        pr("R realloop scene=%ld posed=%ld asm=%ld ticks=%ld frames=%ld slow50=%ld sim=%ld due=%ld drawn=%ld\n", (long)sn, (long)posed,
           (long)k_asm, (long)(t1 - t0), (long)nfr, wmax, (long)simticks, (long)wanted, drawn / nfr);
        k_fill_close();
    }
    k_asm = asm_arg; k_blit020 = 1;
    out_close();
    FreeMem(mem, 4 * PLSZ);
    return 0;
}

/* ---------------------------------------------------------------- FLICKER */
#ifdef ATL_MEASURE
#define NLIVE 6                /* + D1 as M3 ran it, + D1 gradient without ScrollVPort below V39, + D1 with M4's swap order */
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
            swap_overlap = pass != 5;
            swap_async = swap_overlap && SWAP_ASYNC_DEFAULT;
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
                if (swap_overlap) draw_frame_begin(&st, &lg[i]);    /* as run(): the swap ends after the next ticks */
                else draw_frame(&st, &lg[i]);
                drawn += st.drawn;
                dl = lg[i].b1 - lg[i].b0;
                if (dl < 0) dl += 313;
                if (dl < lo) lo = dl;
                if (dl > hi) hi = dl;
            }
            present_end();
            t1 = now_ticks();
            pr("live scene %ld%s (sim in real time, swap by %s): %ld frames in %ld ticks = %q fps; %ld sim ticks run of %ld due (%ld percent of real time); %ld polygons drawn per frame; swap call %ld..%ld lines; %s %ld/%ld\n",
               (long)sn, pass == 3 ? ", as M3" : pass == 4 ? ", SCROLL (full gradient)" : pass == 5 ? ", M4 swap order (sim not inside the swap)" : "", swap_scroll ? "ScrollVPort" : "MakeScreen + RethinkDisplay", (long)n, (long)(t1 - t0), fps10((long)(t1 - t0), n),
               ran, due, due ? ran * 100 / due : 0L, drawn / n, (long)lo, (long)hi,
               swap_scroll ? "ScrollVPort calls into the next frame" : "RethinkDisplay spanned a vertical blank",
               swap_scroll ? (long)nstraddle : (long)nskip, (long)n);
            pr("R live scene=%ld water=%ld scroll=%ld overlap=%ld ticks=%ld frames=%ld sim=%ld due=%ld drawn=%ld straddle=%ld\n", (long)sn, (long)render_water_style, (long)swap_scroll, (long)swap_overlap,
               (long)(t1 - t0), (long)n, ran, due, drawn / n, (long)nstraddle);
            close_display();
        }
        scene_n = 3; demo = 1;
        water_arg = -1;
        scroll_v33 = 0;
        swap_overlap = 1; swap_async = SWAP_ASYNC_DEFAULT;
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
        static const UBYTE kseq[] = {0x01, 0x02, 0x04, 0x05, 0x06, 0x07, 0x0C, 0x0B, 0x03, RK_L, RK_L, RK_L, RK_L, RK_L,
                                     RK_P, RK_P, RK_P, RK_G, RK_G, RK_H, RK_H};   /* M5: every hotkey but F and quit */
        for (r = 0; r < 3; r++) {                 /* default swap, SCROLL, default swap with the hotkeys between frames */
            ULONG m0 = avail_all(), c0 = avail_chip(), mw = m0;
            int k, j;
            scroll_v33 = r == 1;
            keys_default(&ks, GfxBase->LibNode.lib_Version >= 39);
            for (k = r == 2 ? -1 : 0; k < 3; k++) {   /* hotkeys: one warm-up cycle first. m5-r2 (A1200, KS3.1) lost
                                                        6944 bytes over the 3 cycles without it, not a multiple of 3,
                                                        so probably one-time system allocations: the first Text() of the
                                                        program (V36+ ExtendFont) or the CLI console (unverified) */
                if (k == 0 && r == 2) { m0 = avail_all(); c0 = avail_chip(); mw -= m0; }   /* mw: the warm-up's share */
                if (!open_display()) { pr("FAIL: cannot open the screen\n"); close_display(); break; }
                k_fill_target((UBYTE **)sbm[back].Planes);
                for (f = 0; f < 5; f++) { pose_step(&sim, f); draw_frame(&st, NULL); }
                if (r == 2)
                    for (j = 0; j < (int)sizeof kseq; j++) {
                        if (apply_key(kseq[j], 0) < 0) { pr("FAIL: cannot reopen the screen\n"); break; }
                        pose_step(&sim, j); draw_frame(&st, NULL);
                    }
                close_display();
            }
            pr("open + 5 frames%s + close x3 (%s): memory %ld bytes, chip %ld bytes not returned\n", r == 2 ? " + every hotkey" : "",
               r == 1 ? "SCROLL" : "default swap", (long)(m0 - avail_all()), (long)(c0 - avail_chip()));
            if (r < 2) pr("R memtrip scroll=%ld any=%ld chip=%ld\n", (long)r, (long)(m0 - avail_all()), (long)(c0 - avail_chip()));
            else pr("R memtrip-keys keys=%ld warmup=%ld any=%ld chip=%ld count=%ld lod=%ld pal=%ld water=%ld\n", (long)sizeof kseq, (long)mw,
                    (long)(m0 - avail_all()), (long)(c0 - avail_chip()), (long)ks.count, (long)ks.lod, (long)ks.palette, (long)ks.water);
        }
        scroll_v33 = 0; scene_n = 3; lodarg = -1; render_palette_style = 1; water_arg = -1; help_until = status_until = 0;
        init_scene();
        {   /* what printing the help into the CLI holds (the console's own buffers, not ours): three prints */
            ULONG m0 = avail_all();
            int j;
            ks.help = 0;
            for (j = 0; j < 3; j++) { apply_key(RK_H, 0); apply_key(RK_H, 0); }
            pr("R helpcli prints=3 any=%ld\n", (long)(m0 - avail_all()));
            help_until = 0;
        }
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

/* ---------------------------------------------------------------- KEYS (measurement build): scripted hotkeys */
#ifdef ATL_MEASURE
/* Real key presses through input.device (IND_WRITEEVENT), so they travel the same path as the keyboard's: input
   handler chain -> Intuition -> our window's RAWKEY -> apply_key. Each step logs what the key changed ("R key")
   and, KSTEP frames later, what the screen then showed ("R frame"); tests/emu/check_keys.py checks the log. */
#define KSTEP 6
#define S_SHOT 1
#define S_CLICK 2
typedef struct { UBYTE code, qual, flags; const char *shot; } KeyStep;
static const KeyStep kwin[] = {          /* window mode, then F to full screen */
    {RK_H, 0, 0, 0}, {RK_H, 0, 0, 0}, {0x01, 0, 0, 0}, {0x02, 0, 0, 0}, {0x07, 0, 0, 0}, {0x04, 0, 0, 0}, {0x05, 0, 0, 0},
    {0x06, 0, 0, 0}, {0x0C, 1, 0, 0}, {0x0B, 0, 0, 0}, {0x4A, 0, 0, 0}, {0x5E, 0, 0, 0}, {0x1F, 0, 0, 0},
    {RK_L, 0, 0, 0}, {RK_L, 0, 0, 0}, {RK_L, 0, 0, 0}, {RK_L, 0, 0, 0}, {RK_L, 0, 0, 0},
    {RK_P, 0, S_SHOT, "keys-win-pal2"}, {RK_P, 0, 0, 0}, {RK_P, 0, 0, 0}, {RK_G, 0, 0, 0}, {RK_G, 0, 0, 0},
    {RK_SPACE, 0, 0, 0}, {RK_SPACE, 0, 0, 0}, {0x3A, 1, S_SHOT, "keys-win-help"}, {RK_HELP, 0, 0, 0},
    {0x05, 0, 0, 0}, {RK_F, 0, S_SHOT, "keys-full-5"},
    {0x01, 0, S_SHOT, "keys-full-1"}, {0x07, 0, S_SHOT, "keys-full-7"}, {0x03, 0, 0, 0},
    {RK_L, 0, 0, 0}, {RK_L, 0, S_SHOT, "keys-full-lod1"}, {RK_L, 0, 0, 0}, {RK_L, 0, 0, 0}, {RK_L, 0, 0, 0},
    {RK_P, 0, S_SHOT, "keys-full-pal2"}, {RK_P, 0, S_SHOT, "keys-full-pal0"}, {RK_P, 0, 0, 0},
    {RK_G, 0, S_SHOT, "keys-full-water"}, {RK_G, 0, S_SHOT, "keys-full-water-back"},
    {RK_SPACE, 0, 0, 0}, {RK_SPACE, 0, 0, 0}, {RK_H, 0, S_SHOT, "keys-full-help"}, {RK_H, 0, 0, 0},
    {RK_ESC, 0, 0, 0},
};
static const KeyStep kclick[] = { {0x02, 0, 0, 0}, {IECODE_LBUTTON, 0, S_CLICK, 0} };

static struct MsgPort kport;
static struct IOStdReq kio;
static int kio_ok;
static const KeyStep *kscript;
static int knum, kstep, knext;

static int inj_open(void)
{
    BYTE sig = AllocSignal(-1);
    if (sig < 0) return 0;
    kport.mp_Node.ln_Type = NT_MSGPORT; kport.mp_Flags = PA_SIGNAL; kport.mp_SigBit = (UBYTE)sig;
    kport.mp_SigTask = FindTask(NULL);
    kport.mp_MsgList.lh_Head = (struct Node *)&kport.mp_MsgList.lh_Tail;      /* NewList by hand (no amiga.lib) */
    kport.mp_MsgList.lh_Tail = NULL;
    kport.mp_MsgList.lh_TailPred = (struct Node *)&kport.mp_MsgList.lh_Head;
    kio.io_Message.mn_ReplyPort = &kport;
    kio.io_Message.mn_Length = sizeof kio;
    if (OpenDevice((CONST_STRPTR)"input.device", 0, (struct IORequest *)&kio, 0)) { FreeSignal(sig); return 0; }
    kio_ok = 1;
    return 1;
}

static void inj_close(void)
{
    if (kio_ok) { CloseDevice((struct IORequest *)&kio); FreeSignal(kport.mp_SigBit); kio_ok = 0; }
}

static void inj_xy(int cls, int code, int qual, int dx, int dy)
{
    static struct InputEvent ev;
    UBYTE *p = (UBYTE *)&ev;
    int i;
    for (i = 0; i < (int)sizeof ev; i++) p[i] = 0;
    ev.ie_Class = (UBYTE)cls; ev.ie_Code = (UWORD)code; ev.ie_Qualifier = (UWORD)qual;
    ev.ie_position.ie_xy.ie_x = (WORD)dx; ev.ie_position.ie_xy.ie_y = (WORD)dy;
    kio.io_Command = IND_WRITEEVENT; kio.io_Flags = 0;
    kio.io_Data = (APTR)&ev; kio.io_Length = sizeof ev;
    DoIO((struct IORequest *)&kio);
}

static void inj(int cls, int code, int qual) { inj_xy(cls, code, qual, 0, 0); }

static long text_pixels(int y0, int y1)          /* pen 15 (text only: creatures use 1..14) in the shown buffer */
{
    UBYTE **pl = (UBYTE **)sbm[back ^ 1].Planes;
    long n = 0;
    int i;
    for (i = y0 * 40; i < y1 * 40; i++) {
        UBYTE b = pl[0][i] & pl[1][i] & pl[2][i] & pl[3][i];
        while (b) { n += b & 1; b >>= 1; }
    }
    return n;
}

static long text_left(void)           /* pen 15 in the first byte of every row: text starts at x 8, so any pixel
                                          there is a line that wrapped past x 319 into the next row */
{
    UBYTE **pl = (UBYTE **)sbm[back ^ 1].Planes;
    long n = 0;
    int y;
    for (y = 0; y < SH; y++) {
        UBYTE b = pl[0][y * 40] & pl[1][y * 40] & pl[2][y * 40] & pl[3][y * 40];
        while (b) { n += b & 1; b >>= 1; }
    }
    return n;
}

static void key_log(int raw, int act)
{
    int i, shown = 0, live = 0, cop = 0;
    UWORD hw1 = 0, hw8 = 0;
    for (i = 0; i < NFISH; i++) { shown += cfg.shown[i]; live += sim.live[i] << i; }
    if (fullscreen && scr) {
        if (scr->ViewPort.UCopIns && scr->ViewPort.UCopIns->FirstCopList) cop = scr->ViewPort.UCopIns->FirstCopList->Count;
        hw1 = (UWORD)GetRGB4(scr->ViewPort.ColorMap, 1); hw8 = (UWORD)GetRGB4(scr->ViewPort.ColorMap, 8);
    }
    pr("R key step=%ld code=%ld act=%ld count=%ld shown=%ld nsharks=%ld live=%ld lod=%ld cfglod=%ld pal=%ld water=%ld scroll=%ld swap=%ld help=%ld paused=%ld full=%ld cop=%ld pen1=%lx pen8=%lx hw1=%lx hw8=%lx ticks=%ld\n",
       (long)kstep, (long)raw, (long)act, (long)ks.count, (long)shown, (long)sim.nsharks, (long)live, (long)ks.lod, (long)cfg.lod,
       (long)ks.palette, (long)ks.water, (long)ks.scroll, (long)swap_scroll, (long)ks.help, (long)paused, (long)fullscreen, (long)cop,
       (ULONG)pal[1], (ULONG)pal[8], (ULONG)hw1, (ULONG)hw8, (long)sim.ticks);
}

static void key_frame(int nfr, RenderStats *st)
{
    if (nfr < knext) return;
    if (kstep > 0) {                              /* what the screen showed KSTEP frames after the last key */
        const KeyStep *p = &kscript[kstep - 1];
        pr("R frame step=%ld creatures=%ld polys=%ld drawn=%ld verts=%ld helptext=%ld statustext=%ld textleft=%ld full=%ld ticks=%ld title=%s\n",
           (long)(kstep - 1), (long)st->creatures, (long)st->polys, (long)st->drawn, st->verts,
           fullscreen ? text_pixels(14, 112) : 0L, fullscreen ? text_pixels(178, 200) : 0L, fullscreen ? text_left() : 0L,
           (long)fullscreen, (long)sim.ticks,
           (!fullscreen && win && win->Title) ? (const char *)win->Title : "-");
        if (p->shot) shot(p->shot);
    }
    knext = nfr + KSTEP;
    if (kstep >= knum) { inj(IECLASS_RAWKEY, RK_ESC, 0); inj(IECLASS_RAWKEY, RK_ESC | IECODE_UP_PREFIX, 0); return; }   /* the end */
    {
        const KeyStep *p = &kscript[kstep++];
        int cls = (p->flags & S_CLICK) ? IECLASS_RAWMOUSE : IECLASS_RAWKEY;
        pr("R inject step=%ld code=%ld qual=%ld class=%ld frame=%ld\n", (long)(kstep - 1), (long)p->code, (long)p->qual, (long)cls, (long)nfr);
        if (cls == IECLASS_RAWMOUSE) {            /* the pointer to the top left first: a 200-line screen leaves the
                                                     screen behind it visible (and clickable) below line 200 on PAL */
            inj_xy(cls, IECODE_NOBUTTON, IEQUALIFIER_RELATIVEMOUSE, -1000, -1000);
            inj_xy(cls, IECODE_NOBUTTON, IEQUALIFIER_RELATIVEMOUSE, 40, 40);
            inj(cls, p->code, IEQUALIFIER_RELATIVEMOUSE);
            inj(cls, p->code | IECODE_UP_PREFIX, IEQUALIFIER_RELATIVEMOUSE);
        } else {
            inj(cls, p->code, p->qual ? IEQUALIFIER_LSHIFT : 0);
            inj(cls, p->code | IECODE_UP_PREFIX, p->qual ? IEQUALIFIER_LSHIFT : 0);
        }
    }
}

static int do_keys(void)
{
    int r;
    out_open("keys");
    if (!inj_open()) { pr("FAIL: input.device\n"); out_close(); return 20; }
    for (r = 0; r < 2; r++) {
        ULONG m0, c0;
        int ok;
        keys_default(&ks, GfxBase->LibNode.lib_Version >= 39);
        scene_n = 3; lodarg = -1; render_palette_style = 1; water_arg = -1; scroll_v33 = 0; paused = 0; demo = 0;
        fullscreen = r;                           /* run 0 starts in a window, run 1 in full screen (the click) */
        help_until = status_until = 0;
        kscript = r ? kclick : kwin; knum = r ? 2 : (int)(sizeof kwin / sizeof kwin[0]); kstep = 0; knext = 4;
        key_hook = key_log; frame_hook = key_frame;
        m0 = avail_all(); c0 = avail_chip();
        init_scene();
        ok = open_display();
        if (ok && fullscreen) k_fill_target((UBYTE **)sbm[back].Planes);
        if (ok) ok = run();
        close_display();
        key_hook = 0; frame_hook = 0;
        pr("R keysrun run=%ld ok=%ld quit=%ld steps=%ld of=%ld any=%ld chip=%ld\n", (long)r, (long)ok, (long)quit_why, (long)kstep,
           (long)knum, (long)(m0 - avail_all()), (long)(c0 - avail_chip()));
    }
    inj_close();
    fullscreen = 0; scene_n = 3; lodarg = -1; render_palette_style = 1; water_arg = -1; scroll_v33 = 0;
    out_close();
    return 0;
}
#endif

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

/* Started from Workbench (argc 0, argv is the WBStartup message): the tool types of the icon, as the same
 * tokens a command line gives (wbargs.c). Needs icon.library, which every Kickstart has. */
static int wb_tokens(char **wbmsg, const char **tok, int max, char *buf, int bufsize)
{
    struct WBStartup *sm = (struct WBStartup *)wbmsg;
    struct DiskObject *dobj;
    BPTR old;
    int n = 0;
    if (!sm || sm->sm_NumArgs < 1) return 0;
    IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 33);
    if (!IconBase) return 0;
    old = CurrentDir(sm->sm_ArgList[0].wa_Lock);
    dobj = GetDiskObject((UBYTE *)sm->sm_ArgList[0].wa_Name);
    CurrentDir(old);
    if (dobj) {
        n = wb_tool_tokens((char *const *)dobj->do_ToolTypes, buf, bufsize, tok, max);   /* copies into buf */
        FreeDiskObject(dobj);
    }
    CloseLibrary(IconBase);
    IconBase = NULL;
    return n;
}

int main(int argc, char **argv)
{
    int rc = 20, i, cmd = 0;
    const char *wbv[24];
    char wbbuf[160];
    if (!first_version_char()) return 20;
    if (!libs_open()) { libs_close(); return 20; }
    if (argc == 0) {                                       /* Workbench: the icon's tool types stand in for the command line */
        wbv[0] = "Atlantissaver";
        argc = 1 + wb_tokens(argv, wbv + 1, 23, wbbuf, (int)sizeof wbbuf);
        argv = (char **)wbv;
    }
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (arg_is(a, "REPORT")) cmd = 1;
        else if (arg_is(a, "BENCH")) cmd = 2;
        else if (arg_is(a, "FLICKER")) cmd = 3;
        else if (arg_is(a, "SHOTS")) cmd = 4;
        else if (arg_is(a, "DONE")) cmd = 5;
        else if (arg_is(a, "FILLDIAG")) cmd = 6;
        else if (arg_is(a, "KEYS")) cmd = 7;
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
            static const char usage[] = "Atlantissaver " ATL_VER " " ATL_COPY "\n"
                  "Usage: atlantissaver [FULL] [NOBLIT] [NOKERNEL] [SCENE 1..7] [SEED n] [LOD n] [WATER 2|3]\n"
                  "       [SCROLL] | REPORT | BENCH | FLICKER\n"
                  "Keys: 1-7 + - creatures, L detail, P palette, G water, H help, F full screen,\n"
                  "      Space pause, Esc or Q quit\n";
            Write(Output(), (APTR)usage, sizeof usage - 1);
            libs_close();
            return 5;
        }
    }
    if (scene_n < 1) scene_n = 1;
    if (scene_n > 7) scene_n = 7;
    keys_default(&ks, GfxBase->LibNode.lib_Version >= 39);       /* the hotkeys start from the options */
    ks.count = (short)scene_n;
    if (lodarg > 3) lodarg = 3;
    ks.lod = (short)lodarg;
    ks.scroll = (short)scroll_v33;
    if (water_arg >= 0) ks.water = (short)water_arg;
    else if (scroll_v33) ks.water = 2;
    chipmem = (UWORD *)AllocMem(16, MEMF_CHIP | MEMF_CLEAR);
    if (!chipmem) { libs_close(); return 20; }
    switch (cmd) {
    case 1: rc = do_report(); break;
    case 2: rc = do_bench(); break;
    case 3: rc = do_flicker(); break;
    case 4: rc = do_shots(); break;
    case 5: rc = do_done(); break;
    case 6: rc = do_filldiag(); break;
#ifdef ATL_MEASURE
    case 7: rc = do_keys(); break;
#endif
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

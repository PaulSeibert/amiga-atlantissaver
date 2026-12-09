/* Host test of the runtime hotkeys (src/keys.c, SPEC 3): every key does what the help text says, and what
 * it sets changes the picture the way the renderer is asked to (creatures drawn, vertices per LOD, pens,
 * water copper changes). tests/run_keys_test.sh; KEYS_STUB=1 builds tests/keys_stub.c instead of src/keys.c
 * (no hotkeys, the code before M5) and must fail. */
#include <stdio.h>
#include <string.h>
#include "keys.h"
#include "render.h"

static int bad, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { bad++; if (bad < 40) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static UBYTE buf[4][40 * 200];

static void pose_init(Sim *s)                       /* = main.c pose_init: three creatures in view */
{
    memset(s, 0, sizeof *s);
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

static void keys_basic(void)
{
    KeySet k;
    int i, a;
    static const int pad[7] = {0x1D, 0x1E, 0x1F, 0x2D, 0x2E, 0x2F, 0x3D};
    static const int plus[3] = {0x0C, 0x1B, 0x5E}, minus[3] = {0x0B, 0x3A, 0x4A};
    char s[64];

    keys_default(&k, 0);
    CHECK(k.count == 3 && k.lod == -1 && k.palette == 1 && k.water == 3 && !k.scroll && !k.help && !k.paused,
          "KS1.3 defaults: count %d lod %d palette %d water %d scroll %d", k.count, k.lod, k.palette, k.water, k.scroll);
    keys_default(&k, 1);
    CHECK(k.water == 2, "V39 default water %d (want 2)", k.water);

    for (i = 1; i <= 7; i++) {                       /* main row digits */
        keys_default(&k, 0);
        a = keys_apply(&k, i, 0);
        CHECK(k.count == i && a == (i == 3 ? 0 : KA_SCENE), "digit %d: count %d action %d", i, k.count, a);
        a = keys_apply(&k, pad[i - 1], 0);          /* the keypad digit of the same number: no change */
        CHECK(a == 0 && k.count == i, "keypad %d again: action %d", i, a);
    }
    for (i = 1; i <= 7; i++) {                       /* keypad digits */
        keys_default(&k, 0);
        keys_apply(&k, pad[i - 1], 0);
        CHECK(k.count == i, "keypad %d: count %d", i, k.count);
    }
    for (i = 0; i < 3; i++) {                        /* + and - step and stop at 1 and 7 */
        int n;
        keys_default(&k, 0);
        for (n = 4; n <= 7; n++) {
            a = keys_apply(&k, plus[i], 0);
            CHECK(k.count == n && a == KA_SCENE, "plus %x: count %d want %d", plus[i], k.count, n);
        }
        a = keys_apply(&k, plus[i], 0);
        CHECK(k.count == 7 && a == 0, "plus %x at 7: count %d action %d", plus[i], k.count, a);
        for (n = 6; n >= 1; n--) {
            a = keys_apply(&k, minus[i], 0);
            CHECK(k.count == n && a == KA_SCENE, "minus %x: count %d want %d", minus[i], k.count, n);
        }
        a = keys_apply(&k, minus[i], 0);
        CHECK(k.count == 1 && a == 0, "minus %x at 1: count %d", minus[i], k.count);
    }
    keys_default(&k, 0);                             /* shift + "/" (US ?) and shift + "-" (German ?) are help */
    a = keys_apply(&k, 0x3A, 1);
    CHECK(a == KA_HELP && k.help == 1 && k.count == 3, "shift 3A: action %d help %d count %d", a, k.help, k.count);
    a = keys_apply(&k, 0x0B, 1);
    CHECK(a == KA_HELP && k.help == 0 && k.count == 3, "shift 0B: action %d help %d", a, k.help);
    a = keys_apply(&k, 0x02, 1);                     /* shift + 2 is not a digit (US @, German ") */
    CHECK(a == 0 && k.count == 3, "shift 2: action %d count %d", a, k.count);

    keys_default(&k, 0);                             /* L: auto, 0, 1, 2, 3, auto */
    {
        static const int want[6] = {0, 1, 2, 3, -1, 0};
        for (i = 0; i < 6; i++) {
            a = keys_apply(&k, RK_L, 0);
            CHECK(a == KA_LOD && k.lod == want[i], "L press %d: lod %d want %d", i + 1, k.lod, want[i]);
        }
    }
    keys_default(&k, 0);                             /* P: 1, 2, 0, 1 */
    {
        static const int want[3] = {2, 0, 1};
        for (i = 0; i < 3; i++) {
            a = keys_apply(&k, RK_P, 0);
            CHECK(a == KA_PALETTE && k.palette == want[i], "P press %d: palette %d want %d", i + 1, k.palette, want[i]);
        }
    }
    keys_default(&k, 0);                             /* G below V39: 3 -> 2 with SCROLL -> 3 */
    a = keys_apply(&k, RK_G, 0);
    CHECK(a == KA_WATER && k.water == 2 && k.scroll == 1, "G KS1.3 1: water %d scroll %d", k.water, k.scroll);
    a = keys_apply(&k, RK_G, 0);
    CHECK(a == KA_WATER && k.water == 3 && k.scroll == 0, "G KS1.3 2: water %d scroll %d", k.water, k.scroll);
    keys_default(&k, 1);                             /* G V39+: 2 -> 3 -> 2, never SCROLL (ScrollVPort anyway) */
    a = keys_apply(&k, RK_G, 0);
    CHECK(a == KA_WATER && k.water == 3 && k.scroll == 0, "G V39 1: water %d scroll %d", k.water, k.scroll);
    a = keys_apply(&k, RK_G, 0);
    CHECK(a == KA_WATER && k.water == 2 && k.scroll == 0, "G V39 2: water %d", k.water);

    keys_default(&k, 0);
    CHECK(keys_apply(&k, RK_H, 0) == KA_HELP && k.help == 1, "H on");
    CHECK(keys_apply(&k, RK_HELP, 0) == KA_HELP && k.help == 0, "Help off");
    CHECK(keys_apply(&k, RK_ESC, 0) == KA_QUIT, "Esc quits");
    CHECK(keys_apply(&k, RK_Q, 0) == KA_QUIT, "Q quits");
    CHECK(keys_apply(&k, RK_SPACE, 0) == KA_PAUSE && k.paused == 1, "Space pauses");
    CHECK(keys_apply(&k, RK_SPACE, 0) == KA_PAUSE && k.paused == 0, "Space resumes");
    CHECK(keys_apply(&k, RK_F, 0) == KA_FULL, "F toggles full screen");
    {
        KeySet before = k;
        static const int other[6] = {0x20, 0x00, 0x08, 0x50, 0x81, 0xC5};   /* A, `, 8, F1, key-up 1, key-up Esc */
        for (i = 0; i < 6; i++)
            CHECK(keys_apply(&k, other[i], 0) == 0 && !memcmp(&k, &before, sizeof k), "key %x must do nothing", other[i]);
    }
    keys_default(&k, 0);
    keys_status(&k, s);
    CHECK(!strcmp(s, "3 creatures LOD auto palette 1 water 3"), "status '%s'", s);
    keys_apply(&k, 0x01, 0); keys_apply(&k, RK_L, 0); keys_apply(&k, RK_L, 0); keys_apply(&k, RK_G, 0);
    keys_status(&k, s);
    CHECK(!strcmp(s, "1 creature LOD 1 palette 1 water 2"), "status '%s'", s);
    {   /* the full-screen text has no clipping: a longer line wraps into the next raster row (seen on WinUAE) */
        int c, l, pl, w, n = 0;
        for (c = 1; c <= 7; c++) for (l = -1; l <= 3; l++) for (pl = 0; pl <= 2; pl++) for (w = 2; w <= 3; w++) {
            KeySet t;
            keys_default(&t, 0);
            t.count = (short)c; t.lod = (short)l; t.palette = (short)pl; t.water = (short)w; t.scroll = (short)(w == 2);
            if (keys_status(&t, s) > n) n = (int)strlen(s);
        }
        CHECK(n <= 38, "longest status line %d characters (max 38)", n);
    }
    for (i = 0; i < KEYS_NHELP; i++)
        CHECK(strlen(keys_help[i]) <= 38, "help line %d is %d characters (320 px / 8 = 40, margin 1 each side)", i,
              (int)strlen(keys_help[i]));
}

/* the scenes: n creatures drawn, the sharks exact against the original's -num_sharks scene */
static void keys_scenes(void)
{
    static Sim a, b;
    int n, i, t, ns, baby, shown_n;
    UBYTE shown[NFISH], live[NFISH];
    for (n = 1; n <= 7; n++) {
        keys_scene(n, &ns, &baby, shown, live);
        for (i = shown_n = 0; i < NFISH; i++) shown_n += shown[i];
        CHECK(shown_n == n, "scene %d: %d creatures shown", n, shown_n);
        CHECK(ns == (n <= 3 ? 1 : n == 4 ? 2 : n == 5 ? 3 : 4) && baby == (n == 7), "scene %d: sharks %d baby %d", n, ns, baby);
        if (n == 3 || n == 5 || n == 7) {            /* M3's scenes 3, 5, 7 (main.c scene_show before M5) */
            for (i = 0; i < NFISH; i++) {
                int old = n >= 7 || (n >= 5 ? i != F_SHARK0 + 3 && i != F_BABY : i == F_SHARK0 || i == F_DOLPHIN || i == F_MOM);
                CHECK(shown[i] == old, "scene %d creature %d shown %d, M3 %d", n, i, shown[i], old);
            }
        }
        for (i = 0; i < F_DOLPHIN; i++)
            CHECK(live[i] == (i < ns), "scene %d: shark %d live %d", n, i, live[i]);
        /* the sharks of scene n equal those of the original's -num_sharks scene, tick for tick */
        sim_init_scene(&a, 7, ns, baby);
        for (i = 0; i < NFISH; i++) a.live[i] &= live[i];
        sim_init_scene(&b, 7, ns, n >= 7);
        for (t = 0; t < 300; t++) { sim_tick(&a); sim_tick(&b); }
        for (i = 0; i < ns; i++)
            CHECK(!memcmp(&a.f[i], &b.f[i], sizeof(Fish)), "scene %d: shark %d differs from -num_sharks %d after 300 ticks", n, i, ns);
        if (n >= 3)
            CHECK(!memcmp(&a.f[F_MOM], &b.f[F_MOM], sizeof(Fish)), "scene %d: whale differs", n);
        if (n < 3) {                                 /* the whale is not ticked: it stays at its start */
            sim_init_scene(&b, 7, ns, 0);
            CHECK(a.f[F_MOM].x == b.f[F_MOM].x && a.f[F_MOM].htail == b.f[F_MOM].htail, "scene %d: the whale moved", n);
        }
    }
    keys_scene(1, &ns, &baby, shown, live);
    CHECK(!live[F_DOLPHIN] && !live[F_MOM] && !live[F_BABY], "scene 1 ticks only the shark");
}

/* what the settings change on screen: vertices per LOD, creatures drawn, pens, water copper changes */
static void keys_effects(void)
{
    static Sim s;
    RenderCfg c;
    RenderStats st;
    UBYTE *pl[4];
    KeySet k;
    int i, lod, ns, baby, n;
    long verts[5];
    UBYTE live[NFISH];
    UWORD p0[16], p1[16];
    short wl[WATER_MAXCOP];
    UWORD wc[WATER_MAXCOP];
    for (i = 0; i < 4; i++) pl[i] = buf[i];
    k_fill_open(pl, 40, 320, 200, 4, 0);
    for (i = 0; i < 16; i++) k_fill_pen(i, i, i);
    deform_init();
    pose_init(&s);
    keys_default(&k, 0);
    for (lod = 0; lod < 5; lod++) {                  /* auto, L0, L1, L2, L3: as L steps */
        render_default_cfg(&c, 0);
        c.lod = k.lod;
        memset(buf, 0, sizeof buf);
        render_frame(&s, &c, &st);
        verts[lod] = st.verts;
        keys_apply(&k, RK_L, 0);
    }
    for (lod = 0; lod < 4; lod++) {
        long want = mesh_lods[K_SHARK][lod].nverts + mesh_lods[K_DOLPHIN][lod].nverts + mesh_lods[K_WHALE][lod].nverts;
        CHECK(verts[lod + 1] == want, "L%d: %ld vertices drawn, want %ld", lod, verts[lod + 1], want);
    }
    CHECK(verts[0] == verts[3], "auto LOD picks L2 for the poses: %ld vs %ld", verts[0], verts[3]);
    for (n = 1; n <= 3; n++) {                       /* creatures drawn follow the count (poses: three in view) */
        render_default_cfg(&c, 0);
        keys_scene(n, &ns, &baby, c.shown, live);
        memset(buf, 0, sizeof buf);
        render_frame(&s, &c, &st);
        CHECK(st.creatures == n, "count %d: %d creatures drawn", n, st.creatures);
    }
    keys_default(&k, 0);                             /* P: every style gives other pens */
    render_palette_style = k.palette; render_palette(p0);
    for (i = 0; i < 3; i++) {
        keys_apply(&k, RK_P, 0);
        render_palette_style = k.palette; render_palette(p1);
        CHECK(memcmp(p0, p1, sizeof p0) != 0, "palette %d equals the one before", k.palette);
        memcpy(p0, p1, sizeof p0);
    }
    render_palette_style = 1;
    keys_default(&k, 0);                             /* G: 9 copper changes (style 3), 97 (style 2) */
    render_water_style = k.water;
    CHECK(render_water_copper(wl, wc, WATER_MAXCOP) == 9, "KS1.3 default water: %d changes", render_water_copper(wl, wc, WATER_MAXCOP));
    keys_apply(&k, RK_G, 0);
    render_water_style = k.water;
    CHECK(render_water_copper(wl, wc, WATER_MAXCOP) == 97, "G: %d changes", render_water_copper(wl, wc, WATER_MAXCOP));
    render_water_style = 2;
}

int main(void)
{
    keys_basic();
    keys_scenes();
    keys_effects();
    printf("keys test: %d checks, %d failed\n", checks, bad);
    return bad != 0;
}

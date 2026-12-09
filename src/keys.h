/* keys.h - the runtime hotkeys (SPEC 3): one pure function from a raw key code to the settings, and the
 * creature-count scenes. No Amiga calls: the host test (tests/test_keys.c) runs the same code as the
 * machine; main.c applies the returned actions (restart the scene, reload the pens, reopen the screen).
 *
 *   1..7 (main row or keypad)  that many creatures      + / -   one more / one fewer (1..7)
 *   L  level of detail: auto, L0, L1, L2, L3, auto ...   P  palette style 1, 2, 0, 1 ...
 *   G  water gradient: V39+ style 2 <-> 3; below V39 style 3 <-> style 2 with SCROLL (ScrollVPort)
 *   H, Help or ?  help text on / off    F  window / full screen    Space  pause    Esc, Q  quit */
#ifndef KEYS_H
#define KEYS_H
#include "atl_types.h"

typedef struct {
    short count;        /* creatures 1..7; 3 = D1 (shark, dolphin, mother whale) */
    short lod;          /* -1 automatic, else L0..L3 */
    short palette;      /* render_palette_style 0..2 (1 = default) */
    short water;        /* render_water_style 2 or 3 */
    short scroll;       /* below V39: swap by ScrollVPort (the full gradient, style 2) */
    short v39;          /* graphics V39+: ScrollVPort is the swap anyway */
    short help;         /* 1: the help text is up */
    short paused;
} KeySet;

/* what the caller must do after a key (bits) */
#define KA_QUIT    1
#define KA_SCENE   2    /* creature count changed: restart the scene (sim and shown creatures) */
#define KA_LOD     4
#define KA_PALETTE 8    /* reload the 16 pens */
#define KA_WATER   16   /* rebuild the full-screen water copper list (reopen the screen) */
#define KA_HELP    32
#define KA_PAUSE   64
#define KA_FULL    128  /* window <-> full screen */

/* raw key codes (positional, as Intuition's RAWKEY delivers them) */
#define RK_ESC   0x45
#define RK_Q     0x10
#define RK_SPACE 0x40
#define RK_F     0x23
#define RK_L     0x28
#define RK_P     0x19
#define RK_G     0x24
#define RK_H     0x25
#define RK_HELP  0x5F

void keys_default(KeySet *k, int v39);   /* count 3, LOD auto, palette 1, water 2 (V39+) or 3 */
int keys_apply(KeySet *k, int raw, int shift);   /* key down (raw < 0x80); returns KA_ bits, 0 = not ours */

/* the scene of n creatures (1..7): the original's -num_sharks, whether the baby is ticked, which creatures
   are drawn and which are ticked (a creature that is not drawn and steers nothing may stop: the dolphin
   and the whales use no random numbers after the start, so the sharks stay exact) */
void keys_scene(int n, int *nsharks, int *baby, UBYTE *shown, UBYTE *live);

int keys_status(const KeySet *k, char *buf);     /* "3 creatures LOD auto palette 1 water 3" (<= 38 characters) */
#define KEYS_NHELP 8
extern const char *const keys_help[KEYS_NHELP];  /* the help text, one line each (<= 38 characters) */
extern const char keys_title_help[];             /* the window title's short form */

#endif

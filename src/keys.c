/* keys.c - see keys.h. Pure C (host tests compile it as is). */
#include "keys.h"
#include "atl.h"

void keys_default(KeySet *k, int v39)
{
    k->count = 3;
    k->lod = -1;
    k->palette = 1;
    k->v39 = (short)(v39 != 0);
    k->water = v39 ? 2 : 3;
    k->scroll = 0;
    k->help = 0;
    k->paused = 0;
}

/* raw codes of the digits 1..7: main row 0x01..0x07, keypad 1..7 */
static const UBYTE pad_digit[7] = {0x1D, 0x1E, 0x1F, 0x2D, 0x2E, 0x2F, 0x3D};

static int set_count(KeySet *k, int n)
{
    if (n < 1) n = 1;
    if (n > 7) n = 7;
    if (n == k->count) return 0;
    k->count = (short)n;
    return KA_SCENE;
}

int keys_apply(KeySet *k, int raw, int shift)
{
    int i;
    if (raw >= 0x01 && raw <= 0x07 && !shift) return set_count(k, raw);
    for (i = 0; i < 7; i++)
        if (raw == pad_digit[i]) return set_count(k, i + 1);
    switch (raw) {
    case RK_ESC: case RK_Q:
        return KA_QUIT;
    case RK_SPACE:
        k->paused = (short)!k->paused;
        return KA_PAUSE;
    case RK_F:
        return KA_FULL;
    case 0x0C: case 0x1B: case 0x5E:      /* + : US "=/+" key, the German "+" key (US "]"), keypad + */
        return set_count(k, k->count + 1);
    case 0x0B: case 0x3A:                 /* unshifted: "-" (US "-", German "-" = US "/"); shifted: "?" (US
                                             shift "/", German shift "-" key = US "-") */
        if (shift) { k->help = (short)!k->help; return KA_HELP; }
        return set_count(k, k->count - 1);
    case 0x4A:                            /* keypad - */
        return set_count(k, k->count - 1);
    case RK_L:
        k->lod = (short)(k->lod >= 3 ? -1 : k->lod + 1);
        return KA_LOD;
    case RK_P:
        k->palette = (short)(k->palette >= 2 ? 0 : k->palette + 1);
        return KA_PALETTE;
    case RK_G:
        if (k->v39) k->water = (short)(k->water == 2 ? 3 : 2);
        else if (k->water == 3) { k->water = 2; k->scroll = 1; }   /* the full gradient needs ScrollVPort here */
        else { k->water = 3; k->scroll = 0; }
        return KA_WATER;
    case RK_H: case RK_HELP:
        k->help = (short)!k->help;
        return KA_HELP;
    }
    return 0;
}

void keys_scene(int n, int *nsharks, int *baby, UBYTE *shown, UBYTE *live)
{
    int i;
    if (n < 1) n = 1;
    if (n > 7) n = 7;
    *nsharks = n <= 3 ? 1 : n - 2 > 4 ? 4 : n - 2;
    *baby = n >= 7;
    for (i = 0; i < NFISH; i++) {
        int s = i < F_DOLPHIN ? i < *nsharks : i == F_DOLPHIN ? n >= 2 : i == F_MOM ? n >= 3 : n >= 7;
        shown[i] = (UBYTE)s;
        live[i] = (UBYTE)s;            /* sharks always tick (they share the random numbers) */
    }
}

static char *put(char *d, const char *s)
{
    while (*s) *d++ = *s++;
    return d;
}

int keys_status(const KeySet *k, char *buf)
{
    char *d = buf;
    *d++ = (char)('0' + k->count);          /* at most 38 characters: the full-screen line has no clipping */
    d = put(d, k->count == 1 ? " creature LOD " : " creatures LOD ");
    if (k->lod < 0) d = put(d, "auto");
    else *d++ = (char)('0' + k->lod);
    d = put(d, " palette ");
    *d++ = (char)('0' + k->palette);
    d = put(d, " water ");
    *d++ = (char)('0' + k->water);
    *d = 0;
    return (int)(d - buf);
}

const char *const keys_help[KEYS_NHELP] = {
    "Atlantissaver keys",
    "1-7, + -    number of creatures",
    "L           detail: auto, L0 .. L3",
    "P           palette style",
    "G           water gradient",
    "F           window / full screen",
    "Space pause  H, Help or ?  this text",
    "Esc, Q or a mouse click  quit",
};

const char keys_title_help[] = "1-7 +- creatures  L detail  P palette  G water  F full  Esc quit";

/* keys_stub.c - the negative control of tests/run_keys_test.sh (KEYS_STUB=1): the shell before M5, where only
 * F, Space, Esc and Q did anything and the scene was fixed at start (SCENE 3|5|7). The keys test must fail. */
#include "keys.h"
#include "atl.h"

void keys_default(KeySet *k, int v39)
{
    k->count = 3; k->lod = -1; k->palette = 1; k->v39 = (short)(v39 != 0);
    k->water = v39 ? 2 : 3; k->scroll = 0; k->help = 0; k->paused = 0;
}

int keys_apply(KeySet *k, int raw, int shift)
{
    (void)shift;
    if (raw == RK_ESC || raw == RK_Q) return KA_QUIT;
    if (raw == RK_SPACE) { k->paused = (short)!k->paused; return KA_PAUSE; }
    if (raw == RK_F) return KA_FULL;
    return 0;
}

void keys_scene(int n, int *nsharks, int *baby, UBYTE *shown, UBYTE *live)
{
    int i;
    *nsharks = n >= 7 ? 4 : n >= 5 ? 3 : 1;
    *baby = n >= 7;
    for (i = 0; i < NFISH; i++) {
        shown[i] = (UBYTE)(n >= 7 || (n >= 5 ? i != F_SHARK0 + 3 && i != F_BABY : i == F_SHARK0 || i == F_DOLPHIN || i == F_MOM));
        live[i] = 1;
    }
}

int keys_status(const KeySet *k, char *buf) { (void)k; buf[0] = 0; return 0; }
const char *const keys_help[KEYS_NHELP] = {"", "", "", "", "", "", "", ""};
const char keys_title_help[] = "";

/* ksim.c - a software blitter for the vamos tests (vamos has no custom chips: $DFF000 is RAM).
 * The blitter fillers are built with a call to ksim_hook after every BLTSIZE write (KSIM=1 for
 * k_blittri.s, a sed'ed copy of blitfill.s); BlitCfg.custom points at ksim_regs, so the
 * register writes land there and ksim_go() performs the blit on real memory, with the
 * pointer, BLTADAT/BLTBDAT and error-term side effects the following blits may rely on.
 * Modelled after the Hardware Reference Manual's description and UAE's blitter.c:
 *   line mode: per pixel D = f(A dot, B texture, C word) written to BLTDPT, then the octant step,
 *              then BLTDPT = BLTCPT (so the first dot goes to the initial BLTDPT); SING draws
 *              only the first dot after each y step;
 *   area mode: ascending or descending, masks on A, the fill unit on D (LSB first), modulos.
 * Shifts other than 0 in area mode and line textures other than $FFFF are not modelled (the
 * fillers use neither) and count as errors. Every access outside the registered memory ranges
 * counts as an error too. Spike test code. */
#include <string.h>
#include "ksim.h"

UWORD ksim_regs[256];
long ksim_blits, ksim_errors, ksim_lines, ksim_words;
static struct { ULONG lo, hi; } rg[KSIM_MAXRANGE];
static int nrg;

void ksim_reset_ranges(void) { nrg = 0; }
void ksim_range(const void *p, long len)
{
    if (nrg < KSIM_MAXRANGE) { rg[nrg].lo = (ULONG)p; rg[nrg].hi = (ULONG)p + (ULONG)len; nrg++; }
}

static int okaddr(ULONG a)
{
    int i;
    if (a & 1) return 0;
    for (i = 0; i < nrg; i++) if (a >= rg[i].lo && a + 2 <= rg[i].hi) return 1;
    return 0;
}
static UWORD rd(ULONG a) { if (!okaddr(a)) { ksim_errors++; return 0; } return *(UWORD *)a; }
static void wr(ULONG a, UWORD v) { if (!okaddr(a)) { ksim_errors++; return; } *(UWORD *)a = v; }

#define R(o) (ksim_regs[(o) >> 1])
static ULONG RL(int o) { return ((ULONG)R(o) << 16) | R(o + 2); }
static void WL(int o, ULONG v) { R(o) = (UWORD)(v >> 16); R(o + 2) = (UWORD)v; }

static UWORD fn(UWORD a, UWORD b, UWORD c, int lf)
{
    UWORD d = 0;
    int i;
    for (i = 0; i < 8; i++)
        if (lf & (1 << i))
            d |= (UWORD)((i & 4 ? a : (UWORD)~a) & (i & 2 ? b : (UWORD)~b) & (i & 1 ? c : (UWORD)~c));
    return d;
}

static void line(void)
{
    UWORD con0 = R(0x40), con1 = R(0x42), size = R(0x58);
    int ash = con0 >> 12, lf = con0 & 0xFF, usea = con0 & 0x800;
    int sud = con1 & 0x10, sul = con1 & 0x08, aul = con1 & 0x04, sing = con1 & 0x02;
    int sign = (con1 & 0x40) != 0, onedot = 0, h = size >> 6, i;
    short err = (short)R(0x52), amod = (short)R(0x64), bmod = (short)R(0x62), cmod = (short)R(0x60);
    ULONG cpt = RL(0x48), dpt = RL(0x54);
    UWORD adat = (UWORD)(R(0x74) & R(0x44)), bdat = R(0x72);
    if (!h) h = 1024;
    if ((size & 63) != 2 || bdat != 0xFFFF || (con0 & 0x0B00) != 0x0B00) ksim_errors++;
    ksim_lines++;
    for (i = 0; i < h; i++) {
        UWORD c = rd(cpt), a = (UWORD)(adat >> ash);
        if (sing && onedot) a = 0;
        onedot = 1;
        wr(dpt, fn(a, 0xFFFF, c, lf));
        if (usea) err = (short)(err + (sign ? bmod : amod));
        if (!sign) {                                    /* the "sometimes" step */
            if (sud) { cpt += sul ? -(long)cmod : (long)cmod; onedot = 0; }
            else if (sul) { if (--ash < 0) { ash = 15; cpt -= 2; } }
            else if (++ash == 16) { ash = 0; cpt += 2; }
        }
        if (sud) {                                      /* the "always" step */
            if (aul) { if (--ash < 0) { ash = 15; cpt -= 2; } }
            else if (++ash == 16) { ash = 0; cpt += 2; }
        } else { cpt += aul ? -(long)cmod : (long)cmod; onedot = 0; }
        sign = err < 0;
        dpt = cpt;
    }
    WL(0x48, cpt); WL(0x54, dpt); R(0x52) = (UWORD)err;
}

static void area(void)
{
    UWORD con0 = R(0x40), con1 = R(0x42), size = R(0x58);
    int lf = con0 & 0xFF, usea = con0 & 0x800, useb = con0 & 0x400, usec = con0 & 0x200, used = con0 & 0x100;
    int desc = con1 & 2, ife = con1 & 8, efe = con1 & 0x10, fci = (con1 >> 2) & 1;
    int w = size & 63, h = size >> 6, x, y;
    long st = desc ? -2 : 2;
    short am = (short)R(0x64), bm = (short)R(0x62), cm = (short)R(0x60), dm = (short)R(0x66);
    ULONG apt = RL(0x50), bpt = RL(0x4C), cpt = RL(0x48), dpt = RL(0x54);
    UWORD adat = R(0x74), bdat = R(0x72), cdat = R(0x70);
    if (!w) w = 64;
    if (!h) h = 1024;
    if ((con0 >> 12) || (con1 >> 12)) ksim_errors++;
    for (y = 0; y < h; y++) {
        int fc = fci;
        for (x = 0; x < w; x++) {
            UWORD a, d;
            if (usea) { adat = rd(apt); apt += st; }
            a = adat;
            if (x == 0) a &= R(0x44);
            if (x == w - 1) a &= R(0x46);
            if (useb) { bdat = rd(bpt); bpt += st; }
            if (usec) { cdat = rd(cpt); cpt += st; }
            d = fn(a, bdat, cdat, lf);
            if (ife || efe) {
                UWORD o = 0;
                int k;
                for (k = 0; k < 16; k++) {
                    int in = (d >> k) & 1;
                    fc ^= in;
                    if (efe ? fc : (fc | in)) o |= (UWORD)(1 << k);
                }
                d = o;
            }
            if (used) { wr(dpt, d); dpt += st; }
            ksim_words++;
        }
        if (usea) apt += desc ? -(long)am : am;
        if (useb) bpt += desc ? -(long)bm : bm;
        if (usec) cpt += desc ? -(long)cm : cm;
        if (used) dpt += desc ? -(long)dm : dm;
    }
    WL(0x50, apt); WL(0x4C, bpt); WL(0x48, cpt); WL(0x54, dpt);
    R(0x74) = adat; R(0x72) = bdat; R(0x70) = cdat;
}

void ksim_go(void)
{
    ksim_blits++;
    if (R(0x42) & 1) line(); else area();
}

void ksim_scramble(ULONG seed)                  /* registers as another blitter user left them */
{
    int i;
    for (i = 0; i < 256; i++) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; ksim_regs[i] = (UWORD)seed; }
    R(0x02) = 0;                                /* DMACONR: blitter idle (BBUSY clear) */
}

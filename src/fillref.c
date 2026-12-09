/* fillref.c - M0 spike: C reference fillers. fr_quad is Rubik's fill_quad_c with the RCfg
 * replaced by module state (same arithmetic, same pixels); fr_tri is the plain triangle
 * reference written for the triangle-via-quad check (SPEC 5.5). */
#include "fillref.h"

short fr_recip[FR_MAXH + 1];
UBYTE *fr_pl[4];
static long rowoff[FR_MAXH];
static short xl[FR_MAXH], xr[FR_MAXH];
static int fr_w, fr_h, fr_depth;

void fr_setup(UBYTE **planes, int bpr, int w, int h, int depth)
{
    int i;
    long o = 0;
    for (i = 0; i < FR_MAXH; i++) { rowoff[i] = o; o += bpr; }
    fr_recip[0] = 0;
    for (i = 1; i <= FR_MAXH; i++) fr_recip[i] = (short)(32767L / i);
    fr_w = w; fr_h = h; fr_depth = depth;
    fr_planes(planes);
}

void fr_planes(UBYTE **planes)
{
    int p;
    for (p = 0; p < 4; p++) fr_pl[p] = p < fr_depth ? planes[p] : 0;
}

void fr_pens(UWORD pw[2][4], int penA, int penB)
{
    int p;
    for (p = 0; p < 4; p++) {
        int a = (penA >> p) & 1, b = (penB >> p) & 1;
        pw[0][p] = (UWORD)((a ? 0xAAAA : 0) | (b ? 0x5555 : 0));
        pw[1][p] = (UWORD)((a ? 0x5555 : 0) | (b ? 0xAAAA : 0));
    }
}

static const UWORD LM[16] = {0xFFFF, 0x7FFF, 0x3FFF, 0x1FFF, 0x0FFF, 0x07FF, 0x03FF, 0x01FF,
                             0x00FF, 0x007F, 0x003F, 0x001F, 0x000F, 0x0007, 0x0003, 0x0001};
static const UWORD RM[16] = {0x8000, 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00,
                             0xFF80, 0xFFC0, 0xFFE0, 0xFFF0, 0xFFF8, 0xFFFC, 0xFFFE, 0xFFFF};

static void fill_span(int y, int x0, int x1, const UWORD *pw8)
{
    int p, w0 = x0 >> 4, w1 = x1 >> 4;
    UWORD m0 = LM[x0 & 15], m1 = RM[x1 & 15];
    long off = rowoff[y];
    const UWORD *pw = pw8 + (y & 1) * 4;
    for (p = 0; p < fr_depth; p++) {
        UWORD *row = (UWORD *)(fr_pl[p] + off);
        UWORD pat = pw[p];
        if (w0 == w1) {
            UWORD m = m0 & m1;
            row[w0] = (UWORD)((row[w0] & ~m) | (pat & m));
        } else {
            int w;
            row[w0] = (UWORD)((row[w0] & ~m0) | (pat & m0));
            for (w = w0 + 1; w < w1; w++) row[w] = pat;
            row[w1] = (UWORD)((row[w1] & ~m1) | (pat & m1));
        }
    }
}

/* one edge into xl/xr: Rubik's rules (horizontal: both ends; else DDA from the upper end) */
static void edge(int x0, int y0, int x1, int y1)
{
    int yy, h = fr_h;
    long xf, slope;
    if (y0 == y1) {
        if (y0 >= 0 && y0 < h) {
            if (x0 < xl[y0]) xl[y0] = (short)x0;
            if (x1 < xl[y0]) xl[y0] = (short)x1;
            if (x0 > xr[y0]) xr[y0] = (short)x0;
            if (x1 > xr[y0]) xr[y0] = (short)x1;
        }
        return;
    }
    if (y0 > y1) { int tx = x0, ty = y0; x0 = x1; y0 = y1; x1 = tx; y1 = ty; }
    {
        short dx = (short)(x1 - x0), dy = (short)(y1 - y0);
        if (dy > FR_MAXH) dy = FR_MAXH;
        slope = ((long)dx * fr_recip[dy]) >> 7;
    }
    xf = ((long)x0 << 8) + 128;
    if (y0 < 0) { xf += slope * (-y0); y0 = 0; }
    for (yy = y0; yy <= y1 && yy < h; yy++) {
        int xi = (int)(xf >> 8);
        if (xi < xl[yy]) xl[yy] = (short)xi;
        if (xi > xr[yy]) xr[yy] = (short)xi;
        xf += slope;
    }
}

static const UWORD *cur_pw;

static void poly(const short *x, const short *y, int n)
{
    int ymin = y[0], ymax = y[0], i, yy, h = fr_h;
    for (i = 1; i < n; i++) {
        if (y[i] < ymin) ymin = y[i];
        if (y[i] > ymax) ymax = y[i];
    }
    if (ymax < 0 || ymin >= h) return;
    if (ymin < 0) ymin = 0;
    if (ymax > h - 1) ymax = h - 1;
    for (yy = ymin; yy <= ymax; yy++) { xl[yy] = 32767; xr[yy] = -32768; }
    for (i = 0; i < n; i++) {
        int j = (i + 1 == n) ? 0 : i + 1;
        edge(x[i], y[i], x[j], y[j]);
    }
    for (yy = ymin; yy <= ymax; yy++) {
        int x0 = xl[yy], x1 = xr[yy];
        if (x0 > x1) continue;
        if (x0 < 0) x0 = 0;
        if (x1 > fr_w - 1) x1 = fr_w - 1;
        if (x0 <= x1) fill_span(yy, x0, x1, cur_pw);
    }
}

void fr_quad(const short *x, const short *y, const UWORD *pw)
{
    cur_pw = pw;
    poly(x, y, 4);
}

void fr_tri(const short *x, const short *y, const UWORD *pw)
{
    cur_pw = pw;
    poly(x, y, 3);
}

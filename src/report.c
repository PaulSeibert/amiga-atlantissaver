/* report.c - see report.h. No stdio, no floats: the text is built with a tiny integer formatter so the
 * host and the Amiga print the same bytes. */
#include "report.h"
#include "render.h"

#define W 320
#define H 200
#define BPR 40

static void (*emit)(const char *);
static char line[160];
static int len;

static void put(const char *s)
{
    while (*s && len < (int)sizeof line - 1)
        line[len++] = *s++;
}

static void putn(long v)
{
    char t[12];
    int n = 0;
    unsigned long u;
    if (v < 0) { put("-"); u = (unsigned long)(-v); } else u = (unsigned long)v;
    if (!u) t[n++] = '0';
    while (u) { t[n++] = (char)('0' + u % 10); u /= 10; }
    while (n) { char c[2]; c[0] = t[--n]; c[1] = 0; put(c); }
}

static void puthex(unsigned long v)
{
    int i;
    char c[2];
    c[1] = 0;
    for (i = 28; i >= 0; i -= 4) { c[0] = "0123456789abcdef"[(v >> i) & 15]; put(c); }
}

static void flush(void)
{
    put("\n");
    line[len] = 0;
    emit(line);
    len = 0;
}

static const char *const names[NFISH] = {"shark0", "shark1", "shark2", "shark3", "dolphin", "mom", "baby"};

static void state_block(long seed, long ticks, Sim *s)
{
    long t;
    int i;
    sim_init(s, (ULONG)seed);
    for (t = 0; t < ticks; t++)
        sim_tick(s);
    put("state seed="); putn(seed); put(" ticks="); putn(ticks); flush();
    for (i = 0; i < NFISH; i++) {                           /* raw fixed-point fields: x y z phi theta psi v htail vtail */
        const Fish *f = &s->f[i];
        put(names[i]); put(" ");
        putn(f->x); put(" "); putn(f->y); put(" "); putn(f->z); put(" ");
        putn(f->phi); put(" "); putn(f->theta); put(" "); putn(f->psi); put(" ");
        putn(f->v); put(" "); putn(f->htail); put(" "); putn(f->vtail);
        flush();
    }
}

static void proj_block(const Sim *s)
{
    static Proj p;
    RenderCfg c;
    static const int show[3] = {F_SHARK0, F_DOLPHIN, F_MOM};
    int i, k;
    render_default_cfg(&c, 0);
    for (i = 0; i < 3; i++) {
        render_project(&s->f[show[i]], &c, &p);
        put("proj "); put(names[show[i]]); put(" lod="); putn(p.lod); put(" draw="); putn(p.visible);
        put(" n="); putn(p.n); flush();
        for (k = 0; k < p.n; k++) {
            putn(p.sx[k]); put(" "); putn(p.sy[k]);
            if ((k & 3) == 3 || k == p.n - 1) flush(); else put("  ");
        }
    }
}

/* The fillers write 16-bit words: on a little-endian host the bytes of each word are swapped in memory.
   The checksum is over the big-endian byte order (what the Amiga holds), so host and Amiga agree. */
#ifdef __m68k__
#define SWZ 0
#else
#define SWZ 1
#endif

static unsigned long fnv(UBYTE **planes)
{
    unsigned long h = 2166136261UL;
    int p;
    long i;
    for (p = 0; p < 4; p++)
        for (i = 0; i < (long)BPR * H; i++)
            h = (h ^ planes[p][i ^ SWZ]) * 16777619UL;
    return h;
}

void report_run(void (*out)(const char *), UBYTE **planes)
{
    static Sim s;
    static const long seeds[] = {1, 2, 3};
    static const long ticks[] = {0, 100, 500};
    static const long ftick[] = {0, 40, 250};
    RenderCfg c;
    RenderStats st;
    int a, b, i;
    long q;
    emit = out; len = 0;
    deform_init();
    put("atlantissaver report 1"); flush();
    for (a = 0; a < 3; a++)
        for (b = 0; b < 3; b++) {
            state_block(seeds[a], ticks[b], &s);
            if (b == 1)
                proj_block(&s);
        }
    k_fill_open(planes, BPR, W, H, 4, 0);                  /* the CPU filler: fill.s on the Amiga, fillref on the host */
    for (i = 0; i < 16; i++)
        k_fill_pen(i, i, i);
    for (a = 0; a < 3; a++)
        for (b = 0; b < 3; b++) {
            sim_init(&s, (ULONG)seeds[a]);
            for (q = 0; q < ftick[b]; q++)
                sim_tick(&s);
            render_default_cfg(&c, 0);
            for (i = 0; i < 4; i++) {
                long n;
                UBYTE *p = planes[i];
                for (n = 0; n < (long)BPR * H; n++)
                    p[n] = 0;
            }
            k_fill_begin();
            render_frame(&s, &c, &st);
            k_fill_end();
            put("scene-s"); putn(seeds[a]); put("-t"); putn(ftick[b]);
            put(" fnv="); puthex(fnv(planes));
            put(" creatures="); putn(st.creatures); put(" drawn="); putn(st.drawn);
            flush();
        }
    k_fill_close();
    put("report done"); flush();
}

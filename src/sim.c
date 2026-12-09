/* sim.c - fixed-point port of the original's InitFishs, SharkPilot, SharkMiss and WhalePilot, in
 * 1/50 s ticks (every per-frame increment x 0.8). tools/ref_model.py is the float oracle, line by line:
 * same random draw order, same thresholds, same source quirks (SPEC 5.6, D2). Formats: atl.h. */
#include "atl.h"

static LONG DEG(LONG d) { return d * 186413L + d / 2; }     /* degrees -> angle format A (2^26 per turn) */
#define STEP05 74565L          /* 0.5 degree x 0.8 per tick, in A (0.4 deg = 74565.35) */
#define STEP10 149131L         /* 1.0 degree x 0.8 */
#define Q025   46603L          /* the 0.25 degree dead band (not scaled): 46603.4 */
#define POSX(u) ((LONG)(u) << 8)

#define V_1_1  18454938L       /* 1.1 in 8.24 */
#define V_INC_ATTACK 2684355L  /* 0.2 x 0.8 */
#define V_INC_WANDER 671089L   /* 0.05 x 0.8 */
#define V_EPS 1024L            /* 6e-5: grid noise of the rounded steps */

/* ---- random numbers: the 31-bit LCG of tools/ref_model.py ------------------------------------ */
static ULONG rnd_next(Sim *s)
{
    s->rng = (s->rng * 1103515245UL + 12345UL) & 0x7FFFFFFFUL;
    return s->rng >> 8;
}

static LONG nrand(Sim *s, LONG n)
{
    return (LONG)(rnd_next(s) % (ULONG)n);
}

static void fish_zero(Fish *f)
{
    UBYTE *p = (UBYTE *)f;
    int i;
    for (i = 0; i < (int)sizeof(Fish); i++)
        p[i] = 0;
}

static LONG loop_dpsi(LONG loop, int dir)       /* 0.4 degree / loop_scale in 1/256 A, signed by the direction */
{
    LONG d = (LONG)(1250999896492LL / loop);    /* 2^50 / 900 = 0.4 degree x 2^24 */
    return dir ? -d : d;
}

void sim_init(Sim *s, ULONG seed)
{
    int i;
    LONG off, psi0;
    Fish *f, *m;
    s->rng = seed & 0x7FFFFFFFUL;
    s->ticks = 0;
    for (i = 0; i < NFISH; i++)
        fish_zero(&s->f[i]);
    for (i = 0; i < 4; i++) {
        f = &s->f[F_SHARK0 + i];
        f->kind = K_SHARK;
        f->x = POSX(70000L + nrand(s, 6000));
        f->y = POSX(nrand(s, 6000));
        f->z = POSX(nrand(s, 6000));
        f->psi = DEG(nrand(s, 360) - 180);
        f->v = V_ONE;
    }
    s->whaledir = (UBYTE)(rnd_next(s) & 1);
    psi0 = s->whaledir ? DEG(90) : DEG(-90);

    f = &s->f[F_DOLPHIN];                                   /* the dolphin */
    f->kind = K_DOLPHIN;
    off = nrand(s, 20000) - 10000;
    f->x = POSX(30000L); f->y = POSX(off); f->z = POSX(off);
    f->phi = DEG(-20); f->psi = psi0;
    f->v = 5L * V_ONE + (LONG)(rnd_next(s) << 2);           /* 5 + frand(2) */
    f->htail = nrand(s, 360) << 16;
    f->loop = 65536L + (LONG)(rnd_next(s) >> 8);            /* 1 + frand(0.5) */
    f->dpsi = loop_dpsi(f->loop, s->whaledir);

    m = &s->f[F_MOM];                                       /* the mother whale */
    m->kind = K_WHALE;
    off = nrand(s, 40000) - 20000;
    m->x = POSX(70000L); m->y = POSX(off); m->z = POSX(off);
    m->phi = DEG(-20); m->psi = psi0;
    m->v = 5L * V_ONE / 2 + (LONG)(rnd_next(s) << 1);       /* 2.5 + frand(1) */
    m->htail = nrand(s, 360) << 16;
    m->loop = 65536L + (LONG)(rnd_next(s) >> 8);
    m->dpsi = loop_dpsi(m->loop, s->whaledir);

    f = &s->f[F_BABY];                                      /* the baby, same mesh as its mother */
    f->kind = K_WHALE;
    f->x = m->x - POSX(10000L); f->y = m->y - POSX(2000L); f->z = m->z - POSX(2000L);
    f->phi = m->phi; f->theta = m->theta; f->psi = m->psi;
    f->v = m->v;
    f->htail = nrand(s, 360) << 16;
    f->loop = m->loop;
    f->dpsi = m->dpsi;
}

/* ---- one step along the heading: speed * 0.8 * v ---------------------------------------------- */
static void advance(Fish *f, long speed)
{
    /* kq = speed * 0.8 * v with 8 fractional bits (up to 2^19). The heading components are 2.30 and the
       products are 64-bit: a direction error of 2^-14 (the 2.14 table) would move a shark 0.7 unit in 55
       ticks, enough to flip SharkPilot's 10 degree decision against the float model. */
    LONG kq = ((f->v >> 8) * (speed * 4L / 5L) + 128) >> 8;
    LONG cth = cos30(f->theta);
    long long ch = ((long long)cos30(f->psi) * cth) >> 32;  /* cos psi cos theta, 2.28 */
    long long sh = ((long long)sin30(f->psi) * cth) >> 32;
    f->x += (LONG)(((long long)kq * ch + (1LL << 27)) >> 28);
    f->y += (LONG)(((long long)kq * sh + (1LL << 27)) >> 28);
    f->z += (LONG)(((long long)kq * sin30(f->theta) + (1LL << 29)) >> 30);
}

/* ---- SharkPilot ------------------------------------------------------------------------------- */
static void shark_pilot(Sim *s, Fish *f)
{
    LONG X = POSX(60000L) - f->x, Y = -f->y, Z = -f->z;
    LONG thetal = f->theta, ttheta, tpsi, d;
    ttheta = atan2_a(Z, hyp_l(X, Y));
    if (ttheta > f->theta + Q025)
        f->theta += STEP05;
    else if (ttheta < f->theta - Q025)
        f->theta -= STEP05;
    if (f->theta > A_90) f->theta = A_90;
    if (f->theta < -A_90) f->theta = -A_90;
    f->dtheta = ((f->theta - thetal) * 225L) >> 9;          /* A -> degrees / 0.8, 16.16 */

    tpsi = atan2_a(Y, X);
    f->attack = 0;
    d = tpsi - f->psi;
    if (d < 0) d = -d;
    if (d < DEG(10)) {
        f->attack = 1;
    } else if (d < DEG(45)) {
        if (f->psi > tpsi) {
            f->psi -= STEP05;
            if (f->psi < -A_180) f->psi += A_TURN;
        } else if (f->psi < tpsi) {
            f->psi += STEP05;
            if (f->psi > A_180) f->psi -= A_TURN;
        }
    } else {
        if (nrand(s, 10000) < 80)                           /* the wander flip, round(100 * 0.8) in 10000 */
            f->sign = f->sign < 0 ? 1 : -1;
        f->psi += f->sign ? STEP10 : -STEP10;               /* the original's sign quirk: +1 for both -1 and 1 */
        if (f->psi > A_180) f->psi -= A_TURN;
        if (f->psi < -A_180) f->psi += A_TURN;
    }

    /* v walks a 0.16 / 0.04 grid, but the steps are rounded (0.16 = 2684354.56 units), so a value that
       "is" 1.0, 3.0 or 5.0 is off by up to a few hundred units: the comparisons allow V_EPS (ref_model.py,
       docstring item 5, rounds v to 9 decimals for the same reason) */
    if (f->attack) {
        if (f->v < V_1_1) f->spurt = 1;
        if (f->spurt) f->v += V_INC_ATTACK;
        if (f->v > 5L * V_ONE + V_EPS) f->spurt = 0;
        if (f->v > V_ONE + V_EPS && !f->spurt) f->v -= V_INC_ATTACK;
    } else {
        if (nrand(s, 10000) < 20 && !f->spurt)              /* spurt start, round(25 * 0.8) in 10000 */
            f->spurt = 1;
        if (f->spurt) f->v += V_INC_WANDER;
        if (f->v > 3L * V_ONE + V_EPS) f->spurt = 0;
        if (f->v > V_ONE + V_EPS && !f->spurt) f->v -= V_INC_WANDER;
    }
    advance(f, 100);
}

static void shark_miss(Sim *s, int i)
{
    Fish *me = &s->f[i];
    int j;
    for (j = 0; j < 4; j++) {
        const Fish *o = &s->f[F_SHARK0 + j];
        LONG X, Y, Z, thetal;
        if (F_SHARK0 + j == i)
            continue;
        X = o->x - me->x; Y = o->y - me->y; Z = o->z - me->z;
        thetal = me->theta;
        /* the 68000 has no 32-bit multiply: skip the two hyp_l when one axis alone is a unit past the
           radius (hyp_l is within 2e-5 of the true length, so the decision cannot change) */
        if ((X > POSX(6001L) || X < -POSX(6001L) || Y > POSX(6001L) || Y < -POSX(6001L) ||
             Z > POSX(6001L) || Z < -POSX(6001L)) ? 0 : hyp_l(hyp_l(X, Y), Z) < POSX(6000L))
            me->theta += Z > 0 ? -STEP10 : STEP10;
        me->dtheta += ((me->theta - thetal) * 225L) >> 9;
    }
}

static void whale_pilot(Sim *s, Fish *f)
{
    LONG acc = (LONG)f->psif + f->dpsi;
    f->psi += acc >> 8;
    f->psif = (UBYTE)(acc & 255);
    f->phi = s->whaledir ? DEG(-20) : DEG(20);
    f->theta = 0;
    advance(f, 250);
}

static void tail_step(Fish *f, int idx)
{
    LONG v5 = (f->v + V_EPS) * 5L, n;                       /* 5 v: v <= 7.5 -> fits */
    if (idx == F_DOLPHIN) n = v5 >> 25;                     /* tail_speed_scale 1/2 */
    else if (idx == F_MOM) n = (v5 / 3) >> 24;              /* 1/3 */
    else n = v5 >> 24;                                      /* sharks and the baby: 1 */
    f->htail = (f->htail - (n * 262144L) / 5) % (360L << 16);   /* n x 0.8 degrees */
}

void sim_tick(Sim *s)
{
    int i;
    for (i = 0; i < 4; i++) {
        shark_pilot(s, &s->f[F_SHARK0 + i]);
        shark_miss(s, F_SHARK0 + i);
    }
    for (i = F_DOLPHIN; i < NFISH; i++)
        whale_pilot(s, &s->f[i]);
    for (i = 0; i < 4; i++) {                               /* DrawShark: htail, then vtail toward the turn rate */
        Fish *f = &s->f[F_SHARK0 + i];
        tail_step(f, F_SHARK0 + i);
        f->vtail += (((f->dtheta - f->vtail) >> 1) * 5243L) >> 15;      /* x 0.1 x 0.8 */
        if (f->vtail > 32768L) f->vtail = 32768L;
        if (f->vtail < -32768L) f->vtail = -32768L;
    }
    for (i = F_DOLPHIN; i < NFISH; i++)
        tail_step(&s->f[i], i);
    s->ticks++;
}

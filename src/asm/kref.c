/* kref.c - C references of the M2 assembly kernels (kernels.h). The assembly must give the
 * same bits for every input (spike/tests/run_kfuzz.sh). Written for clarity, not speed; all
 * 32-bit arithmetic wraps like the 68000's (done in unsigned, then converted). */
#include "kernels.h"

extern const short sintab[1024];

static short hi14(ULONG s)                       /* (s >> 14) & 0xFFFF, s two's complement */
{
    return (short)(UWORD)(s >> 14);
}

static long sdiv(long n, short d)                /* divs.w for the inputs used here (no overflow) */
{
    return n / d;                                /* C truncates toward zero, as divs.w */
}

void k_xform_ref(const short *in, int n, const short m[9], long tx, long ty, long tz,
                 short focal, short cx, short cy, short *out)
{
    ULONG txs = (ULONG)tx << 6, tys = (ULONG)ty << 6, tzs = (ULONG)tz << 6;
    short znear = (short)(focal / 2 + 1);
    int i;
    for (i = 0; i < n; i++) {
        long a = in[0], b = in[1], c = in[2];
        short X = hi14((ULONG)(m[0] * a) + (ULONG)(m[1] * b) + (ULONG)(m[2] * c) + txs);
        short Y = hi14((ULONG)(m[3] * a) + (ULONG)(m[4] * b) + (ULONG)(m[5] * c) + tys);
        short Z = hi14((ULONG)(m[6] * a) + (ULONG)(m[7] * b) + (ULONG)(m[8] * c) + tzs);
        short d = Z < znear ? znear : Z;
        short q = (short)sdiv((long)focal << 14, d);
        out[0] = (short)(cx + hi14((ULONG)((long)X * q)));
        out[1] = (short)(cy - hi14((ULONG)((long)Y * q)));
        out[2] = Z;
        in += 3;
        out += 3;
    }
}

void k_deform_ref(const short *rest, int nv, short *out, const short *grp, int phase, int thrash)
{
    int i, g, ng = *grp++;
    for (i = 0; i < nv * 3; i++) out[i] = rest[i];
    for (g = 0; g < ng; g++) {
        short amp = grp[0], ph = grp[1], cnt = grp[2];
        short s = sintab[(phase + ph) & 1023];
        short a = (short)(((long)amp * (short)thrash) >> 8);
        short o = hi14((ULONG)((long)a * s));
        grp += 3;
        while (cnt-- > 0) {
            UWORD off = (UWORD)*grp++;
            short *p = (short *)((UBYTE *)out + off);
            *p = (short)(*p + o);
        }
    }
}

int k_cull_ref(const short *xyz, const UBYTE *tri, const short *nrm, int np, const short *lobj,
               const UBYTE *pens, short *vt, short *vk, UBYTE *vp)
{
    int t, n = 0;
    for (t = 0; t < np; t++, tri += 3, nrm += 3) {
        const short *A = xyz + 3 * tri[0], *B = xyz + 3 * tri[1], *C = xyz + 3 * tri[2];
        long cr = (long)(short)(B[0] - A[0]) * (short)(C[1] - A[1]) -
                  (long)(short)(B[1] - A[1]) * (short)(C[0] - A[0]);
        long d;
        if (cr >= 0) continue;
        vt[n] = (short)t;
        vk[n] = (short)-(A[2] + B[2] + C[2]);
        d = ((long)nrm[0] * lobj[0] + (long)nrm[1] * lobj[1] + (long)nrm[2] * lobj[2]) >> 14;
        vp[n] = pens[(d + 16384) >> 11];
        n++;
    }
    return n;
}

/* wbargs.c - see wbargs.h. */
#include "wbargs.h"

static int same(const char *a, int n, const char *w)         /* the first n characters of a equal w, any case */
{
    int i;
    for (i = 0; i < n; i++) {
        if (!w[i] || (a[i] & ~0x20) != (w[i] & ~0x20)) return 0;
    }
    return !w[n];
}

static int off_word(const char *v)
{
    return same(v, 1, "0") || same(v, 2, "NO") || same(v, 3, "OFF") || same(v, 5, "FALSE");
}

static int is_number(const char *v)
{
    int n = 0;
    while (*v >= '0' && *v <= '9') { v++; n++; }
    return n && !*v;
}

static int length(const char *s) { int n = 0; while (s[n]) n++; return n; }

int wb_tool_tokens(char *const *tt, char *buf, int bufsize, const char **out, int max)
{
    static const char *const flags[] = { "FULL", "NOBLIT", "SCROLL", 0 };
    static const char *const values[] = { "SCENE", "LOD", "WATER", "SEED", 0 };
    int n = 0, used = 0, i, k;
    if (!tt) return 0;
    for (i = 0; tt[i] && n < max; i++) {
        const char *e = tt[i], *v = 0;
        int kl = 0, isflag = 0, isval = 0, need;
        while (e[kl] && e[kl] != '=') kl++;
        if (e[kl] == '=') v = e + kl + 1;
        for (k = 0; flags[k]; k++) if (same(e, kl, flags[k])) isflag = 1;
        for (k = 0; values[k]; k++) if (same(e, kl, values[k])) isval = 1;
        if (isflag) {
            if (v && off_word(v)) continue;
            need = kl + 1;
            if (used + need > bufsize) break;
            for (k = 0; k < kl; k++) buf[used + k] = e[k];
            buf[used + kl] = 0;
            out[n++] = buf + used;
            used += need;
        } else if (isval && v && is_number(v) && n + 2 <= max) {
            int vl = length(v);
            need = kl + 1 + vl + 1;
            if (used + need > bufsize) break;
            for (k = 0; k < kl; k++) buf[used + k] = e[k];
            buf[used + kl] = 0;
            out[n++] = buf + used;
            used += kl + 1;
            for (k = 0; k <= vl; k++) buf[used + k] = v[k];
            out[n++] = buf + used;
            used += vl + 1;
        }
    }
    return n;
}

/* Host test of the Workbench tool-type reader (src/wbargs.c): the tool types of the icon become the same
 * tokens the command line gives main(). tests/run_wbargs_test.sh. A missing src/wbargs.c is the red state. */
#include <stdio.h>
#include <string.h>
#include "wbargs.h"

static int bad, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { bad++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int run(char *const *tt, const char **out, int max, char *buf, int bs)
{
    return wb_tool_tokens(tt, buf, bs, out, max);
}

static void join(const char **t, int n, char *s)
{
    int i;
    s[0] = 0;
    for (i = 0; i < n; i++) { if (i) strcat(s, " "); strcat(s, t[i]); }
}

int main(void)
{
    const char *o[16];
    char buf[256], s[128];
    int n;
    { char *tt[] = { "FULL", 0 };
      n = run(tt, o, 16, buf, sizeof buf); join(o, n, s);
      CHECK(n == 1 && !strcmp(s, "FULL"), "FULL -> [%s] n=%d", s, n); }
    { char *tt[] = { "FULL", "SCENE=5", "LOD=2", "WATER=3", "SCROLL", "NOBLIT", 0 };
      n = run(tt, o, 16, buf, sizeof buf); join(o, n, s);
      CHECK(n == 9 && !strcmp(s, "FULL SCENE 5 LOD 2 WATER 3 SCROLL NOBLIT"), "all -> [%s] n=%d", s, n); }
    { char *tt[] = { "full", "scene=7", 0 };                                   /* case does not matter */
      n = run(tt, o, 16, buf, sizeof buf); join(o, n, s);
      CHECK(n == 3 && !strcmp(s, "full scene 7"), "lower case -> [%s]", s); }
    { char *tt[] = { "(FULL)", "(SCENE=5)", 0 };                               /* the Workbench way to switch one off */
      n = run(tt, o, 16, buf, sizeof buf);
      CHECK(n == 0, "disabled types give %d tokens", n); }
    { char *tt[] = { "DONOTWAIT", "FILETYPE=x", "REPORT", "BENCH", "KEYS", "DONE", 0 };   /* unknown, or test commands */
      n = run(tt, o, 16, buf, sizeof buf);
      CHECK(n == 0, "unknown and test-command types give %d tokens", n); }
    { char *tt[] = { "SCENE", "LOD=", "WATER=x", 0 };                          /* a value key without a usable value */
      n = run(tt, o, 16, buf, sizeof buf);
      CHECK(n == 0, "value keys without a number give %d tokens", n); }
    { char *tt[] = { "FULL=NO", "SCROLL=0", "NOBLIT=OFF", "FULL=YES", 0 };     /* a flag with a value: off words switch it off */
      n = run(tt, o, 16, buf, sizeof buf); join(o, n, s);
      CHECK(n == 1 && !strcmp(s, "FULL"), "flag values -> [%s] n=%d", s, n); }
    { char *tt[] = { "FULL", "SCENE=5", "LOD=2", 0 };                          /* a short output table is respected */
      n = run(tt, o, 2, buf, sizeof buf);
      CHECK(n == 1, "limit 2 gives %d (a KEY VALUE pair is never cut)", n); }
    { char *tt[] = { "SCENE=5", "LOD=2", 0 };                                  /* a short buffer is respected too */
      n = run(tt, o, 16, buf, 8);
      CHECK(n <= 2, "short buffer gives %d tokens", n); }
    n = wb_tool_tokens(0, buf, sizeof buf, o, 16);
    CHECK(n == 0, "no tool types give %d", n);
    printf("%d checks, %d failed\n", checks, bad);
    return bad != 0;
}

/* Test helper (never shipped): write the free memory (chip, fast, total) with a label to a file, so a Workbench start
 * and quit of the saver can be compared before and after.  memlog LABEL FILE  (appends one line).
 * Kickstart 1.3 (V33) calls only. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

static char *num(char *p, ULONG v)
{
    char t[12];
    int n = 0;
    do { t[n++] = (char)(0x30 + v % 10); v /= 10; } while (v);
    while (n) *p++ = t[--n];
    return p;
}

int main(int argc, char **argv)
{
    char line[96], *p = line;
    const char *s;
    BPTR f;
    if (argc < 3) return 20;
    for (s = argv[1]; *s; ) *p++ = *s++;
    for (s = " chip "; *s; ) *p++ = *s++;
    p = num(p, AvailMem(MEMF_CHIP));
    for (s = " fast "; *s; ) *p++ = *s++;
    p = num(p, AvailMem(MEMF_FAST));
    for (s = " any "; *s; ) *p++ = *s++;
    p = num(p, AvailMem(MEMF_ANY));
    for (s = " largest-chip "; *s; ) *p++ = *s++;
    p = num(p, AvailMem(MEMF_CHIP | MEMF_LARGEST));
    *p++ = 10;
    f = Open((CONST_STRPTR)argv[2], MODE_READWRITE);
    if (!f) return 20;
    Seek(f, 0, OFFSET_END);
    Write(f, line, p - line);
    Close(f);
    return 0;
}

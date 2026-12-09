/* Host build of src/report.c: prints the REPORT text on stdout (the Amiga prints the same bytes). */
#include <stdio.h>
#include "report.h"

static UBYTE pl[4][8000];

static void out(const char *s) { fputs(s, stdout); }

int main(void)
{
    UBYTE *planes[4] = {pl[0], pl[1], pl[2], pl[3]};
    report_run(out, planes);
    return 0;
}

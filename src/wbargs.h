/* wbargs.h - the icon's tool types as command-line tokens (no Amiga calls, so the host test runs the same code).
 * Started from Workbench there is no command line; main() feeds these tokens to the same parser:
 *   FULL  NOBLIT  SCROLL       flags (FULL=NO, SCROLL=0, NOBLIT=OFF switch one off)
 *   SCENE=n  LOD=n  WATER=n  SEED=n   values (a number is required)
 * Case does not matter; "(FULL)" is a disabled entry; anything else (and the test commands REPORT, BENCH...) is
 * ignored. A "KEY=VALUE" entry gives the two tokens KEY and VALUE, copied into buf. Returns the token count
 * (at most max); a full buffer ends the list early. */
#ifndef WBARGS_H
#define WBARGS_H
int wb_tool_tokens(char *const *tooltypes, char *buf, int bufsize, const char **out, int max);
#endif

/* report.h - the deterministic self-test text (REPORT): integer state of the simulation after N ticks,
 * the projected vertices of the default scene, and frame checksums of rendered scenes. The same file
 * is compiled for the host (tests/run_report_test.sh) and the Amiga (atlantissaver REPORT); the two
 * outputs must be identical, byte for byte, on every Kickstart. */
#ifndef REPORT_H
#define REPORT_H
#include "atl_types.h"

/* out receives the text in pieces; planes: four 8000-byte planes (320 x 200) for the frame checksums */
void report_run(void (*out)(const char *), UBYTE **planes);

#endif

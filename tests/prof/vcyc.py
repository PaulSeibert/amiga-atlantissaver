#!/usr/bin/env python3
"""vcyc.py - vamos with a 68000 cycle total: runs the program like `vamos` and prints
"VCYC <cycles>" on stderr at exit. The counts are the CPU core's instruction timings (no wait states):
on a stock A500 with 4 lores planes the CPU loses no chip-bus slots, so they predict CPU-only work
(blitter time and the OS are not in them). Used by tests/prof/run_prof.sh. Spike/dev tool."""
import atexit
import sys

from amitools.vamos.machine import machine as _m

_total = [0]
_orig = _m.Machine.execute


def _execute(self, max_cycles=1000):
    er = _orig(self, max_cycles)
    _total[0] += er.cycles
    return er


_m.Machine.execute = _execute
atexit.register(lambda: print("VCYC %d" % _total[0], file=sys.stderr))

from amitools.tools.vamos import main  # noqa: E402

sys.exit(main())

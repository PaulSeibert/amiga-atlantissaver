#!/usr/bin/env python3
"""histo.py TRACE NM [BASE]: instructions per function from a vamos -I trace and `m68k-amigaos-nm -n`
of the program (text symbols of the code hunk; BASE = load address of the code hunk, default: the
first traced PC). Instruction counts, not cycles: a guide to where a run spends its time. Dev tool."""
import bisect
import re
import sys

syms = []
for ln in open(sys.argv[2]):
    p = ln.split()
    if len(p) == 3 and p[1] in "Tt":
        syms.append((int(p[0], 16), p[2]))
syms.sort()
addrs = [a for a, _ in syms]
pcs = []
pat = re.compile(r"\s([0-9a-f]{6})\s{4}\S")
for ln in open(sys.argv[1], errors="replace"):
    m = pat.search(ln)
    if m and "instr" in ln:
        pcs.append(int(m.group(1), 16))
base = int(sys.argv[3], 16) if len(sys.argv) > 3 else pcs[0]
count = {}
for pc in pcs:
    off = pc - base
    i = bisect.bisect_right(addrs, off) - 1
    name = syms[i][1] if 0 <= i < len(syms) and off >= 0 else "(outside)"
    count[name] = count.get(name, 0) + 1
tot = len(pcs)
for name, n in sorted(count.items(), key=lambda x: -x[1])[:25]:
    print("%-28s %7d  %5.1f %%" % (name, n, 100.0 * n / tot))
print("total instructions", tot)

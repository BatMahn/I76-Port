#!/usr/bin/env python3
"""gaps.py - silent gaps in a raw 16-bit stereo capture (SDL's disk audio driver): runs of exact zeros of at least
2 ms after the first sound, which in a mission (the engine always running) are the device running dry.

  gaps.py <file.raw> <rate>
"""
import sys
import numpy as np
x = np.fromfile(sys.argv[1], dtype='<i2').reshape(-1, 2)
rate = int(sys.argv[2])
z = np.all(x == 0, axis=1)
nz = np.nonzero(~z)[0]
if not len(nz):
    print("all silent"); sys.exit()
z = z[nz[0]:nz[-1] + 1]
d = np.diff(np.concatenate([[0], z.astype(np.int8), [0]]))
starts, ends = np.nonzero(d == 1)[0], np.nonzero(d == -1)[0]
runs = [(s, e - s) for s, e in zip(starts, ends) if e - s >= rate * 0.002]
tot = sum(r for _, r in runs)
print(f"{len(x)/rate:.1f} s, sound from {nz[0]/rate:.2f} s; silent gaps of 2 ms or more after it: {len(runs)}, "
      f"{tot/rate*1000:.0f} ms in all" + ("; at " + ", ".join(f"{(s+nz[0])/rate:.2f} s ({n/rate*1000:.0f} ms)" for s, n in runs[:12]) if runs else ""))

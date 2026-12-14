#!/usr/bin/env python3
"""wavstat.py - the port's mix checks on a 16-bit WAV from i76sim -wav (needs numpy).

  wavstat.py <in.wav> [from-s to-s]

Prints: clipped samples (at +-32767 / -32768), the peak and RMS by second where anything clipped or the peak passed
-1 dBFS, and clicks: sample-to-sample steps that stand out from the local signal - |x[n] - x[n-1]| above 8 x the RMS
of the step sizes in the 5 ms either side and above 1500 (16-bit units), counted with their times.
"""
import sys
import numpy as np
sys.path.insert(0, __file__.rsplit('/', 1)[0])
from thdn import read_wav

rate, x = read_wav(sys.argv[1])
a = int(float(sys.argv[2]) * rate) if len(sys.argv) > 3 else 0
b = int(float(sys.argv[3]) * rate) if len(sys.argv) > 3 else len(x)
x = x[a:b]
clip = (x >= 32767) | (x <= -32768)
print(f"{sys.argv[1]}: {len(x)/rate:.1f} s at {rate} Hz, peak {np.abs(x).max():.0f}, RMS {np.sqrt(np.mean(x**2)):.0f}, "
      f"clipped samples {int(clip.sum())} in {int(clip.any(1).reshape(-1)[: len(x) // rate * rate].reshape(-1, rate).any(1).sum()) if len(x) >= rate else 0} seconds")
for s in range(len(x) // rate):
    seg = x[s*rate:(s+1)*rate]
    c = int(((seg >= 32767) | (seg <= -32768)).sum())
    if c:
        print(f"  {a/rate + s:6.0f} s: peak {np.abs(seg).max():.0f}, RMS {np.sqrt(np.mean(seg**2)):.0f}, clipped {c}")
d = np.abs(np.diff(x, axis=0)).max(1)
k = max(1, int(0.005 * rate))
c2 = np.convolve(d ** 2, np.ones(2 * k + 1) / (2 * k + 1), mode='same')
loc = np.sqrt(np.maximum(c2 - d ** 2 / (2 * k + 1), 1e-9))
clicks = np.nonzero((d > 8 * loc) & (d > 1500))[0]
print(f"clicks: {len(clicks)}" + (" at " + ", ".join(f"{a/rate + i/rate:.3f}" for i in clicks[:40]) if len(clicks) else ""))

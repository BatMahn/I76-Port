#!/usr/bin/env python3
"""thdn.py - THD+N of a test tone in a 16-bit WAV (the port's audio checks; needs numpy).

  thdn.py tone <in.wav> <freq> [skip-seconds]      the tone's level against everything else (dB), left channel
  thdn.py gen <out.wav> <rate> <freq> <seconds> [dBFS] [bits]   a stereo sine (bits 16 / 24) for a music folder

THD+N here: the tone fitted (sine, cosine and offset at the known frequency, least squares, over the whole window
after skip), the residual's RMS against the fitted tone's RMS - the higher the cleaner. A Blackman-Harris-free
method: the fit is exact for a stationary tone, so no window leakage limits it.
"""
import struct, sys
import numpy as np

def read_wav(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'RIFF' and d[8:12] == b'WAVE'
    o, rate, ch, bits, data = 12, 0, 0, 0, None
    while o + 8 <= len(d):
        cid, size = d[o:o+4], struct.unpack('<I', d[o+4:o+8])[0]
        if cid == b'fmt ':
            _, ch, rate, _, _, bits = struct.unpack('<HHIIHH', d[o+8:o+24])
        elif cid == b'data':
            data = d[o+8:o+8+size]
        o += 8 + size + (size & 1)
    assert bits == 16
    x = np.frombuffer(data, dtype='<i2').astype(np.float64).reshape(-1, ch)
    return rate, x

def tone(path, f, skip=0.1):
    rate, x = read_wav(path)
    y = x[int(skip * rate):, 0]
    y = y[:len(y) - int(0.05 * rate)]   # away from the end
    t = np.arange(len(y)) / rate
    A = np.stack([np.sin(2 * np.pi * f * t), np.cos(2 * np.pi * f * t), np.ones_like(t)], 1)
    c, *_ = np.linalg.lstsq(A, y, rcond=None)
    fit = A @ c
    r = y - fit
    amp = np.hypot(c[0], c[1])
    db = 20 * np.log10((amp / np.sqrt(2)) / max(np.sqrt(np.mean(r ** 2)), 1e-9))
    return rate, amp, db

def gen(path, rate, f, secs, dbfs=-6.0, bits=16):
    n = int(rate * secs)
    t = np.arange(n) / rate
    a = 10 ** (dbfs / 20)
    s = a * np.sin(2 * np.pi * f * t)
    if bits == 16:
        q = np.round(s * 32767 + np.random.default_rng(1).triangular(-1, 0, 1, n)).clip(-32768, 32767).astype('<i2')
        pcm = np.stack([q, q], 1).tobytes()
    else:
        q = np.round(s * 8388607).astype(np.int64)
        b = np.stack([q, q], 1).reshape(-1)
        pcm = b''.join(int(v & 0xffffff).to_bytes(3, 'little') for v in b)
    ba = 2 * bits // 8
    h = b'RIFF' + struct.pack('<I', 36 + len(pcm)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 2, rate, rate * ba, ba, bits)
    open(path, 'wb').write(h + b'data' + struct.pack('<I', len(pcm)) + pcm)

if __name__ == '__main__':
    if sys.argv[1] == 'tone':
        rate, amp, db = tone(sys.argv[2], float(sys.argv[3]), float(sys.argv[4]) if len(sys.argv) > 4 else 0.1)
        print(f"{sys.argv[2]}: {rate} Hz, tone amplitude {amp:.1f}, THD+N {db:.1f} dB")
    elif sys.argv[1] == 'gen':
        gen(sys.argv[2], int(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5]),
            float(sys.argv[6]) if len(sys.argv) > 6 else -6.0, int(sys.argv[7]) if len(sys.argv) > 7 else 16)

def at(path, f, g, skip=0.1):
    """the component at g against the tone at f (dB), left channel"""
    rate, x = read_wav(path)
    y = x[int(skip * rate):, 0]
    y = y[:len(y) - int(0.05 * rate)]
    t = np.arange(len(y)) / rate
    def amp(fr):
        A = np.stack([np.sin(2 * np.pi * fr * t), np.cos(2 * np.pi * fr * t), np.ones_like(t)], 1)
        c, *_ = np.linalg.lstsq(A, y, rcond=None)
        return np.hypot(c[0], c[1])
    return 20 * np.log10(max(amp(g), 1e-9) / amp(f))

if __name__ == '__main__' and sys.argv[1] == 'at':
    print(f"{sys.argv[2]}: {float(sys.argv[4]):.0f} Hz at {at(sys.argv[2], float(sys.argv[3]), float(sys.argv[4])):.1f} dB re {float(sys.argv[3]):.0f} Hz")

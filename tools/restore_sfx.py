#!/usr/bin/env python3
"""Rebuilds data/sfx/hd: the clipped 8-bit DAC samples with their peaks restored.

Usage: python3 tools/restore_sfx.py        (needs numpy)

Samples with more than 1% of their length at full scale are rebuilt, at their
own rate, as 32-bit float WAV so the restored peaks keep their height (the game
plays these samples at 0.375, so there is room for them).
"""
import glob
import os
import struct
import wave

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SFX = os.path.join(ROOT, "data", "sfx")


def declip(x, hi, lo, frame=256, hop=64, iters=60, cap=2.0):
    """Samples >= hi or <= lo are clipped. Each frame is rebuilt from as few
    frequencies as explain the good samples, with the clipped ones held at or
    beyond the clip level, at most cap times it (A-SPADE style). Good samples
    are kept as they were."""
    top, bot = x >= hi, x <= lo
    y, t, b = (np.pad(a, frame) for a in (x, top, bot))
    out, norm = np.zeros_like(y), np.zeros_like(y)
    win = np.hanning(frame)
    for s in range(0, len(y) - frame + 1, hop):
        f, ft, fb = y[s:s + frame], t[s:s + frame], b[s:s + frame]
        r = f.copy()
        if ft.any() or fb.any():
            u = np.zeros(frame + 1, complex)  # 2x oversampled spectrum
            for it in range(iters):
                c = np.fft.rfft(r, 2 * frame) + u
                keep = np.argsort(np.abs(c))[-min(2 + it // 2, len(c)):]
                z = np.zeros_like(c)
                z[keep] = c[keep]
                v = np.fft.irfft(z - u, 2 * frame)[:frame]
                r = f.copy()
                r[ft] = np.clip(v[ft], f[ft], cap * hi)
                r[fb] = np.clip(v[fb], cap * lo, f[fb])
                u += np.fft.rfft(r, 2 * frame) - z
        out[s:s + frame] += r * win
        norm[s:s + frame] += win
    res = (out / np.maximum(norm, 1e-9))[frame:-frame]
    good = ~(top | bot)
    res[good] = x[good]
    return res


def write_float_wav(path, x, rate):
    data = x.astype("<f4").tobytes()
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt "
                + struct.pack("<IHHIIHH", 16, 3, 1, rate, rate * 4, 4, 32)
                + b"data" + struct.pack("<I", len(data)) + data)


def main():
    os.makedirs(os.path.join(SFX, "hd"), exist_ok=True)
    count = 0
    for path in sorted(glob.glob(os.path.join(SFX, "dac*.wav"))):
        with wave.open(path) as w:
            rate = w.getframerate()
            raw = np.frombuffer(w.readframes(w.getnframes()), np.uint8)
        if np.isin(raw, (0, 255)).mean() <= 0.01:
            continue
        x = (raw.astype(float) - 128) / 128
        y = declip(x, 127 / 128, -1.0)
        write_float_wav(os.path.join(SFX, "hd", os.path.basename(path)), y - y.mean(), rate)
        count += 1
    print(f"data/sfx/hd: {count} samples restored")


if __name__ == "__main__":
    main()

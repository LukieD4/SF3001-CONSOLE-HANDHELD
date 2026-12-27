"""heard.py RUNS... : length, loudness, main tone and biggest step of the sound a run made"""
import sys, numpy as np
for f in sys.argv[1:]:
    a = np.fromfile(f'build/media_{f}/heard_{f}.raw', '<i2'); a = a[:len(a) // 2 * 2].reshape(-1, 2).astype(float); n = len(a); x = a[n // 3:n // 3 + 48000, 0]; F = np.abs(np.fft.rfft(x * np.hanning(len(x)))); print(f, round(n / 48000, 2), 's peak', np.abs(a).max(), 'main tone', round(F.argmax() * 48000 / len(x), 1), 'biggest step', np.abs(np.diff(x)).max())

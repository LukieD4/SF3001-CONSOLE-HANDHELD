"""tail.py RUNS... : how loud each second of a run was (rms)"""
import sys, numpy as np
for f in sys.argv[1:]:
    p = f if '/' in f else f'build/media_{f}/heard_{f}.raw'; a = np.fromfile(p, '<i2'); a = a[:len(a) // 96000 * 96000].reshape(-1, 96000).astype(float); print(f, ' '.join(str(int(v)) for v in np.sqrt((a ** 2).mean(1))))

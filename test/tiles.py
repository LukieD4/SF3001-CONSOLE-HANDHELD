"""tiles.py OUT COLUMNS SCALE FILE... : screenshots of the simulator (raw, on their side) next to each other"""
import sys, numpy as np
from PIL import Image
out, n, k, f = sys.argv[1], int(sys.argv[2]), float(sys.argv[3]), sys.argv[4:]; w, h = int(854 * k), int(480 * k)
im = Image.new('RGB', (n * (w + 6), (len(f) + n - 1) // n * (h + 6)), (90, 90, 90))
for i, x in enumerate(f):
    a = np.fromfile(x, '<u2')[:480 * 854].reshape(854, 480)[:, ::-1].T; r = np.dstack([(a >> 11) * 255 // 31, (a >> 5 & 63) * 255 // 63, (a & 31) * 255 // 31]).astype('uint8')
    im.paste(Image.fromarray(r).resize((w, h), Image.LANCZOS), (i % n * (w + 6), i // n * (h + 6)))
im.save(out)

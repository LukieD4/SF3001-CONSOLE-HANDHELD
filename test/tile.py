"""tile.py OUT COLUMNS DIR... : all shots of some runs in one picture"""
import glob, re, sys
from PIL import Image
f = [p for d in sys.argv[3:] for p in sorted(glob.glob(d + '/shot_*.png'), key=lambda p: int(re.findall(r'_(\d+)\.png', p)[0]))]; c = int(sys.argv[2]); w, h = 854 * 2 // 3, 320
if '-full' in sys.argv: w, h = 854, 480
o = Image.new('RGB', (c * (w + 6), ((len(f) + c - 1) // c) * (h + 6)), 'red')
for i, p in enumerate(f): o.paste(Image.open(p).resize((w, h), Image.LANCZOS), (i % c * (w + 6), i // c * (h + 6)))
o.save(sys.argv[1]); print(len(f), o.size)

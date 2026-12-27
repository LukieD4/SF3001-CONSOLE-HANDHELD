"""blink_sheet.py DIR FROM TO [STEP]: the pictures of blink.py side by side, turned upright"""
import sys
from PIL import Image
d, a, b = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); s = int(sys.argv[4]) if len(sys.argv) > 4 else 1
raw = open(d + '/blink.raw', 'rb').read(); k = range(a, min(b, len(raw) // 6420), s); im = Image.new('L', (12 * 160, (len(k) + 11) // 12 * 92))
for i, n in enumerate(k): im.paste(Image.frombytes('L', (60, 107), raw[n * 6420:n * 6420 + 6420]).rotate(90, expand=True).resize((158, 90)), (i % 12 * 160, i // 12 * 92))
im.save(d + '/blink.png')

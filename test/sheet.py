"""sheet.py DIR NAME... : put several screenshots on one page"""
import sys
from PIL import Image
b, n = sys.argv[1], sys.argv[2:]
o = Image.new('RGB', (1290, 370 * ((len(n) + 1) // 2) - 10), (90, 90, 90))
for i, k in enumerate(n): o.paste(Image.open(f'{b}/shot_{k}.png').convert('RGB').resize((640, 360)), ((i % 2) * 650, (i // 2) * 370))
o.save(b + '/sheet.png')

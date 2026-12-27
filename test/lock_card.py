"""lock_card.py FOLDER : a made-up card for the 18+ lock. Passcode 0459 (up, top, right, right shoulder)."""
import hashlib, os, shutil, sys
from pathlib import Path
from PIL import Image, ImageDraw
C = Path(sys.argv[1]); shutil.rmtree(C, ignore_errors=True); S = Path(__file__).resolve().parents[1] / 'build/samples'
for d in ('retroarch/menu', 'retroarch/screenshots', 'Books', 'Movies', 'Music', 'Photos/NSFW', 'PS'): (C / d).mkdir(parents=True)
def hexa(s): return b'<' + (b'\xfe\xff' + s.encode('utf-16-be')).hex().encode() + b'>'
def pdf(name, title, keys):
    o = [b'<< /Type /Catalog /Pages 2 0 R >>', b'<< /Type /Pages /Count 1 /Kids [3 0 R] >>', b'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 400] >>', b'<< /Title ' + title + (b' /Keywords ' + keys if keys else b'') + b' >>']
    b = b'%PDF-1.7\n'; at = []
    for i, x in enumerate(o): at.append(len(b)); b += b'%d 0 obj\n%s\nendobj\n' % (i + 1, x)
    s = len(b); b += b'xref\n0 %d\n0000000000 65535 f \n' % (len(o) + 1) + b''.join(b'%010d 00000 n \n' % a for a in at) + b'trailer\n<< /Size %d /Root 1 0 R /Info 4 0 R >>\nstartxref\n%d\n%%%%EOF\n' % (len(o) + 1, s); (C / 'Books' / name).write_bytes(b)
pdf('A Rated One.pdf', b'(Plain)', b'(rating:explicit, painter, otter)'); pdf('B Wide Rated.pdf', hexa('Café'), hexa('rating:explicit, café')); pdf('C Questionable 18+.pdf', b'(x)', b'(rating:questionable, rating)')
pdf('D Safe.pdf', b'(x)', b'(rating:safe)'); pdf('E Title says.pdf', b'(Evening \\(Adults only\\))', b''); pdf('F Nothing.pdf', b'(Volume 2018)', b'')
for n in ('G Story 18 plus.txt', 'H Story nsfw.epub', 'I In 1918+ years.txt', 'J 18 plush toys.txt', 'K Story 18 +.txt', 'L Adult_Only tale.txt', 'M Room 18.txt'): (C / 'Books' / n).write_text('Once upon a time.')
for n in ('Harbour.mp4', 'Night 18+.mp4'): (C / 'Movies' / n).write_text('x')
songs = sorted(f for f in (S / 'Music').rglob('*') if f.suffix in ('.mp3', '.ogg', '.flac', '.wav'))[:3]
for n, f in zip(('One', 'Two NSFW', 'Three'), songs): shutil.copy(f, C / 'Music' / (n + f.suffix))
for i, n in enumerate(('a.png', 'b 18+.png', 'c.png', 'NSFW/d.png', 'e.png')): im = Image.new('RGB', (640, 360), ((40, 90, 160), (200, 30, 30), (40, 150, 90), (200, 30, 30), (170, 120, 40))[i]); ImageDraw.Draw(im).text((300, 170), n); im.save(C / "Photos" / n); os.utime(C / "Photos" / n, (1790000000 - i * 90000,) * 2)
(C / 'PS/Game 18+.cue').write_text('x')
h0 = salt = bytes(range(16)); h = hashlib.sha256(salt + b'0459').digest()
for _ in range(4000): h = hashlib.sha256(h + salt + b'0459').digest()
(C / 'retroarch/menu/lock.txt').write_bytes(b'1 4000 %s %s\n' % (salt.hex().encode(), h.hex().encode()))

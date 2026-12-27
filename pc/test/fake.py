"""fake.py DIR : a pretend card and a folder of things to upload, all invented"""
import sys, shutil, subprocess, os, time, zipfile, io, random
from pathlib import Path
from PIL import Image, ImageDraw

D = Path(sys.argv[1]); shutil.rmtree(D, ignore_errors=True); C, U = D / 'card', D / 'pc'; random.seed(4)
def view(w, h, n):
    r = random.Random(n); im = Image.new('RGB', (w, h)); d = ImageDraw.Draw(im); a, b = [tuple(r.randint(40, 230) for _ in range(3)) for _ in 'ab']
    for y in range(h): d.line((0, y, w, y), fill=tuple(int(a[i] + (b[i] - a[i]) * y / h) for i in range(3)))
    m = min(w, h); cx = r.uniform(.2, .8) * w; d.ellipse((cx - m * .1, h * .15, cx + m * .1, h * .15 + m * .2), fill=(255, 243, 210))
    for k in range(3): c = tuple(int(v * (.7 - k * .2)) for v in b); d.polygon([(0, h)] + [(x, h * (.55 + k * .14) + m * .08 * __import__('math').sin(x / w * (5 + k) + n + k)) for x in range(0, w + 20, 20)] + [(w, h)], fill=c)
    return im
def save(im, p, **k): p.parent.mkdir(parents=True, exist_ok=True); im.save(p, **k); return p
def ff(*a): subprocess.run([r'C:\ffmpeg\bin\ffmpeg.exe', '-v', 'error', '-y', *map(str, a)], check=True)
def comic(p, n, title):
    p.parent.mkdir(parents=True, exist_ok=True); fs = [view(700, 1000, n * 10 + i) for i in range(3)]; fs[0].save(p, 'PDF', save_all=True, append_images=fs[1:], title=title, author='nobody', keywords='rating:safe')
for f, t in {'retroarch/menu/settings.txt': 'theme=Ocean\nsound=1\n', 'retroarch/menu/clock.txt': '1798320944 0\n', 'retroarch/menu/recent.txt': '', 'retroarch/retroarch.cfg': 'x = "1"\n', 'retroarch/saves/Game.srm': 'save', 'retroarch/states/PCSX/Game.state1': 'state' * 999, 'retroarch/config/a/b.opt': 'o', 'cubegm/setting.xml': '<x/>', 'roms/Game One.bin': 'ROM' * 5000, 'roms/Game Two.cue': 'FILE', 'Ebook/readme.txt': 'A short story.\n' * 40, 'Ebook/The Lighthouse Keeper.epub': 'PK', 'Music/.hidden.mp3': 'x'}.items(): p = C / f; p.parent.mkdir(parents=True, exist_ok=True); p.write_text(t, newline='\n')
(C / 'retroarch/menu/front').write_bytes(b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0')
now = time.time()
for i in range(9): p = save(view(854, 480, i), C / f'retroarch/screenshots/{["Harbour Racer", "Moon Garden", "SF3001"][i % 3]} 2026-12-{12 + i} 18.0{i}.02.png'); os.utime(p, (now - i * 50000,) * 2)
for i in range(7): p = save(view(*[(1600, 1200), (1200, 1600), (2400, 900)][i % 3], 20 + i), C / f'Photo/{["Bay", "Hills", "Walk", "Old bridge", "Evening", "North", "Garden"][i]}.jpg'); os.utime(p, (now - 1e6 - i * 90000,) * 2)
(C / 'retroarch/recordings').mkdir(); (C / 'Movie').mkdir(); (U / 'Album One').mkdir(parents=True)
cover = save(view(500, 500, 77), D / 'tmp/cover.jpg')
ff('-f', 'lavfi', '-i', 'testsrc2=s=320x240:d=2:r=15', '-c:v', 'mjpeg', C / 'retroarch/recordings/Moon Garden-261224.avi')
for n, s in (('Night Ferry', 'mandelbrot=s=640x360:r=12'), ('Clouds', 'gradients=s=640x360:r=12')): ff('-f', 'lavfi', '-i', s, '-t', 3, '-c:v', 'libx264', '-pix_fmt', 'yuv420p', C / f'Movie/{n}.mp4')
for i, (dirn, n) in enumerate([(C / 'Music/The Made Ups', '1 Harbour Lights'), (C / 'Music/The Made Ups', '2 Slow Tide'), (C / 'Music', 'Test Tone'), (U / 'Album One', '01 First'), (U / 'Album One', '02 Second')]): dirn.mkdir(parents=True, exist_ok=True); ff('-f', 'lavfi', '-i', f'sine=f={300 + 60 * i}:d=2', '-i', cover, '-map', 0, '-map', 1, '-c:v', 'copy', '-disposition:v', 'attached_pic', '-id3v2_version', 3, dirn / f'{n}.mp3')
comic(C / 'Ebook/Lantern Street 1.pdf', 5, 'Lantern Street 1'); comic(U / 'Lantern Street 2.pdf', 6, 'Lantern Street 2'); save(view(300, 300, 9), U / 'Album One/cover.jpg')
save(view(1000, 700, 41), U / 'New picture.png'); save(view(1200, 800, 42), U / 'Bay.jpg'); ex = Image.Exif(); ex[274] = 6; save(view(900, 600, 43), U / 'Turned.jpg', exif=ex); (U / 'Not yet.psd').write_bytes(b'8BPS'); save(view(900, 600, 45), U / 'Trip/Day 1/a.jpg'); save(view(900, 600, 46), U / 'Trip/Day 1/x/y/z/deep.jpg'); (U / 'Trip/Thumbs.db').write_text('x')
save(view(600, 400, 47), U / '漫画 été.jpg'); shutil.copy(C / 'Movie/Clouds.mp4', U / 'Holiday.mp4'); (U / 'Holiday.srt').write_text('1\n00:00:00,000 --> 00:00:02,000\nHello\n'); shutil.copy2(C / 'Photo/Hills.jpg', U / 'Hills.jpg')
with open(U / 'Big film.mkv', 'wb') as f: f.write(os.urandom(1 << 20) * 600)
shutil.rmtree(D / 'tmp'); print(sum(1 for _ in C.rglob('*')), 'things on the pretend card')

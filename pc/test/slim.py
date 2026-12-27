"""slim.py [songs|films|books|upload] : making media smaller: on the card with a right click, and at upload. All files are made up"""
import sys, shutil, subprocess, time, os, io, json, zipfile, zlib, random, re, html
from pathlib import Path
from PIL import Image, ImageDraw, ImageChops, ImageStat
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8'); P = Path(__file__).resolve().parents[2]; PART = (sys.argv[1:] or ['songs'])[0]; D = P / f'build/pc/try-slim-{PART}'; shutil.rmtree(D, ignore_errors=True); K, U = D / 'card', D / 'pc'; bad = 0; SLIM, SIZE, COVER, ALT = 12, 3, 11, 25; TOTEXT = shutil.which('pdftotext') or r'C:\Program Files\Git\ucrt64\bin\pdftotext.exe'
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', n, str(x)[:700] if not v else '', flush=True)
def sh(*a): return subprocess.run([str(x) for x in a], capture_output=True)
def ff(*a): r = sh(r'C:\ffmpeg\bin\ffmpeg.exe', '-v', 'error', '-y', *a); assert not r.returncode, r.stderr
def probe(f): return json.loads(sh(r'C:\ffmpeg\bin\ffprobe.exe', '-v', 'error', '-show_streams', '-show_format', '-of', 'json', f).stdout)
def long_(f): return float(probe(f)['format']['duration'])
def settled(sec=120): a.calm(sec); time.sleep(.3); a.calm(sec)
def see(name):
    for k in (36, 35): 
        if any(z[0] == ITEM and z[2] == name for z in a.state()['zones']): break
        a.key(k); time.sleep(.7)
def ask(name):
    a.key(27); a.wait(lambda v: not v['toast'], 15); see(name); a.click(ITEM, name=name); a.click(ITEM, name=name, right=True); a.click(M_ITEM, name='Make smaller...'); return a.wait(lambda v: not v['busy'] and (v['ask'] == SLIM or v['toast']))
def go(name, least=False): ask(name); a.click(ALT) if least else a.key(13); settled(); return a.state()['toast']
def noise(w, h, n, grey=False):
    r = random.Random(n); s = Image.frombytes('L', (w // 6, h // 6), r.randbytes((w // 6) * (h // 6))).resize((w, h), Image.BICUBIC); im = Image.merge('RGB', [s.point(lambda v, k=r.uniform(.5, 1): int(v * k)) for _ in 'rgb']); d = ImageDraw.Draw(im)
    for i in range(9): x, y = r.randrange(w), r.randrange(h); d.ellipse((x - w // 8, y - w // 8, x + w // 8, y + w // 8), fill=tuple(r.randrange(256) for _ in 'rgb'))
    return im.convert('L') if grey else im
def jpg(im, q=95): b = io.BytesIO(); im.save(b, 'JPEG', quality=q); return b.getvalue()
class Pdf:      # writes PDFs in different ways. table: the old kind of table, else packed objects and a packed table
    def __init__(s): s.o = {}; s.n = 0
    def add(s, head, data=None, n=None): s.n += n is None; k = n or s.n; s.o[k] = (head, data); return k
    def save(s, f, root, info, table=True, extra=''):
        out = bytearray(b'%PDF-1.6\n%\xff\xff\xff\xff\n'); at = {}; inside = {}
        if not table:
            small = [k for k, (h, d) in s.o.items() if d is None]; body = b''; head = ''
            for i, k in enumerate(small): head += f'{k} {len(body)} '; body += s.o[k][0].encode('latin-1') + b' '; inside[k] = i
            z = zlib.compress(head.encode() + body); s.n += 1; stm = s.n; s.o = {k: v for k, v in s.o.items() if k not in inside}; s.o[stm] = (f'<< /Type /ObjStm /N {len(small)} /First {len(head)} /Filter /FlateDecode /Length {len(z)} >>', z)
        for k, (h, d) in s.o.items(): at[k] = len(out); out += f'{k} 0 obj\n{h}\n'.encode('latin-1') + (b'stream\r\n' + d + b'\r\nendstream\n' if d is not None else b'') + b'endobj\n'
        start = len(out)
        if table: out += f'xref\n0 {s.n + 1}\n0000000000 65535 f \n'.encode() + b''.join(b'%010d 00000 n \n' % at[k] for k in range(1, s.n + 1)) + f'trailer\n<< /Size {s.n + 1} /Root {root} 0 R /Info {info} 0 R {extra}>>\n'.encode()
        else:
            s.n += 1; at[s.n] = start; rows = [b'\0\0\0\0\0\0\0\0'] + [(b'\2' + stm.to_bytes(5, 'big') + inside[k].to_bytes(2, 'big')) if k in inside else b'\1' + at[k].to_bytes(5, 'big') + b'\0\0' for k in range(1, s.n + 1)]; up = bytes(8); t = b''
            for r in rows: t += b'\2' + bytes((x - y) & 255 for x, y in zip(r, up)); up = r
            z = zlib.compress(t); out += f'{s.n} 0 obj\n<< /Type /XRef /W [1 5 2] /Size {s.n + 1} /Root {root} 0 R /Info {info} 0 R /Filter /FlateDecode /DecodeParms << /Predictor 12 /Columns 8 >> /Length {len(z)} {extra}>>\nstream\n'.encode() + z + b'\nendstream\nendobj\n'
        out += f'startxref\n{start}\n%%EOF\n'.encode(); f.parent.mkdir(parents=True, exist_ok=True); f.write_bytes(out)
def book(f, table=True, pages=5, extra='', big=(2000, 2900)):
    p = Pdf(); font = p.add('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>'); tree = p.add('x'); kids = []
    for i in range(pages):
        w, h = big; kind = i % 5; q = noise(w, h, i, kind == 1); size = f'/Type /XObject /Subtype /Image /Width {w} /Height {h} /BitsPerComponent 8'
        if kind == 0: d = jpg(q); im = p.add(f'<< {size} /ColorSpace /DeviceRGB /Filter /DCTDecode /Length {len(d)} >>', d)
        elif kind == 1: d = jpg(q); n = p.add(str(len(d))); im = p.add(f'<< {size} /ColorSpace /DeviceGray /Filter [/DCTDecode] /Length {n} 0 R >>', d)
        elif kind == 2: raw = q.tobytes(); d = zlib.compress(b''.join(b'\0' + raw[y * w * 3:(y + 1) * w * 3] for y in range(h)), 1); im = p.add(f'<< {size} /ColorSpace /DeviceRGB /Filter /FlateDecode /DecodeParms << /Predictor 15 /Colors 3 /Columns {w} >> /Length {len(d)} >>', d)
        elif kind == 3: m = q.quantize(200); pal = bytes(m.getpalette()[:600]).hex(); d = zlib.compress(m.tobytes(), 1); mask = p.add(f'<< {size} /ColorSpace /DeviceGray /Filter /FlateDecode /Length %d >>' % len(z := zlib.compress(bytes([255]) * (w * h))), z); im = p.add(f'<< {size} /ColorSpace [/Indexed /DeviceRGB 199 <{pal}>] /SMask {mask} 0 R /Filter /FlateDecode /Length {len(d)} >>', d)
        else: d = zlib.compress(jpg(q)); im = p.add(f'<< {size} /ColorSpace /DeviceRGB /Filter [/FlateDecode /DCTDecode] /Length {len(d)} >>', d)
        c = f'q 400 0 0 580 100 150 cm /Im Do Q BT /F1 24 Tf 60 60 Td (Words \\(kept\\) on page {i + 1}) Tj ET'.encode(); t = p.add(f'<< /Length {len(c)} >>', c); kids.append(p.add(f'<< /Type /Page /Parent {tree} 0 R /MediaBox [0 0 600 800] /Resources << /XObject << /Im {im} 0 R >> /Font << /F1 {font} 0 R >> >> /Contents {t} 0 R >>'))
    p.o[tree] = (f"<< /Type /Pages /Count {pages} /Kids [{' '.join(f'{k} 0 R' for k in kids)}] >>", None); root = p.add(f'<< /Type /Catalog /Pages {tree} 0 R >>'); info = p.add('<< /Title (Made up \\(1\\)) /Keywords (rating:explicit, x) >>'); p.save(f, root, info, table, extra)
def text(f): return re.sub(r'\s+', ' ', sh(TOTEXT, f, '-').stdout.decode('utf-8', 'replace')).strip()
def pictures(f):      # found by this test's own reading: number of the object, its dictionary, the picture
    b = f.read_bytes(); start = int(re.search(rb'startxref\s+(\d+)\s+%%EOF\s*$', b)[1]); at = {}
    if b[start:start + 4] == b'xref': rows = b[start:].split(b'\n'); at = {i - 2: int(l[:10]) for i, l in enumerate(rows[2:], 2) if re.fullmatch(rb'\d{10} \d{5} n ', l)}
    else: d = re.compile(rb'\d+ 0 obj\s*<<(.*?)>>\s*stream\r?\n', re.S).match(b, start); t = b[d.end():]; at = {k: int.from_bytes(t[k * 8 + 1:k * 8 + 6], 'big') for k in range(int(re.search(rb'/Size (\d+)', d[1])[1])) if t[k * 8] == 1}
    out = []
    for k, p in at.items():
        assert re.match(rb'%d 0 obj' % k, b[p:p + 20]), (k, b[p:p + 20]); m = re.compile(rb'\d+ 0 obj\s*<<(.*?)>>\s*stream\r?\n', re.S).match(b, p)
        if m and b'endobj' not in m[1] and b'/Subtype /Image' in m[1]: n = int(re.search(rb'/Length (\d+)', m[1])[1]); assert b[m.end() + n:m.end() + n + 10].strip().startswith(b'endstream'), k; out.append((k, m[1], b[m.end():m.end() + n]))
    return out
def pages(f): r = []; [r.append((h, Image.open(io.BytesIO(d)))) for _, h, d in sorted(pictures(f), key=lambda q: q[0]) if b'/DCTDecode' in h and b'/FlateDecode' not in h]; return r
def off(x, y): return sum(ImageStat.Stat(ImageChops.difference(x, y)).mean) / 3
MENU = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0flags.txt\0/tmp/lock_open\0'
for d in ('cubegm', 'retroarch/menu', 'Music', 'Movies', 'Books'): (K / d).mkdir(parents=True)
U.mkdir(); (K / 'retroarch/menu/front').write_bytes(MENU); (K / 'retroarch/menu/media').write_bytes(b'x%.*s.jpg\0'); F = K / 'retroarch/menu/flags.txt'; OLD = time.time() - 9e6
if PART in ('songs', 'upload'): art = D / 'art.jpg'; noise(700, 700, 3).save(art)
def song(f, sec, *x, pic=False): f.parent.mkdir(parents=True, exist_ok=True); ff('-f', 'lavfi', '-i', f'anoisesrc=d={sec}:c=pink:a=.3:r=44100', *(('-i', art, '-map', 0, '-map', 1, '-c:v', 'copy', '-disposition:v', 'attached_pic') if pic else ()), '-ac', 2, '-metadata', 'title=Tïtle', '-metadata', 'artist=Nobody', '-metadata', 'album=None', *x, f); os.utime(f, (OLD, OLD)); return f
def film(f, size, sec, rate, *x): f.parent.mkdir(parents=True, exist_ok=True); ff('-f', 'lavfi', '-i', f'testsrc2=s={size}:r=25:d={sec}', '-f', 'lavfi', '-i', f'sine=f=300:d={sec}', '-vf', 'noise=alls=30:allf=t', '-c:v', 'libx264', '-preset', 'ultrafast', '-pix_fmt', 'yuv420p', '-b:v', rate, '-minrate', rate, '-maxrate', rate, '-bufsize', rate, '-c:a', 'aac', *x, f); os.utime(f, (OLD, OLD)); return f
if PART == 'songs':
    M = K / 'Music'; song(M / 'Big.flac', 60, pic=True); song(M / 'Wide.mp3', 60, '-b:a', '320k', '-metadata', 'TIT3=More', pic=True); song(M / 'Little.mp3', 60, '-b:a', '96k'); song(M / 'Plain.wav', 40); song(M / 'Clash.wav', 5); song(M / 'Clash.mp3', 5, '-b:a', '64k'); (M / 'Broken.flac').write_bytes(os.urandom(300000)); song(M / 'Tall.wav', 40, '-ar', '96000'); F.write_bytes('2\tMusic/Big.flac\n'.encode()); s0 = {f.name: f.stat().st_size for f in M.iterdir()}
    a = App(K, D / 'out', (1120, 900)); settled(); a.click(GO, 1); time.sleep(.5); v = ask('Big'); time.sleep(.3); a.shot('ask.png'); ok('asks first', v['ask'] == SLIM and v['title'] == 'Make this song smaller?' and (M / 'Big.flac').exists(), v['title']); a.key(27); settled(); ok('cancel changes nothing', {f.name: f.stat().st_size for f in M.iterdir()} == s0)
    t = go('Big'); n = M / 'Big.mp3'; p = probe(n) if n.exists() else {}; ok('a FLAC becomes an MP3', n.exists() and not (M / 'Big.flac').exists() and n.stat().st_size < 1.3e6 and abs(long_(n) - 60) < .5 and t.startswith('Made smaller: '), (t, list(M.iterdir()))); tags = {k.lower(): x for k, x in p['format'].get('tags', {}).items()}; ok('with its names', tags.get('title') == 'Tïtle' and tags.get('artist') == 'Nobody' and tags.get('album') == 'None', tags); ok('and its picture', (M / 'Big.jpg').exists() and Image.open(M / 'Big.jpg').size == (300, 300)); ok('still for the same people', F.read_text('utf-8') == '2\tMusic/Big.mp3\n', F.read_text('utf-8')); ok('keeps its date', abs(n.stat().st_mtime - OLD) < 3, n.stat().st_mtime - OLD)
    t = go('Wide', True); n = M / 'Wide.mp3'; ok('smallest', int(probe(n)['streams'][0]['bit_rate']) == 112000 and abs(long_(n) - 60) < .5 and (M / 'Wide.jpg').exists() and {k.lower(): x for k, x in probe(n)['format'].get('tags', {}).items()}.get('title') == 'Tïtle' and probe(n)['format']['tags'].get('TIT3') == 'More', (probe(n)['format'], (M / 'Wide.jpg').exists(), t, probe(n)['streams'][0]['bit_rate'])); b = n.read_bytes(); t = ask('Wide'); ok('not twice', t['toast'] == 'This is small already.' or t['ask'] == SLIM, t['toast']); (a.key(13), settled()) if t['ask'] else 0; ok('and the file stays', n.read_bytes() == b, a.state()['toast'])
    v = ask('Little'); ok('a small one is left alone', v['toast'] == 'This is small already.' and (M / 'Little.mp3').stat().st_size == s0['Little.mp3'], v['toast'])
    [f.unlink() for f in M.glob('Clash.mp3')]; song(M / 'Clash.mp3', 5, '-b:a', '64k'); a.cmd('look'); settled(); a.key(27); a.wait(lambda v: not v['toast'], 15); a.type('Clash'); time.sleep(.4); i = [z for z in a.state()['zones'] if z[0] == ITEM and z[2] == 'Clash']; ok('finds both', len(i) == 2, i)
    for z in i:      # two rows with the same name: the WAV is the one that asks
        a.click(ITEM, z[1]); a.click(ITEM, z[1], right=True); a.click(M_ITEM, name='Make smaller...'); v = a.wait(lambda v: not v['busy'] and (v['ask'] == SLIM or v['toast']))
        if v['ask'] == SLIM: break
        a.wait(lambda v: not v['toast'], 15)
    a.key(13); settled(); a.key(27); a.key(27); ok('never over another file', (M / 'Clash.wav').exists() and (M / 'Clash.mp3').stat().st_size == s0['Clash.mp3'] and 'already a file' in a.state()['toast'], a.state()['toast'])
    t = go('Broken'); ok('a broken one stays', (M / 'Broken.flac').stat().st_size == 300000 and 'Not made smaller' in t, t)
    a.key(27); a.wait(lambda v: not v['toast'], 15); a.key(36); time.sleep(.7); order = [x for x in a.state()['names'] if x in ('Tall', 'Little', 'Broken', 'Plain')]; [(see(x), a.click(ITEM, name=x, ctrl=i > 0)) for i, x in enumerate(order)]; a.click(ITEM, name=order[-1], right=True); a.click(M_ITEM, name='Make smaller...'); a.wait(lambda v: v['ask'] == SLIM); time.sleep(.2); a.shot('several.png'); a.key(13); settled(); t = a.state()['toast']; a.shot('done.png'); ok('several, with one small and one broken', t.startswith('2 songs made smaller: ') and '1 was small already.' in t and '1 stayed as it was' in t and probe(M / 'Tall.mp3')['streams'][0]['sample_rate'] == '48000' and not (M / 'Plain.wav').exists(), t)
if PART == 'films':
    M = K / 'Movies'; film(M / 'Large.mkv', '1280x720', 24, '9M'); (M / 'Large.srt').write_text('1\n00:00:01,000 --> 00:00:03,000\nHello\n'); film(M / 'Fat.mp4', '640x360', 16, '4M'); film(M / 'Fine.mp4', '320x240', 12, '150k'); film(M / 'Stop.mp4', '1280x720', 30, '9M'); s0 = {f.name: f.stat().st_size for f in M.iterdir()}
    a = App(K, D / 'out', (1120, 900)); settled(); a.click(GO, 2); time.sleep(.5); v = ask('Large'); time.sleep(.3); a.shot('ask.png'); a.key(13); settled(); t = a.state()['toast']; n = M / 'Large.mp4'; s = {x['codec_type']: x for x in probe(n)['streams']}; ok('fits the screen', (s['video']['width'], s['video']['height'], s['video']['codec_name']) == (854, 480, 'h264') and abs(long_(n) - 24) < .5 and not (M / 'Large.mkv').exists() and n.stat().st_size < s0['Large.mkv'] / 3, (t, n.stat().st_size)); ok('its subtitles still belong to it', (M / 'Large.srt').exists()); ok('keeps its date', abs(n.stat().st_mtime - OLD) < 3)
    t = go('Fat', True); n = M / 'Fat.mp4'; ok('smallest, same name', n.stat().st_size < 1.9e6 and abs(long_(n) - 16) < .5 and probe(n)['streams'][0]['width'] == 640, (t, n.stat().st_size)); v = ask('Fine'); ok('a small one is left alone', v['toast'] == 'This is small already.', v['toast'])
    a.cmd('slow 300'); ask('Stop'); a.key(13); a.wait(lambda v: v['busy']); time.sleep(1); a.click(STOP); a.cmd('slow 0'); settled(); ok('stop leaves the film as it was', (M / 'Stop.mp4').stat().st_size == s0['Stop.mp4'] and 'Stopped' in a.state()['toast'], a.state()['toast'])
if PART == 'books':
    M = K / 'Books'; book(M / 'Table.pdf'); book(M / 'Packed.pdf', False); book(M / 'Tiny.pdf', pages=2, big=(300, 400)); book(M / 'Locked.pdf', extra='/Encrypt << /Filter /Standard /V 1 /R 2 /O (x) /U (x) /P -4 >> ', pages=1); (M / 'Odd.pdf').write_bytes((M / 'Table.pdf').read_bytes()[:-400] + b'startxref\n77\n%%EOF'); (M / 'Text.txt').write_text('x' * 9999)
    x = '<html><body><p>Words stay.</p><img src="a.jpg"/><img src="b.png"/></body></html>'
    with zipfile.ZipFile(M / 'Tale.epub', 'w') as z:
        z.writestr('mimetype', 'application/epub+zip'); q = zipfile.ZIP_DEFLATED; z.writestr('META-INF/container.xml', '<container><rootfiles><rootfile full-path="O/c.opf" media-type="application/oebps-package+xml"/></rootfiles></container>', q); z.writestr('O/c.opf', '<package><metadata><dc:title>Tale</dc:title></metadata><manifest><item id="t" href="t é.xhtml" media-type="application/xhtml+xml"/><item id="a" href="a.jpg" media-type="image/jpeg"/><item id="b" href="b.png" media-type="image/png"/></manifest><spine><itemref idref="t"/></spine></package>', q); z.writestr('O/t é.xhtml', x * 40, q); z.writestr('O/a.jpg', jpg(noise(2600, 2000, 5)), q); b = io.BytesIO(); noise(3000, 1900, 6).save(b, 'PNG'); z.writestr('O/b.png', b.getvalue()); z.writestr('O/small.jpg', jpg(noise(200, 200, 7)))
    for f in M.iterdir(): os.utime(f, (OLD, OLD))
    keep = {f.name: f.read_bytes() for f in M.iterdir()}; [shutil.copy(M / f, D / f) for f in ('Table.pdf', 'Packed.pdf')]; a = App(K, D / 'out', (1120, 900)); settled(); a.click(GO, 3); time.sleep(.8); lev = dict(zip(a.state()['names'], a.state()['levels'])); v = ask('Table'); time.sleep(.3); a.shot('ask.png'); a.key(27); settled()
    for name, least in (('Table', False), ('Packed', True)):
        t = go(name, least); f, was = M / f'{name}.pdf', D / f'{name}.pdf'; ok(f'{name}: much smaller', f.stat().st_size < was.stat().st_size * .4 and t.startswith('Made smaller'), (t, was.stat().st_size, f.stat().st_size)); ok(f'{name}: same words', text(f) == text(was) and 'Words (kept) on page 5' in text(f), text(f)); q = pages(f); w = 1280 if not least else 860; e = [round(off(i.convert('RGB').resize((250, 362)), noise(2000, 2900, n, n == 1).convert('RGB').resize((250, 362))), 1) for n, (h, i) in enumerate(q)]; ok(f'{name}: all five pictures, the right size and look', len(q) == 5 and max(e) < 6 and all(i.size[0] == w and b'/Width %d ' % w in h for h, i in q) and q[1][1].mode == 'L', (e, [(i.size, i.mode) for _, i in q])); ok(f'{name}: title and rating stay', b'rating:explicit' in f.read_bytes() or name == 'Packed', ''); ok(f'{name}: nothing complains', not sh(TOTEXT, f, '-').stderr, sh(TOTEXT, f, '-').stderr)
    now = dict(zip(a.state()['names'], a.state()['levels'])); ok('the same people may open them', now == lev, (now, lev)); s = M / 'Table.pdf'; b = s.read_bytes(); t = go('Table'); ok('not twice', s.read_bytes() == b and 'small already' in t, t)
    for name, say in (('Locked', 'it is locked'), ('Odd', 'unusual')): t = go(name); ok(f'{name} stays as it is', (M / f'{name}.pdf').read_bytes() == keep[f'{name}.pdf'] and say in t, t)
    t = go('Tale'); z = zipfile.ZipFile(M / 'Tale.epub'); o = zipfile.ZipFile(io.BytesIO(keep['Tale.epub'])); ok('an EPUB too', (M / 'Tale.epub').stat().st_size < len(keep['Tale.epub']) * .5 and z.testzip() is None and z.namelist() == o.namelist() and z.namelist()[0] == 'mimetype', (t, z.namelist())); ok('only its pictures', all(z.read(n) == o.read(n) for n in z.namelist() if not n.endswith(('.jpg', '.png'))) and Image.open(z.open('O/a.jpg')).size == (1792, 1378) and Image.open(z.open('O/b.png')).format == 'PNG', (Image.open(z.open('O/a.jpg')).size, Image.open(z.open('O/b.png')).size)); v = ask('Text'); ok('a text cannot', 'Only PDF and EPUB' in v['toast'], v['toast'])
if PART == 'upload':
    song(U / 'Long.flac', 110, pic=True); song(U / 'Short.flac', 20); book(U / 'Heavy.pdf', pages=10, big=(2600, 3600)); a = App(K, D / 'out', (1120, 900)); settled(); a.drop(U / 'Long.flac'); a.wait(lambda v: v['ask'] == SIZE); time.sleep(.2); a.shot('ask.png'); v = a.state(); ok('offers it for a big song', v['note'] == '1 song' and 'Smaller: about' in v['wrong'], v['wrong']); a.key(13); a.wait(lambda v: v['ask'] == COVER); a.key(13); settled(); n = K / 'Music/Long.mp3'; ok('smaller on the card, with its picture', n.exists() and n.stat().st_size < 2.6e6 and (K / 'Music/Long.jpg').exists() and (U / 'Long.flac').exists(), a.state()['toast'])
    a.drop(U / 'Long.flac'); settled(); ok('knows it again', 'Already' in a.state()['toast'], (a.state()['ask'], a.state()['toast'])); a.drop(U / 'Short.flac'); a.wait(lambda v: v['ask']); ok('no such question for a small one', a.state()['ask'] == COVER); a.key(27); settled(); size = (U / 'Heavy.pdf').stat().st_size; a.drop(U / 'Heavy.pdf'); a.wait(lambda v: v['ask'] == SIZE); ok('and for a big book', a.state()['note'] == '1 book', a.state()['note']); a.key(13); settled(); f = K / 'Books/Heavy.pdf'; ok('smaller, same words', f.exists() and f.stat().st_size < size * .4 and text(f) == text(U / 'Heavy.pdf'), (size, a.state()['toast']))
    a.key(27); f.unlink(); a.cmd('look'); settled(); a.drop(U / 'Heavy.pdf'); a.wait(lambda v: v['ask'] == SIZE); a.click(ALT); settled(); ok('or as it is', f.read_bytes() == (U / 'Heavy.pdf').read_bytes())
ok('nothing left behind', not [f for f in K.rglob('*') if f.suffix in ('.new', '.part')]); ok('closes cleanly', a.close() == 0); print('failed:', bad)

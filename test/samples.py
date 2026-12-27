"""samples.py OUT: made-up photos, screenshots, songs and books for the media tests"""
import colorsys, math, os, random, subprocess, sys, zipfile
from PIL import Image, ImageDraw, ImageFont, ImageFilter
O = sys.argv[1] + '/'; random.seed(4); FF = 'C:/ffmpeg/bin/ffmpeg.exe'
def land(w, h, hue, n):
    im = Image.new('RGB', (w, h)); d = ImageDraw.Draw(im)
    for y in range(h): d.line([(0, y), (w, y)], fill=tuple(int(c * 255) for c in colorsys.hsv_to_rgb((hue + y / h * .12) % 1, .55 - .3 * y / h, .55 + .45 * y / h)))
    s = min(w, h); d.ellipse([w * .68, h * .15, w * .68 + s * .16, h * .15 + s * .16], fill=(255, 246, 214))
    for k in range(4):
        pts = [(0, h)] + [(x, h * (.5 + .12 * k) + math.sin(x / w * (5 + k * 3) + k * 2 + n) * h * .07) for x in range(0, w + 1, max(1, w // 200))] + [(w, h)]
        d.polygon(pts, fill=tuple(int(c * 255) for c in colorsys.hsv_to_rgb((hue + .45) % 1, .5, .5 - k * .11)))
    f = ImageFont.truetype('port/media/fonts/DejaVuSans-Bold.ttf', s // 12); d.text((s * .05, s * .05), f'{n}  {w}x{h}', font=f, fill='white'); return im
land(4000, 3000, .55, 1).save(O + 'Photos/Bay.jpg', quality=90); land(1600, 1200, .05, 2).save(O + 'Photos/Holiday/Dunes.jpg', progressive=True)
e = Image.Exif(); e[0x0112] = 6; land(2400, 1800, .8, 3).save(O + 'Photos/Holiday/Turned (sky must be on the right side of the phone).jpg', exif=e)
land(900, 1600, .33, 4).save(O + 'Photos/Tall.png'); a = land(500, 500, .1, 5).convert('RGBA'); a.putalpha(Image.new('L', a.size, 0)); m = Image.new('L', a.size); ImageDraw.Draw(m).ellipse([20, 20, 480, 480], fill=255); a.putalpha(m); a.save(O + 'Photos/Round.png'); land(300, 200, .9, 6).quantize(64).save(O + 'Photos/Small.gif'); land(640, 480, .6, 7).convert('L').save(O + 'Photos/Grey.jpg'); land(640, 480, .2, 8).save(O + 'Photos/Old.bmp'); land(800, 600, .4, 9).convert('CMYK').save(O + 'Photos/Print.jpg'); open(O + 'Photos/Broken.jpg', 'wb').write(b'\xff\xd8\xff\xe0' + bytes(900)); land(3000, 2000, .7, 10).save(O + 'Photos/Cut.jpg'); b = open(O + 'Photos/Cut.jpg', 'rb').read(); open(O + 'Photos/Cut.jpg', 'wb').write(b[:len(b) // 2])
for i in range(6): land(854, 480, i / 6, 20 + i).save(O + f'shots/Night Ferry 2026-12-2{i} 18.3{i}.05.png')
land(700, 700, .62, 0).save(O + 'cover.jpg')
def song(name, f, sec, tags, *x):
    c = [FF, '-v', 'error', '-y', '-f', 'lavfi', '-i', f"aevalsrc='0.25*sin(2*PI*{f}*t)*(0.6+0.4*sin(2*PI*2*t))+0.12*sin(2*PI*{f*1.5}*t)|0.25*sin(2*PI*{f*1.25}*t)*(0.6+0.4*sin(2*PI*3*t))+0.1*sin(2*PI*{f*2}*t)':s=44100:d={sec}"]
    cov = 'cover' in x; c += ['-i', O + 'cover.jpg', '-map', '0', '-map', '1', '-c:v', 'copy', '-disposition:v', 'attached_pic'] if cov else []
    for k, v in tags.items(): c += ['-metadata', f'{k}={v}']
    subprocess.run(c + [a for a in x if a != 'cover'] + [O + 'Music/' + name], check=True)
T = lambda t, n: dict(title=t, artist='The Made Ups', album='Test Tones', track=n)
song('Album/01 Harbour.mp3', 220, 200, T('Harbour Lights', 1), 'cover', '-b:a', '192k'); song('Album/02 Tram.flac', 330, 95, T('Midnight Tram – déjà vu', 2), 'cover'); song('Album/03 Ferry.ogg', 262, 61, T('Night Ferry', 3), '-c:a', 'libvorbis'); song('Album/04 Kiln.m4a', 294, 40, T('Old Kiln', 4), 'cover', '-c:a', 'aac'); song('Plain.wav', 440, 20, {}, '-ar', '48000'); song('Mono low.mp3', 196, 30, {}, '-ac', '1', '-ar', '22050'); open(O + 'Music/Broken.mp3', 'wb').write(bytes(5000))
W = 'harbour lantern river quiet evening copper garden window signal paper morning kingdom little under across because sometimes through letter winter'.split()
def para(n=60): 
    s = [random.choice(W) for _ in range(n)]; s[0] = s[0].capitalize(); return ' '.join(s) + '.'
ch = [(f'Chapter {i}: The {random.choice(W).capitalize()}', ''.join(f'<p>{para(random.randint(20, 110))}</p>' for _ in range(14))) for i in range(1, 13)]
with zipfile.ZipFile(O + 'Books/The Lighthouse Keeper.epub', 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('mimetype', 'application/epub+zip', zipfile.ZIP_STORED); z.writestr('META-INF/container.xml', '<?xml version="1.0"?><container xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
    z.writestr('OEBPS/content.opf', '<package xmlns="http://www.idpf.org/2007/opf"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>The Lighthouse Keeper</dc:title></metadata><manifest>' + ''.join(f'<item id="c{i}" href="text/c%20{i}.xhtml" media-type="application/xhtml+xml"/>' for i in range(12)) + '<item id="p" href="img/cover.jpg" media-type="image/jpeg"/></manifest><spine>' + ''.join(f'<itemref idref="c{i}"/>' for i in range(12)) + '</spine></package>')
    for i, (t, b) in enumerate(ch): z.writestr(f'OEBPS/text/c {i}.xhtml', f'<?xml version="1.0"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>x</title><style>p{{margin:0}}</style></head><body>{"<img src=%s../img/cover.jpg%s/>" % (chr(34), chr(34)) if not i else ""}<h1>{t}</h1><p>It was <b>very bold</b>, <i>rather slanted</i>, &ldquo;quoted&rdquo; &amp; caf&eacute;&#8212;done. &#x416;&#x443;&#x43A;.</p>{b}<ul><li>First point of a list that is long enough to be wrapped over to a second line of the page</li><li>Second</li></ul><blockquote>A line set apart.</blockquote><pre>for i in range(3):\n    print(i)</pre></body></html>')
    z.write(O + 'cover.jpg', 'OEBPS/img/cover.jpg')
open(O + 'Books/Notes.txt', 'w', encoding='cp1252').write('Notes\n\n' + '\n\n'.join(para(70) + ' Café déjà vu.' for _ in range(60)))
open(O + 'Books/Wrapped.txt', 'w', encoding='utf8').write('\r\n'.join('\r\n'.join([' '.join(random.choice(W) for _ in range(9)) for _ in range(8)] + ['']) for _ in range(40)))
open(O + 'Books/Readme.md', 'w', encoding='utf8').write('# Readme\n\nSome *slanted* and **bold** words.\n\n## Second part\n\n- one\n- two\n\n' + para(80))
open(O + 'Books/Tale.fb2', 'w', encoding='utf8').write('<?xml version="1.0" encoding="utf-8"?><FictionBook><description><title-info><book-title>Tale</book-title></title-info></description><body><section><title><p>One</p></title>' + ''.join(f'<p>{para(80)}</p>' for _ in range(9)) + '</section><section><title><p>Two</p></title><p>' + para(200) + '</p></section></body></FictionBook>')
open(O + 'Books/Empty.epub', 'wb').write(b'PK\x05\x06' + bytes(18))
rows = ''.join(f'<tr><td>{i}</td><td>{para(4)}</td><td style="background:hsl({i*30},70%,80%)">{i*i}</td></tr>' for i in range(1, 12))
open(O + 'page.html', 'w', encoding='utf8').write(f'''<html><head><title>Printed sheet</title><style>body{{font-family:Georgia;font-size:11pt}} h1{{font-family:Arial;color:#2255aa}} .c{{columns:2}} .g{{height:90px;background:linear-gradient(90deg,#f80,#08f);border-radius:20px;color:white;font:bold 30px Segoe UI;padding:20px}} td{{border:1px solid #999;padding:4px}} .d{{border:3px dashed #a33;padding:8px;opacity:.6}}</style></head><body><h1>Printed by a browser</h1><div class=g>Gradient box</div><p class=c>{para(170)}</p><img src="cover.jpg" width=260><img src="Photos/Round.png" width=200><table>{rows}</table><p class=d>Dashed, see-through. <i>Slanted</i> <b>bold</b> <code>code()</code> Ωλπ → ✓ Жук</p>''' + ''.join(f'<h2 style="page-break-before:always">Part {i}</h2><p>{para(300)}</p><svg width=300 height=150><circle cx=70 cy=70 r=60 fill="#c44"/><path d="M150 20 C 200 120 260 -30 290 130" stroke="#393" stroke-width=9 fill=none stroke-linecap=round /></svg>' for i in range(1, 8)) + '</body></html>')

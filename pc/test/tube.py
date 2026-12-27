"""tube.py songs|films|errors|tools|vpn|real LINK : the YouTube source, with the real yt-dlp against a pretend YouTube on this PC.
real: a song and its video from YouTube itself, onto a made-up card.
Needs yt-dlp.exe and deno.zip (deno-x86_64-pc-windows-msvc.zip) from their own releases in build/tube"""
import sys, shutil, subprocess, time, os, json, zipfile, hashlib, http.server, threading, re, io
from pathlib import Path
from PIL import Image, ImageDraw
sys.path.insert(0, str(Path(__file__).parent)); import drive; from drive import *
sys.stdout.reconfigure(encoding='utf-8'); P = Path(__file__).resolve().parents[2]; PART = (sys.argv[1:] or ['songs'])[0]; T = P / 'build/tube'; D = P / f"build/pc/try-tube-{PART}{sys.argv[2][-6:] if PART == 'real' else ''}"; shutil.rmtree(D, ignore_errors=True); K, W_, X = D / 'card', D / 'web', D / 'tools'; bad = 0; TUBE, AGE, SOURCE, ALT = 13, 8, 24, 25
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', n, str(x)[:700] if not v else '', flush=True)
def sh(*a): return subprocess.run([str(x) for x in a], capture_output=True)
def ff(*a): r = sh(r'C:\ffmpeg\bin\ffmpeg.exe', '-v', 'error', '-y', *a); assert not r.returncode, r.stderr
def probe(f): return json.loads(sh(r'C:\ffmpeg\bin\ffprobe.exe', '-v', 'error', '-count_packets', '-show_streams', '-show_format', '-of', 'json', f).stdout)
MENU = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0flags.txt\0/tmp/lock_open\0'
for d in ('cubegm', 'retroarch/menu', 'Music', 'Movies', 'Books'): (K / d).mkdir(parents=True)
W_.mkdir(); (K / 'retroarch/menu/front').write_bytes(MENU); (K / 'retroarch/menu/media').write_bytes(b'x%.*s.jpg\0'); SEC = 20
G = ['-movflags', '+dash+frag_keyframe+empty_moov+default_base_moof', '-f', 'mp4']      # as YouTube sends them: in fragments, picture and sound apart
if PART in ('songs', 'films', 'errors'):
    ff('-f', 'lavfi', '-i', f'sine=f=440:d={SEC}', '-ac', 2, '-c:a', 'aac', '-b:a', '128k', '-frag_duration', 2000000, *G, W_ / '140.m4a'); ff('-f', 'lavfi', '-i', f'sine=f=880:d={SEC}', '-ac', 2, '-c:a', 'aac', '-b:a', '128k', *G, W_ / '140-1.m4a'); (W_ / 'wrong.bin').write_bytes(b'this must never be fetched' * 999)
if PART in ('films', 'errors'):
    for n, s in {'135': '854x480', '134': '640x360'}.items(): ff('-f', 'lavfi', '-i', f'testsrc2=s={s}:r=30:d={SEC}', '-c:v', 'libx264', '-profile:v', 'main', '-bf', 2, '-g', 60, '-pix_fmt', 'yuv420p', '-b:v', '900k', '-movflags', '+dash+frag_keyframe+delay_moov+default_base_moof', '-f', 'mp4', W_ / f'{n}.mp4')      # with an edit list, like the real ones
    ff('-i', W_ / '134.mp4', '-i', W_ / '140.m4a', '-c', 'copy', '-movflags', '+faststart', W_ / '18.mp4')
RED, BLUE = (220, 30, 30), (20, 40, 200)
def thumb(n, w, h, pic):      # a square picture in the middle of a wide one, black bars when the file is 4:3
    q = Image.new('RGB', (w, h)); a = h if w * 9 == h * 16 else w * 9 // 16; y = (h - a) // 2; d = ImageDraw.Draw(q); d.rectangle((0, y, w, y + a - 1), fill=BLUE); d.rectangle(((w - a) // 2, y, (w + a) // 2 - 1, y + a - 1), fill=RED) if pic else None; q.save(W_ / n, quality=95)
thumb('max.jpg', 1280, 720, 1); thumb('sd.jpg', 640, 480, 1); Image.new('RGB', (544, 544), (30, 200, 60)).save(W_ / 'square.jpg'); PICS = {'AAAAAAAAAAA/maxresdefault': 'max.jpg', 'BBBBBBBBBBB/sddefault': 'sd.jpg', 'EEEEEEEEEEE/hq720': 'max.jpg'}
def fmt(i, v='none', a='none', w=None, h=None, f=None, ext='mp4', **k): return dict(format_id=i, vcodec=v, acodec=a, width=w, height=h, ext=ext, url=f'http://{SITE}/file/{f or "wrong.bin"}', tbr=130 if v == 'none' else 900, protocol='https', filesize=(W_ / f).stat().st_size if f and (W_ / f).exists() else 5000000, fps=30 if w else None, **k)
def formats(): return [fmt('sb0', 'none', 'none', 48, 27, ext='mhtml'), fmt('139', a='mp4a.40.5', ext='m4a', language_preference=-1) | dict(tbr=48), fmt('140-1', a='mp4a.40.2', f='140-1.m4a', ext='m4a', language_preference=-1), fmt('140-drc', a='mp4a.40.2', ext='m4a', language_preference=10) | dict(tbr=131), fmt('140', a='mp4a.40.2', f='140.m4a', ext='m4a', language_preference=10), fmt('251', a='opus', ext='webm', language_preference=10) | dict(tbr=160), fmt('134', 'avc1.4d401e', w=640, h=360, f='134.mp4'), fmt('135', 'avc1.4d401f', w=854, h=480, f='135.mp4'), fmt('136', 'avc1.64001f', w=1280, h=720), fmt('244', 'vp9', w=854, h=480, ext='webm'), fmt('397', 'av01.0.04M.08', w=854, h=480), fmt('231', 'avc1.4D401E', w=854, h=480) | dict(tbr=1500, protocol='m3u8_native'), fmt('234', None, None) | dict(protocol='m3u8_native', width=None)]      # 231: the same in pieces, only when there is nothing else
def info(i):
    j = dict(id=i, title='Lepora - Take Control (Official Video)', channel='Some Channel', duration=SEC, formats=formats(), thumbnails=[dict(url='https://i.ytimg.com/vi/x/default.jpg', width=120, height=90)], live_status='not_live', age_limit=0)
    if i[0] == 'B': j |= dict(title='Ünïcode: "Söng" / 日本', track='Söng: One?', artists=['Änn', 'Bob'], album='Ålbum')
    if i[0] == 'C': j |= dict(title='Just talking', channel='Somebody - Topic', thumbnails=[dict(url='https://lh3.googleusercontent.com/abc=w544-h544', width=544, height=544)])
    if i[0] == 'D': j |= dict(title='Grown up', age_limit=18, formats=[fmt('18', 'avc1.42001E', 'mp4a.40.2', 640, 360, '18.mp4')])
    if i[0] == 'E': j |= dict(title='Short - Live (Audio) [HD]')
    if i[0] == 'F': return dict(error="Sign in to confirm you\u2019re not a bot. This helps protect our community. Use --cookies-from-browser or --cookies for the authentication. See https://x for more")
    if i[0] == 'G': return dict(error='Private video. Sign in if you have been granted access')
    if i[0] == 'H': j |= dict(live_status='is_live')
    if i[0] == 'I': j |= dict(formats=[fmt('244', 'vp9', w=854, h=480, ext='webm'), fmt('251', a='opus', ext='webm')])
    if i[0] == 'J': j |= dict(formats=[fmt('140', a='mp4a.40.2', f='gone.m4a', ext='m4a')])
    if i[0] == 'K': j |= dict(duration=500)
    if i[0] == 'L': return dict(error='Something quite new went wrong here. And more words that nobody needs')
    return j
SUM = lambda b: hashlib.sha256(b).hexdigest(); EXE, ZIP = (T / 'yt-dlp.exe').read_bytes(), (T / 'deno.zip').read_bytes(); web = {'exe': EXE, 'sum': SUM(EXE), 'zip': ZIP, 'zipsum': SUM(ZIP).upper()}; asked = []; slow = {'ms': 0}
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s):
        p = s.path; asked.append(p); b = None; Y = '/github.com/yt-dlp/yt-dlp/releases/latest/download/'; Z = '/github.com/denoland/deno/releases/latest/download/deno-x86_64-pc-windows-msvc.zip'
        if p == Y + 'SHA2-256SUMS': b = web['sum'] and f"{'1' * 64}  yt-dlp\n{web['sum']}  yt-dlp.exe\n{'2' * 64}  yt-dlp_x86.exe\n".encode()
        elif p == Y + 'yt-dlp.exe': b = web['exe']
        elif p == Z: b = web['zip']
        elif p == Z + '.sha256sum': b = f"\r\nAlgorithm : SHA256\r\nHash      : {web['zipsum']}\r\nPath      : C:\\a\\deno.zip\r\n".encode()
        elif p.startswith('/info?v='): b = json.dumps(info(p[8:])).encode()
        elif p.startswith('/i.ytimg.com/vi/'): f = PICS.get(p[16:-4]); b = f and (W_ / f).read_bytes()
        elif p.startswith('/lh3.googleusercontent.com/'): b = (W_ / 'square.jpg').read_bytes()
        elif p.startswith('/file/') and (W_ / p[6:]).exists(): b = (W_ / p[6:]).read_bytes()
        s.send_response(200 if b else 404); s.send_header('Content-Length', str(len(b or b''))); s.end_headers()
        try:
            for i in range(0, len(b or b''), 65536): s.wfile.write(b[i:i + 65536]); time.sleep(slow['ms'] / 1000) if p.startswith('/file/') else 0
        except OSError: pass
class S(http.server.ThreadingHTTPServer):
    def handle_error(s, *a): pass
srv = S(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start(); SITE = f'127.0.0.1:{srv.server_port}'
g = X / 'plugins/fake/yt_dlp_plugins/extractor'; g.mkdir(parents=True); (g / 'fake.py').write_text('''from yt_dlp.extractor.common import InfoExtractor
from yt_dlp.utils import ExtractorError
class FakeIE(InfoExtractor):
    _VALID_URL = r'http://127\\.0\\.0\\.1:\\d+/watch\\?v=(?P<id>[\\w-]{11})'
    def _real_extract(self, url):
        i = self._match_id(url); j = self._download_json(url.replace('/watch', '/info'), i)
        if 'error' in j: raise ExtractorError(j['error'], expected=True, video_id=i)
        return j
''')
def ready():      # both programs are there already
    with zipfile.ZipFile(T / 'deno.zip') as z: (T / 'deno.exe').exists() or z.extract('deno.exe', T)
    for n in ('yt-dlp.exe', 'deno.exe'): os.link(T / n, X / n)
    (X / 'yt-dlp.txt').write_text(web['sum'] + '\n')
def app():
    real = subprocess.Popen; drive.subprocess.Popen = lambda a, **q: real(a + ['--tube', '' if PART == 'real' else SITE, str(X)], **q); a = App(K, D / 'out', (1120, 740)); drive.subprocess.Popen = real; a.calm(); return a
def look(a, c, sec=60): a.key(27); a.wait(lambda v: not v['toast'], 15); a.cmd(f'link https://www.youtube.com/watch?v={c * 11}'); time.sleep(.2); return a.wait(lambda v: v['tube'] != 'looking', sec)
def done(a, sec=45): time.sleep(.3); a.calm(sec); time.sleep(.3); a.calm(sec); return a.state()['toast']
def names(d): return sorted(f.name for f in (K / d).iterdir())
def near(c, want): return all(abs(x - y) < 14 for x, y in zip(c, want))
def cover(f, want): q = Image.open(f).convert('RGB'); s = q.size[0] - 1; return q.size == (300, 300) and all(near(q.getpixel(c), want) for c in ((3, 3), (s - 3, 3), (3, s - 3), (s - 3, s - 3), (150, 150)))
if PART == 'songs':
    ready(); a = app(); a.click(GO, 1); time.sleep(.8); a.shot('music.png'); a.click(SOURCE, name='YouTube'); v = a.state(); ok('the button opens its window', v['ask'] == TUBE and v['title'] == 'Song from YouTube', v['title']); time.sleep(.2); a.shot('empty.png'); a.click(YES); ok('asks for a link', 'Paste the link' in a.state()['wrong']); a.type('https://www.youtube.com/playlist?list=PL123'); a.key(13); ok('not a playlist', 'playlist' in a.state()['wrong'], a.state()['wrong'])
    for c in ('https://evil.com/AAAAAAAAAAA', 'https://youtu.be/AAAAAAAAAAAA', 'notyoutu.be/AAAAAAAAAAA', '--exec x'): a.key(27); a.click(SOURCE, name='YouTube'); a.type(c); a.key(13); ok(f'not a link: {c}', 'not the link' in a.state()['wrong'], a.state()['wrong'])
    a.key(27); a.click(SOURCE, name='YouTube'); a.type('https://youtu.be/AAAAAAAAAAA?si=B4iY1OGhZpXHSlBF'); a.key(13); time.sleep(.6); a.shot('looking.png'); v = a.wait(lambda v: v['tube'] != 'looking', 60); f = v['tube'].split(' | '); ok('found: artist, title, length', f[:3] == ['Lepora', 'Take Control', str(SEC)] and v['wrong'] == '', (v['tube'], v['wrong'])); time.sleep(.3); a.shot('found.png')
    a.key(13); t = done(a); m = K / 'Music/Lepora - Take Control.mp3'; ok('the song is on the card', m.exists() and t.startswith('1 song added'), (t, names('Music'))); p = probe(m); s = p['streams'][0]; g = {k.lower(): x for k, x in p['format']['tags'].items()}; ok('an MP3 as long as it was', s['codec_name'] == 'mp3' and abs(float(p['format']['duration']) - SEC) < .5 and s['channels'] == 2 and int(s['bit_rate']) == 192000, s); ok('with its names', g.get('title') == 'Take Control' and g.get('artist') == 'Lepora', g); ok('its picture: the square in the middle', cover(K / 'Music/Lepora - Take Control.jpg', RED)); ok('the original voices, nothing else fetched', '/file/140.m4a' in asked and not [x for x in asked if 'wrong' in x or '140-1' in x or x.startswith('/file/13')], [x for x in asked if x.startswith('/file')])
    time.sleep(1.5); a.shot('after.png'); v = look(a, 'A'); time.sleep(.2); a.shot('again.png'); a.key(27); v = look(a, 'B'); a.key(13); t = done(a); m = K / 'Music/Änn, Bob - Söng- One.mp3'; ok('odd letters', m.exists(), (t, names('Music'))); g = {k.lower(): x for k, x in probe(m)['format']['tags'].items()}; ok('artist, title and album from YouTube', (g.get('title'), g.get('artist'), g.get('album')) == ('Söng: One?', 'Änn, Bob', 'Ålbum'), g); ok('black bars cut away', cover(m.with_suffix('.jpg'), RED))
    look(a, 'C'); a.key(13); done(a); ok('a square picture is taken as it is', cover(K / 'Music/Somebody - Just talking.jpg', (30, 200, 60)), names('Music')); v = look(a, 'E'); ok('extra words left out', v['tube'].startswith('Short | Live | '), v['tube']); a.key(27)
    (K / 'retroarch/menu/media').write_bytes(b'x'); a.cmd('look'); a.calm(); look(a, 'E'); a.key(13); done(a); ff('-i', K / 'Music/Short - Live.mp3', '-map', '0:v', '-c', 'copy', D / 'inside.jpg'); ok('an older console gets the picture inside the song', cover(D / 'inside.jpg', RED) and not (K / 'Music/Short - Live.jpg').exists())
if PART == 'films':
    ready(); a = app(); a.click(GO, 2); time.sleep(.8); a.shot('movies.png'); a.click(SOURCE, name='YouTube'); ok('its own title', a.state()['title'] == 'Video from YouTube'); v = look(a, 'A'); time.sleep(.2); a.shot('found.png'); a.key(13); t = done(a); m = K / 'Movies/Lepora - Take Control (Official Video).mp4'; ok('the video is on the card', m.exists() and t.startswith('1 video added'), (t, names('Movies'))); p = probe(m); s = {x['codec_type']: x for x in p['streams']}
    ok('480 lines, H.264 and AAC, one file', (s['video']['width'], s['video']['height'], s['video']['codec_name'], s['audio']['codec_name']) == (854, 480, 'h264', 'aac') and abs(float(p['format']['duration']) - SEC) < .3, p['format']); ok('every picture is there', int(s['video']['nb_read_packets']) == SEC * 30, s['video']['nb_read_packets']); ok('and not made worse', abs(int(s['video']['bit_rate']) - int(probe(W_ / '135.mp4')['streams'][0].get('bit_rate') or 900000)) < 90000, s['video']['bit_rate']); r = sh(r'C:\ffmpeg\bin\ffmpeg.exe', '-v', 'error', '-i', m, '-f', 'null', '-'); ok('plays without a fault', not r.stderr, r.stderr[:300]); H5 = lambda f: [l.split(',')[-1].strip() for l in sh(r'C:\ffmpeg\bin\ffmpeg.exe', '-v', 'error', '-i', f, '-map', '0:v', '-fps_mode', 'passthrough', '-f', 'framemd5', '-').stdout.decode().splitlines() if l[:1] != '#']; x, y = H5(m), H5(W_ / '135.mp4'); ok('the same pictures in the same order', x == y and len(x) == SEC * 30, (len(x), len(y), sum(a != b for a, b in zip(x, y))))
    look(a, 'A'); a.click(ALT); done(a); ok('the other button gets the song', names('Music') == ['Lepora - Take Control.jpg', 'Lepora - Take Control.mp3'] and a.state()['section'] == 1, names('Music'))
    (K / 'retroarch/menu/lock.txt').write_text('1 4000 aa bb\n'); a.cmd('look'); a.calm(); a.click(GO, 2); v = look(a, 'D'); a.key(13); v = a.wait(lambda v: v['ask'] == AGE); time.sleep(.2); a.shot('who.png'); a.key(13); t = done(a); m = K / 'Movies/Grown up.mp4'; ok('one file with both, for adults', m.exists() and '2\tMovies/Grown up.mp4' in (K / 'retroarch/menu/flags.txt').read_text('utf-8'), (t, names('Movies')))
if PART == 'errors':
    ready(); a = app(); a.click(GO, 1); time.sleep(.6)
    for c, w in dict(F='YouTube asks this PC to sign in', G='is private', H='live broadcast', I='no version', L='Something quite new went wrong here').items(): v = look(a, c); ok(f'says why: {w}', v['ask'] == TUBE and w in v['wrong'] and len(v['wrong']) < 150, v['wrong']); (time.sleep(.2), a.shot(f'wrong{c}.png')) if c in 'FL' else 0
    a.key(27); look(a, 'J'); a.key(13); t = done(a); ok('gone when it is fetched', 'Not added' in t and not names('Music'), t); look(a, 'K'); a.key(13); t = done(a); ok('cut short: not kept', 'whole' in t and not names('Music'), t); slow['ms'] = 400; look(a, 'A'); a.click(ALT); a.wait(lambda v: v['busy']); time.sleep(3); a.click(STOP); t0 = time.time(); t = done(a); slow['ms'] = 0; ok('stop', 'Stopped' in t and not names('Movies') and time.time() - t0 < 6, (t, time.time() - t0))
    a.key(27); a.cmd('link https://www.youtube.com/watch?v=AAAAAAAAAAA'); time.sleep(.5); a.key(27); time.sleep(1); ok('Cancel while looking', a.state()['ask'] == 0); w = subprocess.run(['powershell', '-NoProfile', '-c', f"(Get-CimInstance Win32_Process -Filter \"name='yt-dlp.exe'\" | Where-Object {{ $_.CommandLine -like '*try-tube-errors*' }}).Count"], capture_output=True, text=True).stdout.strip(); ok('yt-dlp is gone with it', w in ('', '0'), w)
if PART == 'tools':
    a = app(); a.click(GO, 1); time.sleep(.6); a.click(SOURCE, name='YouTube'); time.sleep(.3); a.shot('first.png'); ok('nothing is fetched before the button', not asked, asked); web['exe'] = EXE[:-5] + b'wrong'; a.type('https://youtu.be/AAAAAAAAAAA'); a.key(13); v = a.wait(lambda v: v['tube'] != 'looking', 60); ok('a changed yt-dlp is refused', 'damaged' in v['wrong'] and not (X / 'yt-dlp.exe').exists() and not (X / 'yt-dlp.new').exists(), v['wrong'])
    web['exe'] = EXE; web['zipsum'] = '3' * 64; a.key(13); time.sleep(.3); a.shot('getting.png'); v = a.wait(lambda v: v['tube'] != 'looking', 60); ok('a changed Deno too', 'damaged' in v['wrong'] and not (X / 'deno.exe').exists(), v['wrong']); web['zipsum'] = SUM(ZIP); n = len(asked); a.key(13); v = a.wait(lambda v: v['tube'] != 'looking', 90); ok('then it works', v['tube'].startswith('Lepora'), v['wrong']); ok('yt-dlp was not fetched twice', not [x for x in asked[n:] if x.endswith('yt-dlp.exe')]); ok('nothing left over', sorted(f.name for f in X.iterdir() if f.name != 'cache') == ['deno.exe', 'plugins', 'yt-dlp.exe', 'yt-dlp.txt'], list(X.iterdir()))
    r = sh(X / 'yt-dlp.exe', '--ignore-config', '-v', '--js-runtimes', f"deno:{X / 'deno.exe'}", '--simulate', f'http://{SITE}/none'); ok('yt-dlp accepts this Deno', b'JS runtimes: deno-2' in r.stderr, r.stderr[-900:])
    n = len(asked); look(a, 'A'); ok('no second question to GitHub the same day', not [x for x in asked[n:] if 'github' in x], asked[n:]); old = time.time() - 90000; os.utime(X / 'yt-dlp.txt', (old, old)); n = len(asked); look(a, 'A'); ok('the next day it asks for a newer one', len([x for x in asked[n:] if 'github' in x]) == 1, asked[n:]); (X / 'yt-dlp.txt').write_text('4' * 64); os.utime(X / 'yt-dlp.txt', (old, old)); n = len(asked); look(a, 'A'); ok('and takes it', [x for x in asked[n:] if x.endswith('yt-dlp.exe')] and (X / 'yt-dlp.txt').read_text().strip() == SUM(EXE)); os.utime(X / 'yt-dlp.txt', (old, old)); web['sum'] = ''; v = look(a, 'A'); ok('without GitHub the old one will do', v['tube'].startswith('Lepora'), v['wrong'])
if PART == 'vpn':
    ready(); a = app(); a.click(GO, 1); time.sleep(.6); a.click(SOURCE, name='YouTube'); time.sleep(.2); ok('no VPN, no warning', not a.state()['vpn']); a.shot('off.png'); a.cmd('vpn 1'); time.sleep(1.3); a.shot('on.png'); ok('a VPN is seen while the window is open', a.state()['vpn']); v = look(a, 'F'); ok('the refusal names it', v['wrong'] == 'YouTube refuses this VPN. Turn it off and try again.', v['wrong']); time.sleep(.2); a.shot('refused.png'); a.cmd('vpn 0'); a.key(13); time.sleep(.2); v = a.wait(lambda v: v['tube'] != 'looking', 60); ok('without one it says something else', 'sign in' in v['wrong'], v['wrong']); a.cmd('vpn 1'); v = look(a, 'A'); ok('a VPN that works is not in the way', v['tube'].startswith('Lepora'), v['wrong']); a.key(27)
    l = json.loads(subprocess.run(['powershell', '-NoProfile', '-c', 'Get-NetAdapter -IncludeHidden | Select-Object ifIndex, InterfaceDescription, InterfaceAlias, InterfaceType | ConvertTo-Json'], capture_output=True, text=True).stdout)      # the real ones of this PC, connected or not
    for q in l:
        n = q['InterfaceDescription'] or q['InterfaceAlias'] or ''; want = True if re.search('nordlynx|openvpn|wireguard|tap-', n, re.I) else False if re.search('wi-fi|ethernet adapter|realtek|virtualbox|hyper-v virtual ethernet', n, re.I) else None
        if want is not None: a.cmd(f"vpn {100 + q['ifIndex']}"); got = a.state()['vpn']; ok(f"{'a VPN' if want else 'no VPN'}: {n}", got == want, got)
    a.cmd('vpn -1'); print('this PC now:', a.state()['vpn'])
if PART == 'real':
    ready(); a = app(); a.click(GO, 1); time.sleep(.8); link = sys.argv[2]
    def real(): a.key(27); a.wait(lambda v: not v['toast'], 15); a.cmd(f'link {link}'); time.sleep(.3); v = a.wait(lambda v: v['tube'] != 'looking', 60); time.sleep(.3); print(v['tube'], v['wrong']); return v
    v = real(); a.shot('found.png'); n = int(v['tube'].split(' | ')[2]); a.key(13); print(done(a)); real(); a.click(ALT); print(done(a)); print(names('Music'), names('Movies'))
    for d, e in (('Music', '.mp3'), ('Movies', '.mp4')):
        f = [x for x in (K / d).iterdir() if x.suffix == e]; ok(f'{d}: there', len(f) == 1); p = probe(f[0]); ok(f'{d}: whole', abs(float(p['format']['duration']) - n) < 2, p['format']['duration']); print([(x['codec_name'], x.get('width'), x.get('height'), x.get('bit_rate')) for x in p['streams']], p['format'].get('tags')); w = sh(r'C:\ffmpeg\bin\ffmpeg.exe', '-v', 'error', '-i', f[0], '-f', 'null', '-').stderr; ok(f'{d}: no fault in it', not w, w[:300])
    m = next((K / 'Movies').glob('*.mp4')); print('begin:', [x['start_time'] for x in probe(m)['streams']]); a.click(GO, 1); time.sleep(4); a.shot('list.png')
ok('nothing left on the card', not [f for f in K.rglob('*') if f.suffix in ('.new', '.part')]); ok('closes cleanly', a.close() == 0); q = list((Path(os.environ['TEMP']) / 'SF3001').glob(f'work-{a.p.pid}*')); ok('nor on the PC', not q, q); print('failed:', bad)

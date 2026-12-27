"""updates.py PART : new versions, against a pretend GitHub on this PC and made-up cards. PART: good, app, bad or cut. Needs build/release (release/build.sh) and the finished updates in build/old"""
import sys, hashlib, http.server, json, shutil, subprocess, threading, time, os
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import drive; from drive import *
sys.stdout.reconfigure(encoding='utf-8'); part = sys.argv[1]; P = Path(__file__).resolve().parents[2]; D = P / f'build/pc/try-up-{part}'; shutil.rmtree(D, ignore_errors=True); D.mkdir(parents=True); bad = 0; UPDATE, ALT = 29, 25
FW = Path(os.environ.get('SF_FIRMWARE') or (P / 'firmware-path.txt').read_text().strip()); sha = lambda b: hashlib.sha256(b).hexdigest(); EXE = P / 'build/pc/SF3001_PC_APPLICATION.EXE'
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', n, x, flush=True)
BUILD = Path(os.environ.get('SF3001_BUILD', P / 'build/release')); REL = D / 'release'; subprocess.run([sys.executable, str(P / 'release/package.py'), str(BUILD), str(EXE), str(REL), 'faster menu'], check=True, stdout=subprocess.DEVNULL); U = json.loads((REL / 'update.json').read_text()); PATH = '/LukieD4/SF3001-CONSOLE-HANDHELD/releases/latest/download/'
site = {f.name: f.read_bytes() for f in REL.iterdir()}; asked = []; cut = {}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        n = s.path.removeprefix(PATH); asked.append(n)
        if s.path.startswith('/files/'): n = s.path[7:]
        elif n in site: s.send_response(302); s.send_header('Location', '/files/' + n); s.end_headers(); return      # GitHub sends one on as well
        if n not in site: s.send_error(404); return
        b = site[n]; s.send_response(200); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b[:cut.get(n, len(b))])
    def log_message(s, *a): pass
class Q(http.server.ThreadingHTTPServer):
    def handle_error(s, *a): pass
web = Q(('127.0.0.1', 0), H); threading.Thread(target=web.serve_forever, daemon=True).start(); SITE = f'127.0.0.1:{web.server_port}'
def put(p, b): p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b)
def card(n, stock=False):      # update 21, with things that must stay as they are
    k = D / n; O = P / 'build/old'
    for f in U['files']:
        if 'patch' not in f and (P / 'card' / f['path']).is_file(): put(k / f['path'], (P / 'card' / f['path']).read_bytes())
    for a, b in {'retroarch/menu/front': 'front.v21', 'retroarch/menu/media': 'media.v20', 'retroarch/start.sh': 'start.v19.sh', 'rootfs/usr/lib/osd.so': 'osd.v19.so', 'retroarch/retroarch': 'retroarch.v21'}.items(): put(k / a, (O / b).read_bytes())
    (k / 'retroarch/menu/Vera-licence.txt').unlink(); vol = (FW / 'rootfs/usr/bin/cubevol').read_bytes()
    if stock: put(k / 'rootfs/usr/bin/cubevol', vol)
    else: put(k / 'rootfs/usr/bin/cubevol', (P / 'build/battery/cubevol').read_bytes()); put(k / 'rootfs/usr/bin/cubevol.stock', vol)
    for f in ('icube', 'rkgame'): put(k / 'cubegm' / f, (FW / 'cubegm' / f).read_bytes())
    for f, t in {'PS/Game.bin': 'game', 'retroarch/saves/a.srm': 'save', 'retroarch/states/a.state': 'state', 'retroarch/retroarch.cfg': 'cfg', 'retroarch/menu/settings.txt': 'theme=Ocean\n', 'retroarch/menu/lock.txt': '1 4000 aa bb\n', 'retroarch/config/PCSX-ReARMed/PCSX-ReARMed.opt': 'mine', 'rootfs/etc/inittab': 'tab'}.items(): put(k / f, t.encode())
    return k
def tree(k): return {str(f.relative_to(k)).replace('\\', '/'): sha(f.read_bytes()) for f in k.rglob('*') if f.is_file() and f.name != 'clock.txt' and 'previous' not in f.parts}
def app(k, exe=None, more=()):
    real = subprocess.Popen; drive.subprocess.Popen = lambda a, **q: real(a + ['--updates', SITE, *more], **q); a = App(k, D, exe=exe); drive.subprocess.Popen = real; a.wait(lambda v: v['card']); return a
def offered(a, sec=6):
    try: return a.wait(lambda v: v['ask'] == 7 and v['newsStep'] == 2, sec)
    except TimeoutError: return None
def done(a): time.sleep(.3); return a.wait(lambda v: not v['busy'] and v['toast'], 40)['toast']
def left(n, w): x = [f['path'] for f in U['files'] if f['path'] not in w and n.pop(f['path'], None)]; print('stay, as the old version never had them:', *x)
def new(k, t, w): return {**w, **{f['path']: f['sha256'] for f in U['files']}} == t
def manifest(**c): u = json.loads(json.dumps(U)); u.update(c); site['update.json'] = json.dumps(u).encode(); return u
if part == 'good':
    manifest(app='1.4'); k = card('card'); w = tree(k); a = app(k); v = offered(a); ok('offered at the start', v and v['title'] == '' and v['news'] == f"Update {U['build']} is ready", v and v['news']); a.shot('offer.png'); a.click(NO); time.sleep(2); ok('Later: nothing happens and it does not come back', a.state()['ask'] == 0 and tree(k) == w)
    a.click(GO, name='Card'); time.sleep(.9); a.shot('page.png'); a.click(UPDATE); a.click(YES); time.sleep(.12); a.shot('busy.png'); t = done(a); ok('installed', t == f"Console updated to build {U['build']}.", t); ok('every file is the new one, the rest as it was', new(k, tree(k), w)); ok('no leftovers', not [f for f in k.rglob('*.new')]); s = a.state(); a.click(UPDATE); v = a.state(); a.shot('uptodate.png'); ok('now up to date', v['news'] == 'Up to date' and v['build'] == U['build'], v['build'])
    a.click(ALT); t = done(a); ok('Go back', 'version before' in t, t); n = tree(k); left(n, w); ok('exactly the old files again', n == w); a.close(); a = app(k); time.sleep(3); v = a.state(); ok('not offered again by itself after going back', v['ask'] == 0 and v['newsStep'] == 2); a.click(GO, name='Card'); a.click(UPDATE); a.click(YES); t = done(a); ok('but still there to choose', t.startswith('Console updated') and new(k, tree(k), w), t); a.close()
    k = card('stock', stock=True); a = app(k); offered(a); a.click(YES); done(a); ok('battery icon made from the factory file on the card', sha((k / 'rootfs/usr/bin/cubevol').read_bytes()) == U['files'][0]['sha256'] and sha((k / 'rootfs/usr/bin/cubevol.stock').read_bytes()) == U['files'][0]['original']); a.close()
    a = app(k); time.sleep(3); ok('nothing newer: silent', a.state()['ask'] == 0); a.close()
if part == 'app':
    site['SF3001_PC_APPLICATION.EXE'] = b = EXE.read_bytes() + b'newer' * 100; manifest(app='1.9', exe=dict(name='SF3001_PC_APPLICATION.EXE', size=len(b), sha256=sha(b))); k = card('card'); w = tree(k); exe = k / 'SF3001_PC_APPLICATION.EXE'; shutil.copy(EXE, exe); a = app(k, exe); v = offered(a); ok('app and console offered together', v and v['news'] == f"Update {U['build']} is ready"); a.click(YES); a.p.wait(20); ok('the old program ended', True)
    for _ in range(100):
        time.sleep(.1); found = []; cb = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        def look(h, _):
            c = C.create_unicode_buffer(40); u.GetClassNameW(h, c, 40); pid = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(pid))
            if c.value == 'SF3001 test':
                o = C.WinDLL('kernel32'); o.OpenProcess.restype = W.HANDLE; q = o.OpenProcess(0x1000, False, pid.value); n = C.create_unicode_buffer(500); z = W.DWORD(500); o.QueryFullProcessImageNameW(W.HANDLE(q), 0, n, C.byref(z)); o.CloseHandle(W.HANDLE(q))
                if Path(n.value) == exe: found.append((h, pid.value))
            return True
        u.EnumWindows(cb(look), 0)
        if found: break
    ok('the new program is started from the card', bool(found)); __import__('atexit').register(lambda: subprocess.run(['taskkill', '/F', '/PID', str(found[0][1])], capture_output=True)); b2 = App.__new__(App); b2.tmp = D; b2.h = found[0][0]; b2.p = type('p', (), dict(pid=found[0][1]))(); time.sleep(.6); ok('its file was swapped', exe.read_bytes() == b); t = b2.wait(lambda v: 'updated' in v['toast'], 30)['toast']; ok('and it goes on with the console by itself', new(k, {p: h for p, h in tree(k).items() if p != exe.name}, w), t); u.PostMessageW(b2.h, 0x10, 0, 0); time.sleep(1.5); ok('nothing left beside it', not list(k.glob('*.new')))
    k = card('two'); exe = k / 'SF3001_PC_APPLICATION.EXE'; shutil.copy(EXE, exe); site['SF3001_PC_APPLICATION.EXE'] = b[:-1] + b'x'; a = app(k, exe); offered(a); a.click(YES); t = done(a); ok('a changed app download is refused', 'damaged' in t and exe.read_bytes() == EXE.read_bytes(), t); a.close()
if part == 'bad':
    k = card('card'); w = tree(k)
    def refuse(name, want, setup, undo):
        setup(); a = app(k); v = offered(a, 3)
        if v: a.click(YES); t = done(a); ok(name, want in t and tree(k) == w, t); a.close()
        else: v = a.state(); a.click(GO, name='Card'); a.click(UPDATE); v = a.wait(lambda v: v['newsStep'] == 2, 15); a.shot('error.png'); ok(name, want == 'silent' and v['news'] == 'Could not check for updates' and tree(k) == w, v['news']); a.close()
        undo()
    good = dict(site); back = lambda: (site.clear(), site.update(good), cut.clear()); Z = 'SF3001-firmware.zip'
    refuse('a changed package', 'damaged', lambda: site.update({Z: good[Z][:-9] + b'x' + good[Z][-8:]}), back); refuse('a download that stops halfway', 'Not updated', lambda: cut.update({Z: 900000}), back); refuse('a missing package', 'no release', lambda: site.pop(Z), back)
    refuse('no release yet', 'silent', lambda: site.pop('update.json'), back); refuse('half a list', 'silent', lambda: site.update({'update.json': good['update.json'][:900]}), back)
    for p in ('retroarch/menu/lock.txt', 'retroarch/menu/parental.txt', 'retroarch/menu/allowed.txt', 'retroarch/menu/flags.txt', 'retroarch/saves/a.srm', 'retroarch/menu/../saves/a.srm', 'PS/Game.bin', 'retroarch/retroarch.cfg', 'rootfs/etc/inittab', 'C:/x'): refuse('may not write ' + p, 'silent', lambda: manifest(files=[dict(path=p, size=1, sha256='0' * 64)] + U['files']), back)
    refuse('a file inside that is not what the list says', 'damaged', lambda: manifest(files=[*U['files'][:-1], dict(U['files'][-1], sha256='0' * 64)]), back)
    (k / 'cubegm/rkgame').write_bytes(b'other'); w = tree(k); refuse('another factory firmware', 'another factory firmware', lambda: None, back)
if part == 'cut':
    k = card('card'); w = tree(k); a = app(k); offered(a); a.cmd('slow 150'); a.click(YES); time.sleep(1); a.click(7); t = done(a); ok('Stop while downloading', 'Nothing was changed' in t and tree(k) == w, t); a.close()
    a = app(k); offered(a); a.cmd('slow 25'); a.click(YES); t = time.time()
    while not list(k.rglob('*.new')) and time.time() - t < 30: time.sleep(.01)
    time.sleep(.1); a.p.kill(); a.p.wait(); n = {p: h for p, h in tree(k).items() if not p.endswith('.new')}; ok('killed while writing: the old version is whole', n == w, len(list(k.rglob('*.new'))))
    O = BUILD; (k / 'retroarch/menu/media').write_bytes((O / 'media/media').read_bytes()); (k / 'retroarch/retroarch').write_bytes((O / 'retroarch').read_bytes())      # as if cut off in the middle of the swap
    a = app(k); v = offered(a); ok('offered again', bool(v)); a.click(YES); t = done(a); ok('finishes the job', new(k, tree(k), w) and not list(k.rglob('*.new')), t); a.click(GO, name='Card'); a.click(UPDATE); a.click(ALT); done(a); n = tree(k); left(n, w); ok('going back still gives the real old version', n == w); a.close()
    letter = next(x for x in 'QPONMLK' if not os.path.exists(x + ':/')); k = card('drive'); w = tree(k); subprocess.run(['subst', letter + ':', str(k)], check=True)
    try: a = app(letter + ':\\'); offered(a); a.click(YES); t = done(a); ok('never on a drive that is not removable', 'not a removable' in t and tree(k) == w, t); a.close()
    finally: subprocess.run(['subst', letter + ':', '/d'])
    k = card('stale'); w = tree(k); put(k / 'retroarch/previous/state.txt', b'open 5 6\nold retroarch/menu/front\n'); put(k / 'retroarch/previous/retroarch/menu/front', b'not from this card'); a = app(k); offered(a); a.click(YES); done(a); a.click(GO, name='Card'); a.click(UPDATE); a.click(ALT); done(a); ok('kept files of another build are not used', tree(k)['retroarch/menu/front'] == w['retroarch/menu/front']); a.close()
print('failed:', bad)

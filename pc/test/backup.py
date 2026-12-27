"""backup.py [EXE] : the backup must hold every save as it is on the card, also with names like THESIM~1.SAV, which Windows uses by itself as the short name of another file. On made-up cards"""
import sys, shutil, time, subprocess, ctypes, os
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8'); P = Path(__file__).resolve().parents[2]; D = P / 'build/pc/try-backup'; shutil.rmtree(D, ignore_errors=True); bad = 0; EXE = sys.argv[1] if len(sys.argv) > 1 else None
FRONT = b'\x7fELF\1\1\1' + bytes(9) + b'\2\0\x08\0' + bytes(40) + b'[front] clock %ld\0clock.txt\0'; LONG, SHORT = 'The Sims - purely accidental.sav', 'THESIM~1.SAV'
def ok(n, v, x=''): global bad; bad += not v; print('pass' if v else 'FAIL', n, x, flush=True)
def put(p, b): p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b)
def make(n):
    k = D / n; put(k / 'retroarch/menu/front', FRONT); put(k / 'retroarch/menu/settings.txt', b'theme=Ocean\n'); put(k / 'cubegm/rkgame', b'x'); put(k / 'retroarch/retroarch.cfg', b'cfg'); S = k / 'retroarch/saves'
    put(S / SHORT, b'the short one' * 700); put(S / LONG, b'the long one!' * 700); put(S / 'GBA/Zelda.srm', b'z' * 5000); put(k / 'retroarch/states/PCSX/a.state', os.urandom(300000)); return k      # the short name first: then Windows lets both be
def run(k, n, slow=0, meanwhile=None):
    a = App(k, D, exe=EXE); a.click(GO, name='Card'); a.cmd(f'backupto {D / n}'); a.cmd(f'slow {slow}'); a.click(BACKUP)
    if meanwhile: meanwhile(D / n)
    t = a.wait(lambda v: not v['busy'] and v['toast'], 40)['toast']; a.shot(n + '.png'); a.close(); return t, {str(f.relative_to(D / n)).replace('\\', '/').split('/', 2)[-1]: f.read_bytes() for f in (D / n).rglob('*') if f.is_file()}
k = make('card'); names = {x.name for x in (k / 'retroarch/saves').iterdir()}; ok('the made-up card has both files', {LONG, SHORT} <= names)
probe = D / 'probe'; put(probe / LONG, b'1'); makes = (probe / SHORT).exists(); print('this drive makes short names:', makes)
want = {str(f.relative_to(k / 'retroarch')).replace('\\', '/'): f.read_bytes() for f in (k / 'retroarch').rglob('*') if f.is_file() and f.name not in ('front', 'clock.txt')}
t, got = run(k, 'one'); got.pop('menu/clock.txt', None); ok('every save is there, none written over', sorted(got.values()) == sorted(want.values()) and got[f'saves/{LONG}'] == want[f'saves/{LONG}'], t)
if makes: ok('it says which one has another name', 'got another name: THESIM~1 (2).SAV' in t, t)
def spoil(d):      # as if something else wrote over a finished copy while the rest is still being copied
    t = time.time()
    while time.time() - t < 15:
        f = [x for x in d.rglob('Zelda.srm')]
        if f: time.sleep(.1); f[0].write_bytes(b'y' * 5000); return
        time.sleep(.01)
t, got = run(k, 'two', 150, spoil); ok('a copy that is not the same is noticed', 'not the same' in t and 'Zelda' in t, t)
k = make('shut'); S = k / 'retroarch/saves/GBA'; me = os.environ['USERNAME']; subprocess.run(['icacls', str(S), '/deny', f'{me}:(RX)'], check=True, capture_output=True)
try: t, got = run(k, 'three'); ok('a folder that cannot be read is said', 'could not be read' in t, t)
finally: subprocess.run(['icacls', str(S), '/remove:d', me], check=True, capture_output=True)
print('failed:', bad)

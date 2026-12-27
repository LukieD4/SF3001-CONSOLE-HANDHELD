import sys, os, subprocess, time, hashlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from drive import *
sys.stdout.reconfigure(encoding='utf-8'); R = Path(__file__).resolve().parents[2]; D = R / 'build/pc/try'; K, U = D / 'card', D / 'pc'; EXE = R / 'build/pc/SF3001_PC_APPLICATION.EXE'
def ok(n, v, x=''): print('pass' if v else 'FAIL', n, x, flush=True)
def picker():
    a = App(K, D / 'out2'); a.wait(lambda v: v['names']); a.click(GO, 3); f = U / 'Picked story.txt'; f.write_text('Once.'); x, y = a.spot(UPLOAD); a.mouse(0x201, x, y); u.PostMessageW(a.h, 0x202, 0, y << 16 | x); dlg = None
    u.FindWindowExW.restype = u.GetDlgItem.restype = W.HWND; u.FindWindowExW.argtypes = (W.HWND, W.HWND, W.LPCWSTR, W.LPCWSTR); u.GetDlgItem.argtypes = (W.HWND, C.c_int)
    for _ in range(100):
        time.sleep(.05); h = None
        while h := u.FindWindowExW(None, h, '#32770', None): 
            p = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(p)); dlg = h if p.value == a.p.pid else dlg
        if dlg and u.GetDlgItem(dlg, 1148): break
    e = u.GetDlgItem(dlg, 1148); time.sleep(.5); b = C.create_unicode_buffer(str(f)); u.SendMessageW(e, 0xC, 0, C.addressof(b)); u.PostMessageW(dlg, 0x111, 1, 0); a.wait(lambda v: 'uploaded' in v['toast'], 8); ok('the Upload button and file picker', (K / 'Ebook/Picked story.txt').read_text() == 'Once.')
    big = U / 'Huge.mkv'; big.write_bytes(b''); subprocess.run(['fsutil', 'sparse', 'setflag', str(big)], check=True, capture_output=True); subprocess.run(['fsutil', 'file', 'seteof', str(big), str(700 * 10**9)], check=True, capture_output=True); a.drop(big); a.calm(); time.sleep(.1); ok('too big: refused before copying', 'only' in a.state()['toast'] and 'is free' in a.state()['toast'], a.state()['toast']); big.unlink(); a.close()
def sizes():
    for w, h in ((640, 480), (1900, 900)):
        a = App(K, D / 'out2', (w, h)); a.wait(lambda v: v['pics'] > 3); a.click(ITEM, 1); time.sleep(.9); a.shot(f'size{w}.png'); z = a.state()['zones']; ok(f'{w} wide: every section and a search box in reach', len([1 for q in z if q[0] == GO]) == 7 and (w < 700 or any(q[0] == SEARCH for q in z)), a.state()['frame']); 
        if w > 700: a.click(GO, name='Card'); time.sleep(.8); a.shot('wide-card.png')
        a.close()
def eject():      # C: is not removable, so the program must refuse before touching anything
    p = subprocess.Popen([str(EXE), '--test', '--eject', 'C:']); time.sleep(1.5); a = App.__new__(App); a.p, a.tmp, a.h = p, D / 'out2', None; found = []
    def look(h, _): q = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(q)); b = C.create_unicode_buffer(40); u.GetClassNameW(h, b, 40); found.append(h) if q.value == p.pid and b.value == 'SF3001 test' else None; return True
    u.EnumWindows(C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)(look), 0); a.h = found[0]; a.shot('eject.png'); ok('eject refuses a fixed drive and offers another try', any(z[2] == 'Try again' for z in a.state()['zones'])); a.close()
def real():      # your card: only looked at
    f = Path('F:/retroarch/menu'); was = {p.name: (p.stat().st_mtime, p.stat().st_size) for p in f.iterdir()}; a = App('F:\\', D / 'out2'); v = a.wait(lambda v: v['card'], 10); a.calm(); n = {}
    for i, s in enumerate(('album', 'music', 'movies', 'books')): a.click(GO, i) if i else None; time.sleep(.2); n[s] = len(a.state()['names'])
    a.close(); ok('opens the real card, reading only', {p.name: (p.stat().st_mtime, p.stat().st_size) for p in f.iterdir()} == was, (n, v['theme'], [z for z in os.listdir('F:/') if z.lower().startswith('sf3001')]))
def idle():      # an ordinary window would show on the screen, so the calm pace is measured with the test one minimised or not
    import ctypes; a = App(K, D / 'out2'); a.wait(lambda v: v['pics'] > 3); k = C.WinDLL('kernel32'); k.OpenProcess.restype = W.HANDLE; h = k.OpenProcess(0x1000, False, a.p.pid); k.GetProcessTimes.argtypes = (W.HANDLE,) + (C.c_void_p,) * 4
    def cpu(): t = [W.FILETIME() for _ in range(4)]; k.GetProcessTimes(h, *map(C.byref, t)); return sum(x.dwHighDateTime << 32 | x.dwLowDateTime for x in t[2:]) / 1e7
    b = cpu(); time.sleep(4); r = (cpu() - b) / 4 * 100; m = int(subprocess.run(['powershell', '-NoProfile', '-Command', f'(Get-Process -Id {a.p.pid}).PrivateMemorySize64'], capture_output=True, text=True).stdout); ok('light on the PC at full speed', r < 25 and m < 4e8, f'{r:.0f}% of one core, {m / 1e6:.0f} MB'); a.close()
globals()[sys.argv[1]]()

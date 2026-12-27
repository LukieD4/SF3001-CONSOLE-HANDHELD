"""drive.py : steers a test copy of the program with the same messages Windows sends for a mouse and keyboard"""
import ctypes as C, ctypes.wintypes as W, json, subprocess, time, os
from pathlib import Path
u = C.WinDLL('user32', use_last_error=True); u.FindWindowW.restype = W.HWND; u.SendMessageW.argtypes = u.PostMessageW.argtypes = (W.HWND, W.UINT, W.WPARAM, W.LPARAM); u.SendMessageW.restype = C.c_ssize_t
u.SetProcessDpiAwarenessContext.argtypes = (C.c_void_p,); u.SetProcessDpiAwarenessContext(-4)      # else Windows alters the mouse places we send
class CDS(C.Structure): _fields_ = [('d', C.c_size_t), ('n', W.DWORD), ('p', C.c_void_p)]
GO, ONLY, UPLOAD, ITEM, SEARCH, CLEAR, STOP, TOAST, M_ITEM, M_OUT, YES, NO, FIELD = range(1, 14); EJECT, BACKUP = 15, 16
class App:
    def __init__(s, card, tmp, size=(1120, 740), exe=None):
        s.tmp = Path(tmp).resolve(); s.tmp.mkdir(exist_ok=True); s.p = subprocess.Popen([str(exe or Path(__file__).resolve().parents[2] / 'build/pc/SF3001_PC_APPLICATION.EXE'), '--test', '--card', str(card), '--size', *map(str, size)]); s.h = None
        for _ in range(100):
            time.sleep(.05); found = []; cb = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
            def look(h, _): pid = W.DWORD(); u.GetWindowThreadProcessId(h, C.byref(pid)); b = C.create_unicode_buffer(40); u.GetClassNameW(h, b, 40); found.append(h) if pid.value == s.p.pid and b.value == 'SF3001 test' else None; return True
            u.EnumWindows(cb(look), 0)
            if found: s.h = found[0]; break
        assert s.h, 'no window'; time.sleep(.6); __import__('atexit').register(s.p.kill)      # never leave a test copy behind
    def cmd(s, t): b = C.create_unicode_buffer(t); c = CDS(0, len(t) * 2, C.cast(b, C.c_void_p)); u.SendMessageW(s.h, 0x4A, 0, C.addressof(c))
    def state(s): f = s.tmp / f'state{s.p.pid}.json'; f.unlink(missing_ok=True); s.cmd(f'state {f}'); return json.loads(f.read_text('utf-8'))
    def shot(s, name): f = s.tmp / name; f.unlink(missing_ok=True); s.cmd(f'shot {f}'); [time.sleep(.05) for _ in range(60) if not f.exists()]; time.sleep(.1); return f
    def wait(s, test, sec=20):
        t = time.time()
        while time.time() - t < sec:
            v = s.state()
            if test(v): return v
            time.sleep(.05)
        raise TimeoutError(json.dumps({k: v[k] for k in v if k != 'zones'})[:600])
    def calm(s, sec=30): time.sleep(.12); return s.wait(lambda v: not v['busy'], sec)
    def spot(s, act, n=None, name=None):
        for z in reversed(s.state()['zones']):
            if z[0] == act and (n is None or z[1] == n) and (name is None or z[2] == name): return z[3], z[4]
        raise KeyError((act, n, name))
    def mouse(s, m, x, y, w=0): u.SendMessageW(s.h, m, w, (y & 0xffff) << 16 | x & 0xffff)
    def click(s, act, n=None, name=None, ctrl=False, shift=False, right=False, twice=False):
        x, y = s.spot(act, n, name); s.cmd(f'mods {ctrl + 2 * shift}'); s.mouse(0x200, x, y); time.sleep(.04)
        if right: s.mouse(0x204, x, y); s.mouse(0x205, x, y)
        else:
            s.mouse(0x201, x, y); s.mouse(0x202, x, y)
            if twice: s.mouse(0x203, x, y); s.mouse(0x202, x, y)
        s.cmd('mods 0'); time.sleep(.07)
    def key(s, *ks, ctrl=False, shift=False): s.cmd(f'mods {ctrl + 2 * shift}'); [u.SendMessageW(s.h, 0x100, k, 0) for k in ks]; s.cmd('mods 0'); time.sleep(.07)
    def type(s, t): s.cmd('mods 0'); [u.SendMessageW(s.h, 0x102, ord(c), 0) for c in t]; time.sleep(.07)
    def drop(s, *p): s.cmd('drop ' + '|'.join(str(Path(x).resolve()) for x in p))
    def close(s): u.PostMessageW(s.h, 0x10, 0, 0); return s.p.wait(15)

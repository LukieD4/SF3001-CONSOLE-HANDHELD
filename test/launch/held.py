"""held.py : who has the simulated screen open? Prints every stretch of time in which nobody has it, after the first program took it (looks about 200 times a second)"""
import glob, os, time
t0 = time.time(); seen = False; gone = None
while time.time() - t0 < 60:
    on = False
    for f in glob.glob('/proc/[0-9]*/fd/*'):
        try: l = os.readlink(f)
        except OSError: continue
        if l.endswith('/tmp/fb.raw') or l.endswith('/dev/fb0'): on = True; break
    t = time.time() - t0
    if on:
        if gone is not None: print(f'nobody from {gone:.2f} for {(t - gone) * 1000:.0f} ms', flush=True); gone = None
        seen = True
    elif seen and gone is None: gone = t
    time.sleep(.004)

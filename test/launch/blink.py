"""blink.py ROOT OUT: looks at the simulated screen 20 times a second and notes how bright it is and when it is black"""
import sys, time, struct, os
r, o = sys.argv[1:3]; t0 = time.time(); log = open(o + '/blink.txt', 'w'); small = open(o + '/blink.raw', 'wb'); was = None; n = 0
while time.time() - t0 < 110:
    time.sleep(.05)
    try:
        v = struct.unpack('7I', open(r + '/tmp/fb.var', 'rb').read(28)); w, h, _, _, _, yo, bpp = v; b = bpp // 8
        with open(r + '/tmp/fb.raw', 'rb') as f: f.seek(yo * w * b); p = f.read(w * h * b)
        if len(p) < w * h * b or bpp not in (16, 32) or not w: continue
    except (OSError, struct.error): continue
    out = bytearray(); tot = 0
    for y in range(107):      # 107 x 60 points
        for x in range(60):
            i = (y * h // 107 * w + x * w // 60) * b
            if b == 2: c = p[i] | p[i + 1] << 8; l = ((c >> 11) * 8 + (c >> 5 & 63) * 4 + (c & 31) * 8) // 3
            else: c = 0; l = (p[i] + p[i + 1] + p[i + 2]) // 3 * p[i + 3] // 255
            out.append(min(l, 255)); tot += l
    m = round(tot / 6420, 1)
    log.write(f'{time.time() - t0:.2f} {n} {w}x{h}x{bpp} {yo} {m}\n'); log.flush(); small.write(out); n += 1

#!/bin/bash
# shot.sh : R2 + Start with four kinds of screen; the pictures go to /b/look/shots
export OSD=1 HEADN=30 SHOW='osd|error|end,'; cd /tmp; rm -rf /b/look/shots; mkdir -p /b/look/shots; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
prep() { R=/tmp/see_$1; mkdir -p $R/tmp $R/mnt/sdcard/retroarch; python3 - $R/tmp "$2" "$3" "$4" "$5" <<'PY'
import struct, sys
d, w, h, bpp, page = sys.argv[1], *map(int, sys.argv[2:6]); v = [0] * 40; v[0] = v[2] = w; v[1] = h; v[3] = h * 3; v[5] = h * page; v[6] = bpp; open(d + '/fb.var', 'wb').write(struct.pack('<40I', *v)); b = bytearray(0xe11000)
for row in range(h):                       # row = picture x, column = 479 - picture y
    for c in range(w):
        X, Y = row / h, 1 - (c + .5) / w; r, g, l = int(255 * X), int(255 * Y), 255 if (int(X * 16) + int(Y * 9)) % 2 else 0
        if X < .1 and Y < .15: r = g = l = 255
        o = ((page * h + row) * w + c) * bpp // 8
        b[o:o + bpp // 8] = struct.pack('<H', r >> 3 << 11 | g >> 2 << 5 | l >> 3) if bpp == 16 else bytes((l, g, r, 255))
open(d + '/fb.raw', 'wb').write(b)
PY
[ -n "$6" ] && printf "$6" > $R/tmp/front_run; }
K="0:158:0,2500:158:0:11,3000:158:0:11:9,3300:158:0,5500:158:0:11:9,5800:158:0"
prep game 480 854 16 1 'x.so\n/mnt/sdcard/PS/Harbour Lights (Europe) (En,Fr).cue\n'; prep small 240 427 16 2 'x.so\n/mnt/sdcard/PS/Zephyr.cue\n'; prep deep 480 854 32 0 'book\n/mnt/sdcard/Books/A.pdf\n'; prep film 480 854 32 0 'movie\n/mnt/sdcard/Movies/A.mp4\n'; prep gone 480 854 16 1 ''; rm /tmp/see_gone/tmp/fb.raw
faketime() { :; }
bash /test/battery/see.sh game /b/battery/cubevol 8000 4400 "$K" > o1 2>&1 & bash /test/battery/see.sh small /b/battery/cubevol 8000 1 "$K" > o2 2>&1 & ORDERS="500:menu 1" bash /test/battery/see.sh deep /b/battery/cubevol 8000 1 "$K" > o3 2>&1 & ORDERS="500:menu 1" bash /test/battery/see.sh film /b/battery/cubevol 8000 1 "$K" > o4 2>&1 & bash /test/battery/see.sh gone /b/battery/cubevol 8000 1 "$K" > o5 2>&1 & wait
for i in 1 2 3 4 5; do echo "== $i"; cat o$i; done; for n in game small deep film gone; do for f in /tmp/see_$n/mnt/sdcard/retroarch/screenshots/*; do [ -f "$f" ] && { ls -l "$f"; cp "$f" /b/look/shots/$n-$(basename "$f" | tr ' ' _); }; done; done

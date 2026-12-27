#!/bin/bash
# states.sh [CORE] [GAME] : inside sf3000-build. Does a loaded state go on exactly as the run it was saved in?
export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; R=/tmp/root; mkdir -p $R/{lib,tmp,dev}; C=${1:-/b/cores4/pcsx4all_libretro.so}; G=${2:-cubedisc.cue}; N=${3:-900}
mips-mti-linux-gnu-gcc -EL -mips32r2 -O2 -D_GNU_SOURCE -I/work/psx/deps/libretro-common/include /test/psx4all/states.c -o $R/states -ldl -lrt || exit 1
cp -d /fw/rootfs/lib/*.so* /fw/rootfs/usr/lib/libz.so* $R/lib/; cp $C $R/core.so; cp /b/cubedisc.* /b/cubetest.exe /b/irqtest.exe $R/ 2>/dev/null; cp /usr/bin/qemu-mipsel-static $R/qemu; mknod -m 666 $R/dev/null c 1 3
run() { local Q=/tmp/r${at}_$1; cp -r $R $Q; cp $R/tmp/s* $Q/tmp/ 2>/dev/null; timeout 50 chroot $Q /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /states /core.so /$G "$@"; local e=$?; [ $1 = save ] && cp $Q/tmp/s$at $R/tmp/; return $e; }
one() { at=$1; T=$2
 run save /tmp/s$at $at $N > /out/save$at.txt 2> /out/save$at.err; cp $R/tmp/s$at /out/; echo "save run: exit $?"; run load /tmp/s$at $at $N > /out/load$at.txt 2> /out/load$at.err; echo "load run: exit $?"
 python3 - $at <<'P'
import sys
at = int(sys.argv[1]); r = [{int(l.split()[0]): l.split()[1:] for l in open(f'/out/{k}{at}.txt') if l[0].isdigit()} for k in ('save', 'load')]
f = [i for i in sorted(r[0]) if i > at and i in r[1]]; same = [r[0][i][0] == r[1][i][0] for i in f]; snd = [r[0][i][1] == r[1][i][1] for i in f]
half = sorted(int(r[1][i][2]) for i in f)[len(f) // 2]; half0 = sorted(int(r[0][i][2]) for i in f)[len(f) // 2]
print(f'state after {at}: {len(f)} pictures compared, {sum(same)} the same, sound {sum(snd)} the same; different pictures seen: {len({r[0][i][0] for i in f})} in the run, {len({r[1][i][0] for i in f})} after loading; middle time {half0} and {half} us; first differences {[i for i, s in zip(f, same) if not s][:6]}')
P
}
if [ -n "$OFTEN" ]; then cp "/b/states/$OFTEN" $R/tmp/ 2>/dev/null; run often /tmp/$OFTEN 0 $N 2>/tmp/err; echo "exit $?"; grep -a pcsx4all /tmp/err | sort | uniq -c | sort -rn | head -8; exit; fi
for a in ${ATS:-200 350}; do one $a > /tmp/o$a & [ $(jobs -r | wc -l) -ge 4 ] && wait -n; done; wait; cat $(for a in ${ATS:-200 350}; do echo /tmp/o$a; done)

#!/bin/bash
# Rehearsal: real icube + real console shell, stand-in menu, real launcher and RetroArch. run.sh NAME [select] [nobind]
N=$1; R=/tmp/root; rm -f /out/$N/launch.txt; mkdir -p $R/{lib,bin,sbin,usr/bin,tmp,dev,proc,sys,out,q,mnt/sdcard/cubegm/cores} /out/$N
cp /fw/rootfs/lib/*.so* $R/lib/; cp /fw/rootfs/bin/* $R/bin/; for t in killall setsid head free tail wc; do cp /fw/rootfs/usr/bin/$t $R/usr/bin/; done; chmod -R +x $R/bin $R/usr/bin
F=$R/mnt/sdcard; cp /fw/cubegm/icube /b/launch/rkgame $F/cubegm/; cp /fw/cubegm/setting.xml $F/cubegm/
cat > /tmp/inst.py <<'PY'
import sys, re, pathlib, shutil
sys.argv = ['x']; import importlib.util as u
s = u.spec_from_file_location('t', '/port/card/card_tool.py'); t = u.module_from_spec(s); s.loader.exec_module(t)
c = pathlib.Path('/tmp/root/mnt/sdcard'); t.SRC = pathlib.Path('/card'); t.BK = pathlib.Path('/tmp/bk'); t.FW = pathlib.Path('/tmp/fw')
(t.FW / 'cubegm').mkdir(parents=True); [shutil.copyfile(c / 'cubegm' / f, t.FW / 'cubegm' / f) for f in ('icube', 'rkgame')]   # stand-in menu, so compare with itself
t.backup(c); t.install(c)
PY
mkdir -p $F/PS; cp /b/cubedisc.bin "$F/PS/Cube Game.img"
SF_FIRMWARE=/fw python3 -I /tmp/inst.py | tail -1; [ "$3" = nobind ] && sed -i 's/mount --bind/false/' $F/retroarch/start.sh
[ "$3" = quick ] && sed -i "s/sleep 60/sleep 4/" $F/retroarch/start.sh
[ "$3" = nomenu ] && rm $F/retroarch/menu/front; [ "$3" = badmenu ] && head -c 9000 /b/front/front > $F/retroarch/menu/front
[ "$3" = broken ] && head -c 900000 $F/retroarch/retroarch > /tmp/x && cp /tmp/x $F/retroarch/retroarch
[ "$3" = nopause ] && sed -i "/^killall -STOP/d" $F/retroarch/start.sh && python3 -I /test/launch/nopause.py $F/cubegm/cores/libemu_vrt.so
[ -n "$SETTINGS" ] && printf "$SETTINGS" > $F/retroarch/menu/settings.txt
echo 1 > $F/retroarch/menu/tutorial.txt      # seen already
[ -n "$ACH" ] && cp -r /b/achieve/$ACH $F/retroarch/achievements      # ACH=trial250: achievements
[ -n "$ACHOFF" ] && echo achieve=0 >> $F/retroarch/menu/settings.txt
[ -n "$LOCK" ] && { cp /b/lock/front $F/retroarch/menu/; cp /port/front/ratings.txt $F/retroarch/menu/; cp /port/launcher/start.sh $F/retroarch/; chmod +x $F/retroarch/start.sh; [ "$LOCK" = none ] || { cp /b/lock/card/retroarch/menu/lock.txt $F/retroarch/menu/; echo $LOCK > $F/retroarch/menu/parental.txt; mkdir -p $F/PS; cp "$F/PS/Cube Game.img" "$F/PS/Cube Game 18+.img"; }; }      # the newest menu, LOCK=none or an age (passcode 0459)
cp $F/cubegm/setting.xml /tmp/before.xml
mkdir -p $R/usr/lib $F/cubegm/usr/lib; cp -d /fw/rootfs/usr/lib/*.so* $R/usr/lib/; cp -d /fw/cubegm/usr/lib/lib{jpeg,png}*.so* $F/cubegm/usr/lib/; [ -n "$MEDIA" ] && { mkdir -p $F/{Photos,Music,Movies,Books}; cp -r /b/samples/Photos /b/samples/Music /b/samples/Books $F/; chmod +x $F/retroarch/menu/media; }
cp /b/fakehw.so /b/launch/emuexec.so $R/; cp /usr/bin/qemu-mipsel-static $R/qemu; ln $R/qemu $R/q/icube; chmod +x $F/cubegm/* $F/retroarch/retroarch; chmod +x $F/retroarch/menu/front 2>/dev/null
cp /b/launch/fake_reboot $R/sbin/reboot; chmod +x $R/sbin/reboot; [ "$FAKE_STANDBY" = refuse ] && touch $R/tmp/refuse
touch $R/dev/fb0; [ -n "$NOHOLD" ] && sed -i "/exec 8<>/d" $F/retroarch/start.sh; mknod -m 666 $R/dev/null c 1 3; mknod -m 666 $R/dev/urandom c 1 9; mount --bind /out/$N $R/out; mount -t proc proc $R/proc
cd $R; export FAKE_NAME=$N FAKE_SCRIPT="$SCRIPT" FAKE_SCRIPTS="$SCRIPTS" HOLD=$([ "$2" = select ] && echo 1 || echo 0) LD_PRELOAD= ; unset LD_PRELOAD
[ -n "$HELD" ] && { python3 -I /test/launch/held.py > /out/$N/held.txt & }      # HELD=1: is the screen ever left without an owner?
[ -n "$BLINK" ] && { python3 -I /test/launch/blink.py $R /out/$N & }
timeout -k 2 50 chroot $R /q/icube -cpu 74Kf -E LD_PRELOAD=/emuexec.so -E LD_LIBRARY_PATH=/lib /mnt/sdcard/cubegm/icube > /out/$N/icube.txt 2>&1 &
for i in $(seq ${WAIT:-48}); do sleep 1; [ -f $R/tmp/test_done ] && break; done
echo "== $N: done after $i s"; cat $R/tmp/reboots 2>/dev/null; cp $R/tmp/ra_log.txt /out/$N/memlog.txt 2>/dev/null; cat /out/$N/launch.txt; cp $F/retroarch/logs/* /out/$N/ 2>/dev/null; cp $R/tmp/heard.raw /out/$N/ 2>/dev/null
mkdir -p /out/$N/opt; cp $F/retroarch/config/*/*.opt /out/$N/opt/ 2>/dev/null
for f in session clock played recent places; do [ -f $F/retroarch/menu/$f.txt ] && { echo "-- $f: $(cat $F/retroarch/menu/$f.txt | tr "\n" "~")"; }; done
grep -aE 'start:|media\] (music|photos|book|cannot|leaving)|== media|^use at|hand back|ended with|^\[front\]|== RetroArch|shared memory|\[ERROR\]|Loaded CD|RAM usage' /out/$N/last.txt; find $F/retroarch/states $F/retroarch/saves -type f -name "*.*" -printf "saved: %P %s bytes\n"; grep -E "savestate_auto|savestate_file" $F/retroarch/retroarch.cfg; grep -aE "\[State\]|SAVESTATE|savestate" /out/$N/last.txt | head; umount $F/cubegm/setting.xml 2>/dev/null; cmp $F/cubegm/setting.xml /tmp/before.xml && echo "settings file on the card unchanged"
[ -n "$ACH" ] && { grep -a '\[achieve\]' /out/$N/last.txt; echo "-- got: $(cat $F/retroarch/achievements/got.txt 2>/dev/null | tr '\n' '~')"; }

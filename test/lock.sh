#!/bin/bash
# inside sf3000-build. lock.sh NAME front|media SCRIPT : /b/lock/card is copied; PRE changes it, POST looks at it
N=$1; R=/tmp/root; M=$R/mnt/sdcard; mkdir -p $R/{lib,tmp,dev,out} $R/mnt; cp -a /b/lock/card $M; cp /b/lock/{front,media} $M/retroarch/menu/; cp /port/front/systems.txt $M/retroarch/menu/; mkdir -p $M/retroarch/cores $M/retroarch/menu/fonts; touch $M/retroarch/cores/pcsx_rearmed_libretro.so; cp /port/media/fonts/*.ttf $M/retroarch/menu/fonts/
cp -d /fw/rootfs/lib/*.so* /fw/rootfs/usr/lib/*.so* /fw/cubegm/usr/lib/lib{jpeg,png}*.so* $R/lib/ 2>/dev/null; cp /b/fakehw.so $R/; cp /usr/bin/qemu-mipsel-static $R/qemu; mknod -m 666 $R/dev/null c 1 3; mount --bind /out $R/out; touch $R/tmp/clock_ok
[ -n "$RUN" ] && printf "$RUN" > $R/tmp/front_run; [ -n "$AT" ] && printf "$AT" > $R/tmp/front_at; [ -n "$PRE" ] && eval "$PRE"
go() { timeout -k 2 55 chroot $R /qemu -cpu 74Kf -E LD_PRELOAD=/fakehw.so -E LD_LIBRARY_PATH=/lib -E FAKE_STEP=33 -E FAKE_TIME=1798300000 -E FAKE_NAME=$N -E FAKE_SCRIPT="$2" /mnt/sdcard/retroarch/menu/$1 $3 $4 $5 > /out/log_$N.txt 2>&1; echo "$N exit $?"; }
if [ "$2" = player ]; then ( sleep 6; python3 - $R/tmp/music.shm 2>/dev/null; kill $(pgrep -f "media player") ) & go media "" player "$3"; else go $2 "$3" $([ -n "$AT" ] && echo media); fi
grep -aE "^\[(front|media|player)\]" /out/log_$N.txt | head -${LINES_:-40}; echo "run: $(tr '\n' '|' < $R/tmp/front_run 2>/dev/null)"; ls $R/tmp | grep lock; cat $R/tmp/lock_tries 2>/dev/null; [ -n "$POST" ] && eval "$POST"; exit 0

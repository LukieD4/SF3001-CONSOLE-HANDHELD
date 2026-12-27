#!/bin/bash
# run.sh NAME SCRIPT [retroarch args...] : inside the container. /fw = firmware copy (read-only), /b = build, /out = results
N=$1; S=$2; shift 2; R=/tmp/root; mkdir -p $R/{lib,usr/lib,tmp,dev,proc,out,mnt/sdcard/retroarch/{cores,info,system,saves,states,playlists,thumbnails}}
cp /fw/rootfs/lib/*.so* $R/lib/; cp /fw/cubegm/cores/libemu_{nes,md,mgba,sfc}.so $R/mnt/sdcard/retroarch/cores/
cp ${RABIN:-/b/retroarch} /port/retroarch.cfg $R/mnt/sdcard/retroarch/; cp /b/fakehw.so $R/; cp /usr/bin/qemu-mipsel-static $R/qemu; cp /b/test.nes $R/mnt/sdcard/; cp /b/testcore*.so $R/mnt/sdcard/retroarch/cores/
cp /b/cores/*.so $R/mnt/sdcard/retroarch/cores/; [ -e /b/cores4/pcsx4all_libretro.so ] && { cp /b/cores4/pcsx4all_libretro.so $R/mnt/sdcard/retroarch/cores/; cp -d /fw/rootfs/usr/lib/libz.so* $R/lib/; cp /b/cores4/crash.so $R/ 2>/dev/null; }; cp /b/modes/cubetest.exe $R/mnt/sdcard/modes.exe 2>/dev/null; cp /b/cubetest.exe /b/cubedisc.* $R/mnt/sdcard/; cp /b/nomemfd.so $R/; echo x > $R/mnt/sdcard/16-bit.colour; echo x > $R/mnt/sdcard/32-bit.colour; cp -r /port/config $R/mnt/sdcard/retroarch/
[ -n "$FAST" ] && sed -i "/skipline/d" $R/mnt/sdcard/retroarch/config/PCSX-ReARMed/PCSX-ReARMed.opt && echo "pcsx_rearmed_gpu_unai_skipline = \"enabled\"" >> $R/mnt/sdcard/retroarch/config/PCSX-ReARMed/PCSX-ReARMed.opt
cp /b/slowcard.so $R/ 2>/dev/null; mkdir -p /out/rec_$N; ln -s /out/rec_$N $R/mnt/sdcard/retroarch/recordings; mknod -m 666 $R/dev/null c 1 3; mknod -m 666 $R/dev/urandom c 1 9; mount --bind /out $R/out; mount -t proc proc $R/proc
if [ -n "$PLAYER" ]; then cp -dn /fw/rootfs/usr/lib/*.so* /fw/cubegm/usr/lib/lib{jpeg,png}*.so* $R/lib/ 2>/dev/null; mkdir -p $R/mnt/sdcard/retroarch/menu $R/mnt/sdcard/Music; cp /b/media/media $R/mnt/sdcard/retroarch/menu/; cp -r /b/samples/Music/* $R/mnt/sdcard/Music/; [ -n "$SETTINGS" ] && printf "$SETTINGS" > $R/mnt/sdcard/retroarch/menu/settings.txt; chroot $R /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /mnt/sdcard/retroarch/menu/media player "$PLAYER" > /out/player_$N.txt 2>&1 & sleep 1.5; fi
if [ -n "$RECORD" ]; then      # stands in for osd.so: starts and stops the recorder when RetroArch asks
 cp /b/record/record_test $R/record.real; chmod 755 $R/record.real; rm -f /out/rec_$N/*; mkfifo $R/tmp/osd; exec 6<>$R/tmp/osd
 ( while read -r l <&6; do echo "asked: $l" >> /out/asked_$N.txt; case $l in "rec on") nice -n 0 chroot $R /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /record.real "/mnt/sdcard/retroarch/recordings/$N.avi" $RECORD 2>> /out/asked_$N.txt & P=$!;; "rec off") kill -TERM $P; wait $P; echo "ended $?" >> /out/asked_$N.txt;; esac; done ) & rm -f /out/asked_$N.txt
fi
cd $R; timeout -k 2 45 chroot $R /qemu -cpu 74Kf -E LD_PRELOAD=/fakehw.so$PRE $XENV -E LD_LIBRARY_PATH=/lib -E HOME=/mnt/sdcard/retroarch -E FAKE_NAME=$N -E FAKE_SCRIPT=$S \
  /mnt/sdcard/retroarch/retroarch --verbose --config /mnt/sdcard/retroarch/retroarch.cfg "$@" > /out/log_$N.txt 2>&1
echo "$N exit code $?"; [ -s $R/tmp/auddec.raw ] && cp $R/tmp/auddec.raw /out/sound_$N.raw; cp $R/tmp/heard.raw /out/heard_$N.raw 2>/dev/null; find $R/mnt/sdcard/retroarch/states $R/mnt/sdcard/retroarch/saves -type f -printf "saved: %P %s bytes\n"
[ -n "$RECORD" ] && { sleep 2; cat /out/asked_$N.txt; ls -l /out/rec_$N; }; exit 0

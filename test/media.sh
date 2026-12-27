#!/bin/bash
# media.sh NAME KIND PATH SCRIPT : run the media program alone on the made-up card. /s = build/samples
N=$1; R=/tmp/root; M=$R/mnt/sdcard; mkdir -p $R/{lib,tmp,dev,out} $M/retroarch/{menu/fonts,screenshots,recordings} $M/{Photos,Music,Movies,Books}
cp -d /fw/rootfs/lib/*.so* /fw/rootfs/usr/lib/*.so* /fw/cubegm/usr/lib/lib{jpeg,png}*.so* $R/lib/ 2>/dev/null; cp /b/media/media $M/retroarch/menu/; cp /b/lang.txt $M/retroarch/menu/; cp /port/media/fonts/*.ttf $M/retroarch/menu/fonts/; cp /b/fakehw.so $R/; cp /usr/bin/qemu-mipsel-static $R/qemu
mkdir -p $M/cubegm; cp /fw/cubegm/{font,Arial_kr}.ttf $M/cubegm/; [ -n "$REAL" ] && { cp /b/cardmedia/font.ttf $M/cubegm/; rmdir $M/{Photos,Music,Movies,Books}; ln -s /b/cardmedia/x /dev/null 2>/dev/null; cp -r /b/cardmedia/{Photo,Music,Movie,Ebook} $M/; } || { cp -r /s/Photos /s/Music /s/Movies /s/Books $M/; cp /s/pdfs/*.pdf $M/Books/; }; cp /s/shots/* $M/retroarch/screenshots/; cp /s/recs/* $M/retroarch/recordings/; mknod -m 666 $R/dev/null c 1 3; mount --bind /out $R/out
for f in places reader film settings; do [ -n "${!f}" ] && printf "${!f}" > $M/retroarch/menu/$f.txt; done; touch $R/tmp/clock_ok
if [ -n "$OSDSEQ" ]; then mkfifo $R/tmp/osd; exec 5<>$R/tmp/osd; cat <&5 > $R/tmp/orders & ( IFS=';'; for q in $OSDSEQ; do sleep ${q%%:*}; echo "${q#*:}" > $R/tmp/osd.state.new; mv $R/tmp/osd.state.new $R/tmp/osd.state; done ) & fi
[ -n "$PRE" ] && eval "$PRE"
[ -n "$FAKEP" ] && { mkdir $R/fake; cp /b/fakeplayer/libffplayer.so $R/fake/; XENV="$XENV -E FAKE_FILM=$FAKEP"; }
printf '%s\n%s\n' "$2" "$3" > $R/tmp/front_run
[ -n "$BLINK" ] && { python3 -I /test/launch/blink.py $R /out & }
timeout -k 2 ${LIMIT:-55} chroot $R /qemu $QEMUX -cpu 74Kf -E LD_PRELOAD=/fakehw.so $XENV -E LD_LIBRARY_PATH=${FAKEP:+/fake:}/lib -E FAKE_STEP=${STEP:-33} -E FAKE_TIME=1798300000 -E FAKE_NAME=$N -E FAKE_SCRIPT="$4" /mnt/sdcard/retroarch/menu/media > /out/log_$N.txt 2>&1
echo "$N exit code $?"; grep -av '^.fake' /out/log_$N.txt | head -${LINES_:-30}; cp $R/tmp/heard.raw /out/heard_$N.raw 2>/dev/null; cd $M/retroarch/menu; tail -n +1 places.txt reader.txt film.txt music.txt 2>/dev/null; [ -f $R/tmp/orders ] && { echo "-- orders"; cat $R/tmp/orders; }; grep -a "^.fake" /out/log_$N.txt | sort | uniq -c | sort -rn | head -${FAKES:-6}
[ -n "$POST" ] && eval "$POST"; exit 0

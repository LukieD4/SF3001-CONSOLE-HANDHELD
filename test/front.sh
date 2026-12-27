#!/bin/bash
# front.sh NAME SCRIPT [boot] [failed] : run the menu alone, with made-up games. /out = build/front_NAME. FILM = ms per picture
N=$1; S=$2; shift 2; R=/tmp/root; M=$R/mnt/sdcard; mkdir -p $R/{lib,tmp,dev,out} $M/retroarch/{cores,menu} $M/{PS,roms,FC,GBA}
cp /fw/rootfs/lib/*.so* $R/lib/; cp ${FRONTBIN:-/b/front/front} $M/retroarch/menu/front; cp /port/front/systems.txt $M/retroarch/menu/; cp /b/lang.txt $M/retroarch/menu/; cp /b/fakehw.so $R/; cp /usr/bin/qemu-mipsel-static $R/qemu
[ -n "$TUTOR" ] || echo 1 > $M/retroarch/menu/tutorial.txt      # TUTOR=1: the first start ever
touch $M/retroarch/cores/pcsx_rearmed_libretro.so; [ -n "$SETTINGS" ] && [[ $SETTINGS = *psx=* ]] && touch $M/retroarch/cores/pcsx4all_libretro.so; [ -n "$MORE" ] && touch $M/retroarch/cores/{fceumm,gpsp}_libretro.so
if [ -z "$EMPTY" ]; then
for g in "Amber Coast (Europe)" "Brass Lantern (USA) (Disc 1)" "Brass Lantern (USA) (Disc 2)" "Café Orbital (France)" "Copper Rally 2 (Europe) (En,Fr,De,Es,It)" "Harbour Lights (Europe) (En,Fr,De)" "Midnight Tram (Japan)" "Night Ferry (Europe)" "Paper Kingdoms (USA)" "Signal Lost (Europe) (Rev 1)" "The Extraordinarily Long Adventures of the Clockwork Lighthouse Keeper (Europe)" "Zephyr (USA)"; do echo x > "$M/PS/$g.cue"; truncate -s 20M "$M/PS/$g.bin"; done
truncate -s 9M "$M/PS/Zephyr (USA) (Track 2).bin"; echo x > "$M/roms/Quiet Valley (Europe).iso"; truncate -s 1M "$M/roms/other console.bin"; echo x > "$M/roms/readme.txt"; echo x > "$M/roms/.hidden.iso"; mkdir "$M/PS/Set"; echo x > "$M/PS/Set/Old Kiln (USA).chd"
echo x > "$M/FC/Pixel Pond.nes"; echo x > "$M/GBA/Tiny Tides (Europe).gba"
[ -n "$RECENT" ] && printf 'pcsx_rearmed_libretro.so\t/mnt/sdcard/PS/Night Ferry (Europe).cue\npcsx_rearmed_libretro.so\t/mnt/sdcard/PS/Gone (USA).cue\npcsx_rearmed_libretro.so\t/mnt/sdcard/PS/Amber Coast (Europe).cue\n' > $M/retroarch/menu/recent.txt
fi
if [ -n "$MEDIA" ]; then mkdir -p $M/Photos/Trip $M/Music/"Harbour Band" $M/Movies/Series $M/Books $M/retroarch/{screenshots,records}
 for f in Photos/one.jpg Photos/Trip/two.png Music/"Harbour Band"/"01 Low Tide.mp3" Music/"Harbour Band"/"02 Slack Water.flac" Music/Alone.ogg Music/notes.txt "Movies/The Long Ferry.mp4" Movies/Series/"Episode 1.mkv" "Books/A Winter Tide.epub" Books/Manual.pdf Books/letter.txt retroarch/screenshots/"Zephyr 2026-12-26 21.03.18.png" "retroarch/records/Night Ferry.avi"; do echo x > "$M/$f"; done
 printf '1925.0 1,3\t/mnt/sdcard/Movies/The Long Ferry.mp4\n6\t/mnt/sdcard/Books/Manual.pdf\n0.4 0\t/mnt/sdcard/Books/A Winter Tide.epub\n' > $M/retroarch/menu/places.txt; fi
cp -d /fw/rootfs/usr/lib/lib{freetype,z}.so* $R/lib/; mkdir -p $M/cubegm $M/retroarch/menu/fonts; cp /port/media/fonts/*.ttf $M/retroarch/menu/fonts/; cp /fw/cubegm/{font,Arial_kr}.ttf $M/cubegm/
[ -n "$REAL" ] && { cp /b/cardmedia/font.ttf $M/cubegm/; cp -r /b/cardmedia/{Photo,Music,Movie,Ebook} $M/; }
[ -n "$FRONTAT" ] && printf "$FRONTAT" > $R/tmp/front_at
[ -n "$MANY" ] && for i in $(seq 3000); do echo x > "$M/PS/$(printf '\\x%x' $((65 + i % 26)))ame $i (Europe).iso"; done
[ -n "$SETTINGS" ] && printf "$SETTINGS" > $M/retroarch/menu/settings.txt; mkdir -p $M/retroarch/config/PCSX-ReARMed; cp /port/config/PCSX-ReARMed/PCSX-ReARMed.opt $M/retroarch/config/PCSX-ReARMed/
mknod -m 666 $R/dev/null c 1 3; mount --bind /out $R/out; cd $R
if [ -n "$RECORD" ]; then cp /b/record/record_test $R/record.real; cp /b/record/rec_run $M/retroarch/menu/record; chmod 755 $R/record.real $M/retroarch/menu/record; rm -f /out/*.avi; fi
for f in clock.txt played.txt session.txt favourites.txt; do v=${f%.txt}; [ -n "${!v}" ] && printf "${!v}" > $M/retroarch/menu/$f; done
if [ -n "$OSDSEQ" ]; then mkfifo $R/tmp/osd; exec 5<>$R/tmp/osd; rm -f /out/orders_$N.txt; cat <&5 > /out/orders_$N.txt &      # OSDSEQ="seconds:state;seconds:state"
 ( IFS=';'; for q in $OSDSEQ; do sleep ${q%%:*}; echo "${q#*:}" > $R/tmp/osd.state.new; mv $R/tmp/osd.state.new $R/tmp/osd.state; done ) & fi
if [ -n "$REALOSD" ]; then      # the real service with our library beside the menu, with its own buttons
 mkdir -p $R/osd $R/sys/block/mmcblk0; cp /fw/rootfs/usr/lib/*.so* $R/lib/ 2>/dev/null; cp /b/osd/joys.so /b/osd/osd.so /b/osd/see.so /b/battery/cubevol $R/osd/; chmod 755 $R/osd/cubevol
 env LIGHT=1 OSD_ANY=1 END=${END:-20000} SHOTS="$SHOTS" SCRIPT="$REALOSD" ORDERS="$ORDERS" SLEEP=15000 unshare -i chroot $R /qemu $OSDQ -cpu 74Kf -E LD_PRELOAD=/osd/osd.so:/osd/see.so:/osd/joys.so -E LD_LIBRARY_PATH=/lib /osd/cubevol > /out/osd_$N.txt 2>&1 &
 for i in $(seq 50); do [ -d $R/tmp/joy_key ] && break; sleep .1; done      # on the console this service is there first too
fi
[ -n "$PARKED" ] && { mkdir -p $R/proc; mount --bind /proc $R/proc; sleep 100 & printf '%s\n/mnt/sdcard/retroarch/cores/pcsx_rearmed_libretro.so\n%s\n' $! "$PARKED" > $R/tmp/parked; }      # PARKED="/mnt/sdcard/PS/x.cue": a game that sleeps
[ -n "$LISTS" ] && { mkdir -p $M/retroarch/achievements; touch $M/retroarch/achievements/games.txt; }      # LISTS=1: there are achievement lists
[ -n "$TUNE" ] && echo $TUNE > $M/retroarch/menu/music.txt
if [ -n "$PLAYER" ]; then cp -dn /fw/rootfs/usr/lib/*.so* /fw/cubegm/usr/lib/lib{jpeg,png}*.so* $R/lib/ 2>/dev/null; cp /b/media/media $M/retroarch/menu/; mkdir -p $M/Music; cp -r /b/samples/Music/* $M/Music/ 2>/dev/null; chroot $R /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /mnt/sdcard/retroarch/menu/media player "$PLAYER" > /out/player_$N.txt 2>&1 & sleep 1.5; fi
timeout -k 2 55 chroot $R /qemu -cpu 74Kf -E LD_PRELOAD=/fakehw.so $XENV -E LD_LIBRARY_PATH=/lib -E FAKE_NAME=$N -E FAKE_SCRIPT="$S" ${FILM:+-E FRONT_FILM=$FILM} /mnt/sdcard/retroarch/menu/front "$@" > /out/log_$N.txt 2>&1
echo "$N exit code $?"; grep -a '^\[front\]' /out/log_$N.txt; echo "-- run file"; cat $R/tmp/front_run 2>/dev/null; echo "-- place"; cat $R/tmp/front_at 2>/dev/null; echo "-- menu files"; cd $M/retroarch/menu; tail -n +1 recent.txt settings.txt 2>/dev/null; [ -s $R/tmp/auddec.raw ] && cp $R/tmp/auddec.raw /out/sound_$N.raw; cp $R/tmp/heard.raw /out/heard_$N.raw 2>/dev/null; cat $R/tmp/front.cfg; diff /port/config/PCSX-ReARMed/PCSX-ReARMed.opt $M/retroarch/config/PCSX-ReARMed/PCSX-ReARMed.opt && echo "options unchanged"; [ -n "$REALOSD" ] && { echo "-- service"; grep -aE "@|osd" /out/osd_$N.txt | grep -v "light "; cp $R/tmp/shot_*.raw /b/look/ 2>/dev/null; for f in $R/tmp/shot_*.raw; do cp $f /out/over_$(basename $f); done; }; if [ -n "$RECORD" ]; then sleep 1; cp $M/retroarch/recordings/*.avi /out/; grep -a "record" $R/tmp/osd.log; fi; for f in $M/retroarch/screenshots/*.png; do [ $(stat -c %s "$f") -gt 99 ] && cp "$f" /out/taken_$N.png; done; [ -n "$OSDSEQ" ] && { echo "-- orders"; cat /out/orders_$N.txt; }; for f in clock played session favourites; do [ -f $f.txt ] && { echo "-- $f"; cat $f.txt; }; done; grep -a "^.fake" /out/log_$N.txt | sort | uniq -c | sort -rn | head -12; exit 0

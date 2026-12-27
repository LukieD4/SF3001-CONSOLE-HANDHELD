#!/bin/bash
# osd7.sh : hold R2 + Start for a recording: starting, stopping, a short press meanwhile, menu to game, films, a full card, an empty battery, a restart of the service
export OSD=1 HEADN=40 SHOW='osd\]|error|end,'; cd /tmp; gcc -static -O1 -o stub /test/rec_stub.c; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" > /dev/null
prep() { R=/tmp/see_$1; mkdir -p $R/tmp $R/mnt/sdcard/retroarch/menu; cp stub $R/mnt/sdcard/retroarch/menu/record; [ -n "$2" ] && printf "$2" > $R/tmp/front_run; [ -n "$3" ] && echo $3 > $R/code; [ -n "$4" ] && echo $4 > $R/secs; return 0; }
go() { bash /test/battery/see.sh $1 /b/battery/cubevol $2 "$3" "$4" > o_$1 2>&1; }
HOLD="0:158:0,3000:158:0:11,3100:158:0:11:9,4600:158:0,7000:158:0:11:9,7300:158:0,10000:158:0:11:9,11500:158:0"
prep hold '/mnt/sdcard/retroarch/cores/x.so\n/mnt/sdcard/PS/Zephyr (Europe).cue\n'; go hold 14000 5000,11500 "$HOLD" &
prep film 'movie\n/a.mp4\n'; ORDERS="500:menu 1" go film 9000 1 "0:158:0,3000:158:0:11:9,4600:158:0" &
prep switch '/mnt/sdcard/retroarch/cores/x.so\n/mnt/sdcard/PS/Zephyr (Europe).cue\n'; ORDERS="500:menu 1;6000:menu 0;6500:menu 1;9000:menu 0" go switch 19000 1 "0:158:0,3000:158:0:11:9,4600:158:0,16000:158:0:11:9,17500:158:0" &
prep music 'music\n/mnt/sdcard/Music/a.mp3\n'; ORDERS="500:menu 1;6000:menu 0;9500:menu 1" go music 15000 1 "0:158:0,3000:158:0:11:9,4600:158:0,12000:158:0:11:9,13500:158:0" &
prep alone; ORDERS="500:menu 1;6000:menu 0" go alone 15000 1 "0:158:0,3000:158:0:11:9,4600:158:0,12000:158:0:11:9,13500:158:0" &
prep intofilm 'movie\n/a.mp4\n'; ORDERS="3000:rec on;6000:menu 1" go intofilm 9000 1 "0:158:0" &
prep full '' 6 3; go full 9000 1 "0:158:0,3000:158:0:11:9,4600:158:0" &
prep long '' 7 3; ORDERS="3000:rec on;9500:rec off" go long 12000 1 "0:158:0" &
prep fails '' 4 2; ORDERS="3000:rec on" go fails 8000 1 "0:158:0" &
prep offon; ORDERS="3000:rec on;5000:rec off;5020:rec on;8000:rec off" go offon 10000 1 "0:158:0" &
prep empty; ORDERS="22000:rec on" go empty 34000 1 "0:126:0" & wait
for n in hold film switch music alone intofilm full long fails offon empty; do echo "== $n"; grep -v "ready\|charger sig\|buttons f" o_$n; ls /tmp/see_$n/mnt/sdcard/retroarch/{recordings,screenshots} 2>/dev/null | grep -v ":$" | grep .; ls /tmp/see_$n/tmp/rec.on 2>/dev/null; done

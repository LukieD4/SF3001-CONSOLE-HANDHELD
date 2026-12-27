#!/bin/bash
# osd8.sh : L2 + volume (music only) against the volume buttons alone, in the menu and in games; and a card pulled out and put back faster than the check looks
export OSD=1 STATE=1 HEADN=400 VALUES=1 SHOW='tune|osd\]|value 8001|error|RESTART|volume button'; cd /tmp; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" > /dev/null
prep() { R=/tmp/see_$1; mkdir -p $R/tmp $R/mnt/sdcard/retroarch/menu; [ -n "$2" ] && printf "$2" > $R/tmp/front_run; return 0; }
shm() { python3 - $1 $2 <<'PY'
import struct,sys
HEAD=20*4+900+900+160+160+152+8; b=bytearray(HEAD+(128<<10)*4)
struct.pack_into('<Ii',b,0,0x31535553,int(sys.argv[2])); struct.pack_into('<IIiii',b,8,1000,0,1,0,200); struct.pack_into('<ii',b,HEAD-8,100,200); open(sys.argv[1],'wb').write(b)
PY
}
look() { python3 - /tmp/see_$1/tmp/music.shm <<'PY'
import struct,sys
b=open(sys.argv[1],'rb').read(2400); H=20*4+900+900+160+160+152+8; print('player: loud',struct.unpack_from('<i',b,24)[0],'volume, game',struct.unpack_from('<ii',b,H-8))
PY
}
go() { bash /test/battery/see.sh $1 /b/battery/cubevol $2 "$3" "$4" > o_$1 2>&1; }
UP=$1 DN=$2
prep main; ORDERS="500:menu 1" go main 9000 3500 "0:158:0,2500:158:0:$DN,3600:158:0" &
prep music; echo 30 > /tmp/see_music/mnt/sdcard/retroarch/menu/music.txt; ORDERS="500:menu 1" go music 12000 3400,4300,7500 "0:158:0,2000:158:0:7,2500:158:0:7:$UP,3500:158:0:$UP,4500:158:0,6500:158:0:$UP,7400:158:0" &
prep edges; echo 97 > /tmp/see_edges/mnt/sdcard/retroarch/menu/music.txt; ORDERS="500:menu 1;7000:tune 40;9000:tune 0" go edges 12000 3300 "0:158:0,2000:158:0:7:$UP,3400:158:0" &
prep game '/mnt/sdcard/retroarch/cores/x.so\n/a.cue\n'; ORDERS="500:menu 0" go game 8000 3400 "0:158:0,2000:158:0:7,2500:158:0:7:$DN,3500:158:0" &
prep gametune '/mnt/sdcard/retroarch/cores/x.so\n/a.cue\n'; shm /tmp/see_gametune/tmp/music.shm 1; ORDERS="500:menu 0" go gametune 10000 3400 "0:158:0,2000:158:0:7,2500:158:0:7:$DN,3500:158:0" &
prep swap; D=$(stat -c %d /tmp/see_swap/mnt/sdcard); N=/sys/dev/block/$((D >> 8 & 4095)):$(((D & 255) | (D >> 12 & 1048320))); mkdir -p /tmp/see_swap/sys/dev/block; ln -s ../../devices/mmcblk0 /tmp/see_swap$N; CARDNO=$N ORDERS="5000:card 2" go swap 12000 6500 "0:158:0" &
prep pull; ln -s x /tmp/see_pull/dummy; ORDERS="5000:card 0;8000:card 1" go pull 13000 6500 "0:158:0" & wait
for n in main music edges game gametune swap pull; do echo "== $n"; grep -a "value 8001080b\|volume button held" o_$n | awk '/held/{if(k)print "  main volume set",k,"times"; k=0; print "  -- " $1; next} {k++} END{if(k)print "  main volume set",k,"times"}'; grep -av "value\|charger sig\|state\|held\|ready\|buttons f" o_$n | cut -c1-140; grep -ao "tune [0-9]*" o_$n | uniq | xargs | cut -c1-60; echo "file: $(cat /tmp/see_$n/mnt/sdcard/retroarch/menu/music.txt 2>/dev/null)"; [ -f /tmp/see_$n/tmp/music.shm ] && look $n; done

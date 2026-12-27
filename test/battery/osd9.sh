#!/bin/bash
# osd9.sh UP DOWN : volume + shoulder buttons as the user's console is wired (L2 = pin 16, not in the buttons word). L1 / R1 come from JOYS "ms:hex"
export OSD=1 STATE=1 HEADN=400 VALUES=1 LIGHT=1 SHOW='.'; cd /tmp; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" > /dev/null; UP=$1 DN=$2
prep() { R=/tmp/see_$1; mkdir -p $R/tmp $R/mnt/sdcard/retroarch/menu; [ -n "$2" ] && printf '/mnt/sdcard/retroarch/cores/x.so\n/a.cue\n' > $R/tmp/front_run; return 0; }
shm() { python3 - /tmp/see_$1/tmp/music.shm <<'PY'
import struct,sys
H=80+900+900+160+160+152+8; b=bytearray(H+(128<<10)*4); struct.pack_into('<Ii',b,0,0x31535553,1); struct.pack_into('<IIiii',b,8,1000,0,1,0,200); struct.pack_into('<ii',b,H-8,100,200); b[80+1800:80+1804]=b'Song'; open(sys.argv[1],'wb').write(b)
PY
}
look() { python3 - /tmp/see_$1/tmp/music.shm <<'PY'
import struct,sys
b=open(sys.argv[1],'rb').read(2400); H=80+900+900+160+160+152+8; u=lambda o: struct.unpack_from('<i',b,o)[0]; print('  player: playing',u(16),'order',{0:'none',1:'NEXT',2:'PREVIOUS',5:'STOP'}.get(u(48),u(48)),'chords',u(H-12),'music volume',u(H-8))
PY
}
go() { bash /test/battery/see.sh $1 /b/battery/cubevol ${3:-6500} 3300 "$2" > o_$1 2>&1; }
O0="500:menu 0" O1="500:menu 1"
prep l2menu; ORDERS=$O1 go l2menu "0:158:0,2000:158:0:16,2500:158:0:16:$DN,3500:158:0" &
prep l2game g; ORDERS=$O0 go l2game "0:158:0,2000:158:0:16,2500:158:0:16:$DN,3500:158:0" &
prep l2both g; ORDERS=$O0 go l2both "0:158:0,2000:158:0:16:$DN,3500:158:0" &
prep l2pin7; ORDERS=$O1 go l2pin7 "0:158:0,2000:158:0:7,2500:158:0:7:$DN,3500:158:0" &
prep r2; ORDERS=$O1 go r2 "0:158:0,2000:158:0:11,2500:158:0:11:$DN,3500:158:0" &
prep plain; ORDERS=$O1 go plain "0:158:0,2500:158:0:$DN,3500:158:0" & wait
S() { prep $1 g; shm $1; ORDERS=$O0 JOYS="$2" go $1 "$3"; }
S next "2000:400,3500:0" "0:158:0,2500:158:0:$UP,2800:158:0" & S back "2000:400,3500:0" "0:158:0,2500:158:0:$DN,2800:158:0" & S pause "2000:800,3500:0" "0:158:0,2500:158:0:$UP,2800:158:0" & S stop "2000:800,3500:0" "0:158:0,2500:158:0:$DN,2800:158:0" &
S thrice "2000:400,4500:0" "0:158:0,2300:158:0:$UP,2600:158:0,2900:158:0:$UP,3200:158:0,3500:158:0:$UP,3800:158:0" & S late "3200:400,3500:0" "0:158:0,2000:158:0:$UP,4500:158:0" & S lag "2600:400,3500:0" "0:158:0,2500:158:0:$UP,3000:158:0" &
prep nomusic g; ORDERS=$O0 JOYS="2000:400,3500:0" go nomusic "0:158:0,2500:158:0:$DN,3500:158:0" & wait
for n in l2menu l2game l2both l2pin7 r2 plain next back pause stop thrice late lag nomusic; do echo "== $n: main volume set $(grep -ac 'value 8001080b' o_$n) times; light $(grep -ao ' light [0-9]*' o_$n | uniq | awk '{print $2}' | sed -n '1p;$p' | xargs); music $(grep -ao 'tune [0-9]*' o_$n | uniq | awk '{print $2}' | sed -n '1p;$p' | xargs); $(grep -a 'exit' o_$n | tail -1)"; grep -a "L2 is pin\|end," o_$n | cut -c1-100; [ -f /tmp/see_$n/tmp/music.shm ] && look $n; done; grep -a "pins:" o_l2menu

#!/bin/bash
# brightness kept (normal and low power), battery number without jumps, card out while asleep / awake / in a game. WHICH=new|old, PART=light|bat|card
export OSD=1 STATE=1 HEADN=60 SHOW='state|osd\]|RESTART|error|order|end,|light'; cd /tmp; [ "$WHICH" = old ] && export OSDBIN=/b/old/osd.v10.so
bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
prep() { mkdir -p /tmp/see_$1/mnt/sdcard/retroarch/menu /tmp/see_$1/dev /tmp/see_$1/proc; [ -n "$2" ] && echo "$2" > /tmp/see_$1/mnt/sdcard/retroarch/menu/light.txt; }
s() { n=$1; e=$2; sh=$3; sc=$4; bash /test/battery/see.sh $n /b/battery/cubevol $e $sh "$sc" > /tmp/o_$n 2>&1; echo "light.txt: $(cat /tmp/see_$n/mnt/sdcard/retroarch/menu/light.txt 2>&1)" >> /tmp/o_$n; }
B="0:158:0"
case $PART in
light)	export LIGHT=
	prep game; ORDERS="500:light 60;600:low on;9000:menu 1" s game 13000 1 "$B,3000:158:0:12:11,3600:158:0" &      # low power, the shortcut in a game, back to the menu
	prep norm; ORDERS="500:light 60" s norm 9000 1 "$B,3000:158:0:12:11,3600:158:0" &
	prep next "45 20"; ORDERS="6000:low on;8000:cap 50;10000:low off" s next 13000 1 "$B" &;;      # the next power-on
bat)	export SHOW='state|end,' HEADN=2000 RATE=60; T=$(cat /b/look/bat_script.txt); s replay 2400000 1 "$T" & s plug 1500000 1 "0:143:0,300000:147:60,900000:142:0" & s plugfall 1500000 1 "0:144:60/0.4" & s red 1500000 1 "0:139:0/0.35" & mkdir -p /tmp/see_sag/tmp /tmp/see_long/tmp; printf "movie\n/x\n" > /tmp/see_sag/tmp/front_run; echo "/mnt/sdcard/retroarch/cores/x.so" > /tmp/see_long/tmp/front_run
	ORDERS="60000:menu 0;150000:menu 1" s sag 900000 1 "0:140:0,60000:139:0,150000:140:0" & ORDERS="60000:menu 0;900000:menu 1" s long 1500000 1 "0:140:0,60000:139:0/0.2,900000:137:0/0.2" &;;
charge)	export SHOW='state|osd\]|end,' HEADN=400 RATE=60; P=60
	s weakplug 900000 1 "0:144:60/0.45" &      # as in the log of run 12: the sign is on, the battery falls
	s goodplug 900000 1 "0:138:0,60000:143:60/-0.4,600000:144:0" &
	s pulled 600000 1 "0:143:60,120000:142:0" &
	s lowplug 1500000 1 "0:136:60/0.35" &;;
card)	export JOYS="1:0"
	prep slept; JOYS="1:0,12000:2000,12200:0" ORDERS="1000:sleep 1;3000:card 0;40000:card 1" RATE=2 LIGHT=1 s slept 46000 4500,13500,41500 "$B" &
	prep awake; JOYS="1:0,45000:2000,45300:0" ORDERS="3000:card 0;70000:card 1" RATE=3 LIGHT=1 s awake 76000 6000,40000,46500,64000 "$B" &
	prep tune; ORDERS="1000:sleep 1;2000:toast note|Night Ferry|x;5000:sleep 0;6000:toast note|Harbour|y" LIGHT=1 s tune 9000 2500,7500 "$B" &
	prep out; mount -t proc proc /tmp/see_out/proc; cp $(which sleep) /tmp/retroarch; /tmp/retroarch 100 & G=$!
	ORDERS="3000:card 0" RATE=3 s out 40000 1 "$B" & sleep 22; echo "the game: $(sed -n 3p /proc/$G/status)"; kill -9 $G; umount /tmp/see_out/proc;;
esac
wait; for f in /tmp/o_*; do echo "=== $f"; cat $f; done

#!/bin/bash
# low power mode, drain, charger, brightness shortcut, headphones. RATE makes long waits short
export OSD=1 STATE=1 HEADN=70 SHOW='state|osd|RESTART|error|order|end,|light'; cd /tmp
bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
s() { n=$1; e=$2; sh=$3; sc=$4; bash /test/battery/see.sh $n /b/battery/cubevol $e $sh "$sc" > /tmp/o_$n 2>&1 & }
RATE=8 LIGHT= s osd_low 150000 60000 "0:158:0,20000:137:0,90000:137:60"
RATE=60 s osd_drain 1500000 1 "0:158:0/0.65"
RATE=60 s osd_steady 1500000 1 "0:158:0/0.15"
RATE=60 s osd_heavier 1500000 1 "0:158:0,600000:153:0"
LIGHT=1 s osd_key16 9000 4000,6500 "0:158:0,2000:158:0:12:16,5000:158:0"
LIGHT=1 s osd_key11 9000 4000 "0:158:0,2000:158:0:12:11,5000:158:0"
ORDERS="1000:light 70;3000:low on;7000:light 50;9000:low off;13000:dim 1;14000:dim 0;15000:sleep 1;16000:sleep 0" s osd_hand 18000 5000 "0:158:0"
wait; for f in /tmp/o_*; do echo "=== $f"; cat $f; done; echo == drain log; tail -n +1 /b/look/osd_drain.osdlog | head -30

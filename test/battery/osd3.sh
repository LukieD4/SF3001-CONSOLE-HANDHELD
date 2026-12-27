#!/bin/bash
# which shoulder button is which, battery scale at the red level, how much the service prints; leaves see.so for the joint test
export OSD=1 STATE=1 HEADN=12 SHOW='osd|RESTART|error|order|end,'; cd /tmp
bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null; cp /tmp/see.so /b/osd/see.so
s() { n=$1; e=$2; sh=$3; sc=$4; bash /test/battery/see.sh $n /b/battery/cubevol $e $sh "$sc" > /tmp/o_$n 2>&1; echo "printed lines: $(wc -l < /tmp/see_$n/log)" >> /tmp/o_$n; }
s hold16 1500 1 "0:158:0:16" & s hold11 1500 1 "0:158:0:11" &
RATE=8 s low2 160000 1 "0:158:0,20000:135:0,100000:135:60" &
SLEEP=20000 s quiet 10000 1 "0:158:0" &
OSDBIN=/nothing s nolib 1500 1 "0:158:0" &
ORDERS="0:toast a|Long title of a game that goes on and on, far past the edge of the screen, Disc 2|and small text;200:toast;300:light;400:rubbish line;500:toast x|;600:light 999" s odd 14000 3000 "0:158:0" &
wait; for f in /tmp/o_*; do echo "=== $f"; cat $f; done; sort /tmp/see_quiet/log | cut -c1-60 | uniq -c | sort -rn | head -5; cat /b/look/low2.osdlog | grep -v " min "

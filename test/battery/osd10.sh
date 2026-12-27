#!/bin/bash
# osd10.sh : messages that pile up. Only the newest about the same thing may show; achievements wait their turn. Pictures -> /b/look/q_*.raw
export OSD=1 STATE= HEADN=60 SHOW='message|picture is|@.*order'; cd /tmp; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" > /dev/null
go() { mkdir -p /tmp/see_$1/tmp /tmp/see_$1/mnt/sdcard/retroarch/menu; ORDERS="$2" bash /test/battery/see.sh $1 /b/battery/cubevol 12000 "$3" "0:158:0" > o_$1 2>&1; }
go q_songs "1000:toast note|Song one|A;1300:toast note|Song two|B;1600:toast note|Song three|C;1900:toast note|Song four|D" 1200,1500,2100,5000,6200 &
go q_mixed "1000:toast heart|First minute|Achievement;1200:toast note|Song one|A;1300:toast heart|Ten minutes|Achievement;1500:toast note|Song two|B;1600:toast note|Music paused|Song two" 1400,3600,6000,8500,11500 &
go q_turn "1000:toast note|Song one|A;2000:turn 1;3000:toast note|Song two|B;8500:turn 0" 1500,2300,3300,7500,9500 & wait
for n in q_songs q_mixed q_turn; do echo "== $n"; cat o_$n | cut -c1-150; done

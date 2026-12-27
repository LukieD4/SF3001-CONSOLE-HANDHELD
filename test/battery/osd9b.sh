#!/bin/bash
export STATE=1 HEADN=400 VALUES=1 LIGHT=1 SHOW='.' OSD=1; cd /tmp; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" > /dev/null
p() { mkdir -p /tmp/see_$1/tmp /tmp/see_$1/mnt/sdcard/retroarch/menu; }
p old; OSDBIN=/b/old/osd.v19.so ORDERS="500:menu 1" bash /test/battery/see.sh old /b/battery/cubevol 6500 3300 "0:158:0,2000:158:0:16,2500:158:0:16:12,3500:158:0" > o_old 2>&1 &
p oldword; OSDBIN=/b/old/osd.v19.so ORDERS="500:menu 1" bash /test/battery/see.sh oldword /b/battery/cubevol 5000 3300 "0:158:0,2000:158:0:16" > o_oldword 2>&1 &
p word; ORDERS="500:menu 1" bash /test/battery/see.sh word /b/battery/cubevol 5000 3300 "0:158:0,2000:158:0:16" > o_word 2>&1 & wait
for n in old oldword word; do echo "$n: light $(grep -ao ' light [0-9]*' o_$n | uniq | awk '{print $2}' | xargs | cut -c1-60); music $(grep -ao 'tune [0-9]*' o_$n | uniq | tail -1); $(grep -a 'end,' o_$n | grep -o 'buttons word.*')"; done

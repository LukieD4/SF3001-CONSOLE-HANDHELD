#!/bin/bash
# first look at the messages: pictures and a log
export OSD=1 HEADN=60 STATE=1; cd /tmp
bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
ORDERS="1500:toast heart|Welcome back|Copper Rally 2, 1 h 25 min played;1600:toast sun|Brightness 60%;1700:toast clock|Clock not set|Set it in Settings, then Clock" bash /test/battery/see.sh osd_toast /b/battery/cubevol 14000 1560,1650,2600,6600,10500,13500 "0:158:0" &
LIGHT=1 HEADN=80 ORDERS="1000:light 30;4000:card 0;8000:card 1" bash /test/battery/see.sh osd_card /b/battery/cubevol 13000 6000,9500 "0:158:0,2000:158:60" &
wait

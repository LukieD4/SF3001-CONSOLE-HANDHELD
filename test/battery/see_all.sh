B=$1; P=$2; V=/test/battery/see.sh; export SLEEP=4000 HEADN=3
$V ${P}_warm /b/battery/cubevol 200 100 "0:180:0" >/dev/null 2>&1
i=0; for r in 180:0 160:0 150:0 140:0 130:0 150:100; do i=$((i+1)); $V ${P}_b$i $B 7000 1500,5600,6900 "0:$r" >/tmp/o$i & done
SLEEP=1000 $V ${P}_warn $B 22000 1500,18000,18300,18700,19000,19400,21900 "0:120:0" >/tmp/ow &
T=1120,1150,1190,1230,1270,1310,1350,1400,1500,1600,2300,3020,3035,3060,3090,3130,3200,3300,3400,3500,4500,7500
$V ${P}_vol $B 7600 $T "0:180:0,1000:180:0:12,3000:180:0:13,4000:180:0" >/tmp/ov &
$V ${P}_bri $B 7600 $T "0:180:0,1000:180:0:12:11,3000:180:0:13:11,4000:180:0" >/tmp/obr &
wait; cat /tmp/o?; cat /tmp/ov /tmp/obr; for k in vol bri; do cp /tmp/see_${P}_$k/log /b/look/${P}_$k.log; od -An -i /tmp/see_${P}_$k/tmp/backlight; done

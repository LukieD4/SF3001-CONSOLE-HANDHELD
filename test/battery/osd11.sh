#!/bin/bash
# osd11.sh : names with accents and in other scripts in a message -> /b/look/acc_*.raw
export OSD=1 STATE= HEADN=60 SHOW='message'; cd /tmp; mkdir -p /tmp/see_acc/tmp; ORDERS="1000:toast note|Music paused|Midnight Tram – déjà vu;3500:toast note|Ночной поезд 2|ライト (live)" bash /test/battery/see.sh acc /b/battery/cubevol 6000 2500,4500 "0:158:0"

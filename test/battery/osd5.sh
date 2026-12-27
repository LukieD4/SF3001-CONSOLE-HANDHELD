#!/bin/bash
# empty battery: what is on screen and when, without and with the library (two runs each, to see the natural spread)
cd /tmp; export HEADN=0; T=5000,5500,6000,6500,7000,7500,8000,8500,9000; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
for k in a1 a2; do bash /test/battery/see.sh e_$k /b/battery/cubevol 9500 $T "0:120:0" >/dev/null 2>&1 & done
for k in b1 b2; do OSD=1 bash /test/battery/see.sh e_$k /b/battery/cubevol 9500 $T "0:120:0" >/dev/null 2>&1 & done; wait
python3 - <<'P'
for t in range(5000,9500,500):
    o=[]
    for k in ('a1','a2','b1','b2'):
        d=open(f'/b/look/e_{k}_{t:05d}.raw','rb').read(); f=lambda x0,x1,y0,y1: any(any(d[(y*854+x0)*4:(y*854+x1)*4]) for y in range(y0,y1))
        o.append(f"{k}: icon {int(f(771,854,0,40))} clock {int(f(690,771,0,40))} warning {int(f(300,554,80,400))}")
    print(t,' | '.join(o))
P
rm -f /b/look/e_*

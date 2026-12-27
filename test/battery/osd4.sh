#!/bin/bash
# the stock pictures must look the same with our library loaded; and what the library costs
cd /tmp; export HEADN=0; bash /test/battery/see.sh warm /b/battery/cubevol 300 200 "0:158:0" >/dev/null
O="0:toast"
one() { n=$1; e=$2; sh=$3; sc=$4
 bash /test/battery/see.sh a_$n /b/battery/cubevol $e $sh "$sc" >/dev/null 2>&1 &
 OSD=1 ORDERS="$O" bash /test/battery/see.sh b_$n /b/battery/cubevol $e $sh "$sc" >/dev/null 2>&1 & wait
 for s in ${sh//,/ }; do f=$(printf %05d $s).raw; r=$(python3 -c "import sys; a,b=[bytearray(open(x,'rb').read()) for x in sys.argv[1:]]; [d.__setitem__(slice((y*854+690)*4,(y*854+771)*4),bytes(324)) for d in (a,b) for y in range(12,36)]; print('same' if a==b else 'DIFFERENT')" /b/look/a_${n}_$f /b/look/b_${n}_$f); [ $(tr -d '\0' < /b/look/a_${n}_$f | wc -c) -gt 0 ] && c=picture || c=empty; echo "$n at $s: $r ($c)"; done; }
one full 9000 2500,8000 "0:165:0" & one q75 4000 2500 "0:158:0" & one half 4000 2500 "0:149:0" & one low 6000 2500,3500,4500 "0:135:0" & one charge 6000 2500,3500 "0:150:60" &
wait
one vol 5000 3500 "0:158:0,2000:158:0:13" & one light 5000 3900 "0:158:0,2000:158:0:12:11,4500:158:0" & one empty 9000 6500,7000,7500,8000 "0:120:0" &
wait
t() { /usr/bin/env bash -c "time SLEEP=20000 $1 bash /test/battery/see.sh c_$2 /b/battery/cubevol 20000 1 0:158:0" 2>&1 | grep -E "user" | sed "s/^/20 s, $2: /"; }
t "" without & t "OSD=1" with & wait; rm -f /b/look/[abc]_*

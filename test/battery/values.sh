export VALUES=1 HEADN=1 SLEEP=2000
cp /fw/rootfs/usr/bin/cubevol /tmp/stock; cp /b/battery/cubevol /tmp/new; bash /test/battery/see.sh warm /tmp/new 200 100 0:180:0 >/dev/null 2>&1
S="0:180:0,1000:180:0:12,3000:180:0:13,5000:180:0:12"; L="0:180:0,1000:180:0:12:11,3000:180:0:13:11,5000:180:0:12:11"
for v in stock new; do for r in 1 2; do bash /test/battery/see.sh v_${v}$r /tmp/$v 7000 1500 "$S" >/dev/null 2>&1 & bash /test/battery/see.sh l_${v}$r /tmp/$v 7000 1500 "$L" >/dev/null 2>&1 & done; done; wait
for k in v l; do for v in stock new; do cat /tmp/see_${k}_${v}?/log | grep -a ^value | sort | uniq > /tmp/$k.$v; echo "$k $v: $(wc -l < /tmp/$k.$v) different values"; done; diff /tmp/$k.stock /tmp/$k.new >/dev/null && echo "$k: same values" || diff /tmp/$k.stock /tmp/$k.new | head; done; head -4 /tmp/v.new

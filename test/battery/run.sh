#!/bin/bash
# run.sh : inside the container. Runs the stock and the patched service through the same situations, side by side.
export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; R=/tmp/root; mkdir -p $R/{lib,tmp,dev}
cp /fw/rootfs/lib/*.so* $R/lib/; cp -n /fw/rootfs/usr/lib/*.so* $R/lib/ 2>/dev/null
mips-mti-linux-gnu-gcc -EL -mips32r2 -std=gnu99 -O1 -w -shared -fPIC /test/battery/fake.c -o $R/lib/liblvgl.so -ldl || exit 1
cp /usr/bin/qemu-mipsel-static $R/qemu; cp /fw/rootfs/usr/bin/cubevol $R/stock; cp /b/battery/cubevol $R/new; chmod 755 $R/new; mknod -m 666 $R/dev/null c 1 3
one(){ # NAME BINARY END SCRIPT
  local D=/tmp/r_$1_$2; mkdir -p $D; cp -a $R/. $D/; env END=$3 SCRIPT=$4 ${TR:+TRACE=1} ${SL:+SLEEP=$SL} timeout -k 2 100 unshare -i chroot $D /qemu -cpu 74Kf -E LD_PRELOAD=/lib/liblvgl.so -E LD_LIBRARY_PATH=/lib /$2 > $D/log 2>&1; echo "exit $?" >> $D/log; }
# readings: 180=100% 160=75% 150=50% 140=25% 130=10% 120=critical ; charger 100=on
declare -A T=(
 [drain]="42000 0:180:0,8000:160:0,16000:150:0,24000:140:0,32000:130:0"
 [recover]="26000 0:160:0,7000:150:0,14000:160:0,20000:150:0"
 [charger]="60000 0:150:0,8000:150:100,15000:180:0,15400:180:100,20000:180:0,20800:180:100,22000:180:0"
 [startplugged]="14000 0:180:100,9000:180:0,9500:180:100"
 [startlow]="9000 0:130:0"
 [volume]="16000 0:180:0,8000:180:0:$VOL,8300:180:0"
 [chargeup]="52000 0:140:100,15000:150:100,42000:130:100,44000:150:100"
 [plugjump]="55000 0:150:0,4000:160:100,20000:180:100,30000:180:0,30600:180:100"
 [chargenoise]="55000 0:140:100,12000:150:100,24000:140:100,28000:150:100,40000:140:100"
 [chargefull]="55000 0:130:100,12000:180:100,45000:180:0"
 [shoulder1]="3000 0:180:0:$SH1"
 [shoulder2]="3000 0:180:0:$SH2"
 [pad]="3000 0:180:0:9"
 [critical]="16000 0:140:0,5000:120:0")
for n in ${ONLY:-${!T[@]}}; do set -- ${T[$n]}; one $n stock $1 "$2" & one $n new $1 "$2" & done; wait
# with the console's own drawing library: every name must resolve
for b in stock new; do D=/tmp/real_$b; cp -a $R $D; cp /fw/rootfs/usr/lib/liblvgl.so* $D/lib/; (cd $D; timeout 5 chroot $D /qemu -cpu 74Kf -E LD_BIND_NOW=1 -E LD_LIBRARY_PATH=/lib /$b > $D/log 2>&1; echo "real library, $b: exit $?, unresolved: $(grep -c "undefined symbol\|cannot open shared" $D/log)"; tail -2 $D/log | cut -c1-150) & done; wait
for n in ${ONLY:-drain recover charger startplugged startlow volume critical shoulder1 shoulder2 pad}; do for b in stock new; do echo "#### $n / $b"; ${SHOW:-grep -aE "^@|exit|rror"} /tmp/r_${n}_$b/log | head -${HEADN:-45}; done; done

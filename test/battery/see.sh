#!/bin/bash
# see.sh NAME BINARY END SHOTS SCRIPT : inside the container. Pictures of what the service draws, by the console's own drawing library -> /b/look/NAME_MS.raw
export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; S=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/mipsel-buildroot-linux-gnu/sysroot/usr/include; R=/tmp/see_$1; mkdir -p $R/{lib,tmp,dev,sys/block/mmcblk0}
[ -f /tmp/see.so ] || mips-mti-linux-gnu-gcc -EL -mips32r2 -std=gnu99 -O1 -w -shared -fPIC -DREAL -I$S -I$S/lvgl -I/test/battery/conf /test/battery/fake.c /test/battery/see.c -o /tmp/see.so -ldl || exit 1
[ -n "$JOYS" ] && cp /b/osd/joys.so $R/lib/; cp /fw/rootfs/lib/*.so* $R/lib/; cp /fw/rootfs/usr/lib/*.so* $R/lib/ 2>/dev/null; cp /tmp/see.so $R/lib/; [ -n "$OSD" ] && cp ${OSDBIN:-/b/osd/osd.so} $R/lib/osd.so; cp /usr/bin/qemu-mipsel-static $R/qemu; cp $2 $R/new; chmod 755 $R/new; mknod -m 666 $R/dev/null c 1 3
env OSD_ANY=1 END=$3 SHOTS=$4 SCRIPT=$5 SLEEP=${SLEEP:-8000} timeout -k 2 60 unshare -i chroot $R /qemu -cpu 74Kf -E LD_PRELOAD=${OSD:+/lib/osd.so:}/lib/see.so${JOYS:+:/lib/joys.so} -E LD_LIBRARY_PATH=/lib /new > $R/log 2>&1; echo "$1 exit $?"; grep -aE "${SHOW:-@|error|undefined|turned|osd}" $R/log | head -${HEADN:-12}; cp $R/tmp/osd.log /b/look/$1.osdlog 2>/dev/null
mkdir -p /b/look; for f in $R/tmp/shot_*.raw; do cp $f /b/look/$1_$(basename ${f#*shot_}); done

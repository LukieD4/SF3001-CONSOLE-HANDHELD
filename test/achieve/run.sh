#!/bin/bash
# inside sf3000-build: builds the test front end and the test program, then runs what is asked. /b = build, /out = build/achieve
set -e; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; X=mips-mti-linux-gnu-; C=/ra/deps/rcheevos; R=/tmp/root; mkdir -p $R/{lib,tmp,dev,achievements} /tmp/o
OUTDIR=/tmp/o; sed 's#/out/#/tmp/o/#g' /test/psx/build.sh > /tmp/b.sh; SRC=irq OUT=irqtest bash /tmp/b.sh > /dev/null; A=($(${X}nm /tmp/t.elf | awk '/ vbl$/{v=$1} / ticks$/{t=$1} END{print v, t}'))
echo ${A[0]} > /tmp/vbl; python3 -I /test/achieve/sets.py $R/achievements ${A[@]}
S="$(ls $C/src/*.c $C/src/rapi/*.c $C/src/rcheevos/*.c | grep -vE 'external|raintegration|rc_libretro') /ra/libretro-common/utils/md5.c"; mkdir -p /tmp/obj; cd /tmp/obj; for f in $S; do echo $f; done | xargs -P 8 -n 1 ${X}gcc -EL -mips32r2 -mtune=74kc -O2 -std=gnu99 -D_GNU_SOURCE -DRC_DISABLE_LUA -ffunction-sections -I$C/include -I$C/src -I/ra/libretro-common/include -c
${X}gcc -EL -mips32r2 -mtune=74kc -O2 -std=gnu99 -Wall -Wextra -D_GNU_SOURCE -I$C/include -I/port/files/achieve -I/ra/libretro-common/include -Wl,--gc-sections /test/achieve/achtest.c /port/files/achieve/achieve.c *.o -o $R/achtest -ldl -lrt -lm -lpthread
ls -l $R/achtest | awk '{print "test front end", $5, "bytes"}'; ls -l $R/achievements | awk 'NR>1{print $5, $9}'
cp -d /fw/rootfs/lib/*.so* /fw/rootfs/usr/lib/libz.so* $R/lib/; cp /b/cores4/pcsx4all_libretro.so $R/4all.so; cp /b/cores/pcsx_rearmed_libretro.so $R/rearmed.so; cp /tmp/o/irqtest.exe $R/; cp /usr/bin/qemu-mipsel-static $R/qemu; mknod -m 666 $R/dev/null c 1 3; mknod -m 666 $R/dev/urandom c 1 9; set +e
bash /test/achieve/$1

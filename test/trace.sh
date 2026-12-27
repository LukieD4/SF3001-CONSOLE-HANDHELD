#!/bin/bash
# Show where RetroArch crashes. Same set-up as run.sh, with a debugger attached.
sed 's|timeout -k 2 45 chroot $R /qemu|timeout -k 2 40 chroot $R /qemu -g 1234|; s|/out/log_|/tmp/log_|; s|^cd $R; \(.*\)|cd $R; \1|' /test/run.sh > /tmp/r.sh
sed -i 's|cp /b/retroarch /port|cp /b/retroarch.debug /tmp/dbg; cp /b/retroarch.debug /tmp/root/mnt/sdcard/retroarch/retroarch; cp /port|; s|/port/retroarch.cfg $R|/port/retroarch.cfg $R|' /tmp/r.sh
bash /tmp/r.sh "$@" > /tmp/o 2>&1 &
sleep 5
timeout 25 gdb-multiarch -batch -nx -ex 'set sysroot /tmp/root' -ex 'set pagination off' -ex 'target remote :1234' -ex continue -ex 'bt 12' -ex 'info registers pc ra a0 a1 v0 t9' -ex 'x/6i $pc-12' /b/retroarch.debug 2>&1 | grep -vE 'warning|^$' | tail -45

#!/bin/bash
# the start script's small helpers, run by the console's own shell
R=/tmp/shroot; mkdir -p $R/{bin,usr,tmp,proc,lib,dev,mnt/sdcard/retroarch/{logs,menu}}; cp /fw/rootfs/bin/* $R/bin/; cp -r /fw/rootfs/usr/bin $R/usr/; cp /fw/rootfs/lib/*.so* $R/lib/; chmod -R +x $R/bin $R/usr/bin; cp /usr/bin/qemu-mipsel-static $R/qemu; mount -t proc proc $R/proc; mknod -m 666 $R/dev/null c 1 3; mkdir -p $R/q; cp /b/launch/emuexec.so $R/
{ sed -n '/^RA=/,/^}/p;/^keep_logs/p;/^seconds/p;/^use()/,/^}/p;/^played()/,/^}/p' /port/launcher/start.sh; cat <<'X'
echo one > $LOG; keep_logs; echo two >> $LOG; keep_logs; keep_logs; echo three >> $LOG; echo b >> /tmp/osd.log; keep_logs; cmp $LOG $CARDLOG && echo "keep: same"; cat $RA/logs/battery.txt
GAME="/mnt/sdcard/PS/It's a \$game (Europe).cue"; FROM=$(($(seconds) - 75)); played; cat $RA/menu/session.txt $RA/menu/clock.txt; ls $RA/menu
GAME=; rm $RA/menu/*; played; ls $RA/menu
i=0; while [ $i -lt 60000 ]; do i=$((i + 1)); done; use; for P in /proc/[0-9]*/stat; do read -r A B C D E F G H I J K L M N O REST < $P; echo "$P: $A $B N=$N O=$O"; done; for P in /proc/[0-9]*/stat; do cat $P | cut -c1-90; done | head -3
X
} > $R/tmp/t.sh
chroot $R /qemu -cpu 74Kf -E LD_PRELOAD=/emuexec.so /bin/busybox sh /tmp/t.sh
echo "== the changed start-up line, as init runs it"; cp /opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/mipsel-buildroot-linux-gnu/sysroot/lib/libdl.so.2 $R/lib/ 2>/dev/null; python3 -c "
import sys; sys.path.insert(0,'/port/card')" ; L=$(sed -n 's/^null::respawn://p' /b/osd/inittab); echo "$L"; sed "s|/usr/bin/cubevol > /dev/console|/bin/busybox env > /tmp/envout|" <<< "$L" > $R/tmp/l.sh; sed -i '1s/^/exec /' $R/tmp/l.sh; mkdir -p $R/usr/lib; cp /b/osd/osd.so $R/usr/lib/; chroot $R /qemu -cpu 74Kf -E LD_PRELOAD=/emuexec.so /bin/busybox sh /tmp/l.sh; cat $R/tmp/envout

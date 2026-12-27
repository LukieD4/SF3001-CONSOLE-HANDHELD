#!/bin/bash
# rec_sizes.sh : inside the container. The recorder alone on a made-up screen, told menu > game > menu; and one that begins in a game. /out = build/mix
R=/tmp/root; mkdir -p $R/{lib,tmp,dev}; cp /fw/rootfs/lib/*.so* $R/lib/; cp /usr/bin/qemu-mipsel-static $R/qemu; cp /b/record/record_test $R/record; mknod -m 666 $R/dev/null c 1 3
cp /b/mix/fb.var /b/mix/fb.raw $R/tmp/
one() { D=/tmp/r_$1; cp -a $R $D; N=$1; [ $2 = game ] && cp /b/mix/fb_game.raw $D/tmp/fb.raw; chroot $D /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /record /tmp/$1.avi $2 2> /out/$1.txt & P=$!; shift 2
 for s in "$@"; do sleep 5; dd if=/b/mix/fb_$s.raw of=$D/tmp/fb.raw conv=notrunc bs=1M status=none; kill -$([ $s = game ] && echo USR2 || echo USR1) $P; done; sleep 5; kill -TERM $P; wait $P; echo "ended $?" >> /out/$N.txt; }
( one sizes menu game menu ) & ( one fromgame game menu ) & wait; cp /tmp/r_*/tmp/*.avi /out/; cat /out/sizes.txt /out/fromgame.txt

#!/bin/bash
# the console's own exFAT driver on a practice disk: save files, then cut the power (kill the driver) after different kinds of tidying
R=/tmp/r; mkdir -p $R/{dev,mnt,lib,usr/lib,etc}; cp /fw/rootfs/lib/*.so* $R/lib/ 2>/dev/null; cp -n /fw/rootfs/usr/lib/libfuse* $R/lib/ 2>/dev/null; cp /usr/bin/qemu-mipsel-static $R/qemu; cp /fw/rootfs/sbin/mount.exfat $R/mx; chmod 755 $R/mx; mount --bind /dev $R/dev; cp /fw/rootfs/bin/busybox $R/busybox; chmod 755 $R/busybox; mkdir -p $R/proc; mount --bind /proc $R/proc; ln -sf /proc/mounts $R/etc/mtab
strings -n 4 /fw/rootfs/sbin/mount.exfat 2>/dev/null | grep -iE "fuse-exfat|[0-9]+\.[0-9]+\.[0-9]+|usage" | head -4
try() { # NAME how
  python3 /test/exfat/img.py make $R/$1.img 32; mkdir -p $R/mnt/$1; L=$(losetup -f --show $R/$1.img) || { echo "== $1: no loop device"; return; }; ( chroot $R /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /mx -d $L /mnt/$1 > /tmp/$1.log 2>&1 & echo $! > /tmp/$1.pid ); M=$R/mnt/$1; for i in $(seq 40); do mountpoint -q $M && break; sleep .1; done
  mountpoint -q $M || { echo "== $1: no mount"; tail -5 /tmp/$1.log; losetup -d $L; return; }
  W=; mkdir $M/logs; head -c 700000 /dev/urandom > $M/logs/one.bin; head -c 300000 /dev/urandom > $M/two.bin; sync; sleep .3; eval "$2"; sleep .3; echo "== $1"; cp $R/$1.img /tmp/$1.cut; python3 /test/exfat/img.py check /tmp/$1.cut; kill $W 2>/dev/null; kill -9 $(cat /tmp/$1.pid); umount -l $M 2>/dev/null; sleep .2; losetup -d $L; }
cat > /tmp/grow.py <<'E'
import os,sys,time      # a file that stays open and grows, as the log and a recording do. how: none | sync | fsync, twice a second; third word: also close another small file now and then
f=os.open(sys.argv[1],os.O_WRONLY|os.O_CREAT); n=0
while 1:
    os.write(f,os.urandom(60000)); n+=1
    if sys.argv[2]=='sync': os.sync()
    if sys.argv[2]=='fsync': os.fsync(f)
    if len(sys.argv)>3 and n%3==0:
        g=os.open(sys.argv[3]+str(n),os.O_WRONLY|os.O_CREAT); os.write(g,b'x'*9000); os.close(g)
    time.sleep(.12)
E
G='python3 /tmp/grow.py $M/rec.bin'
case ${1:-all} in
a) try unmount 'umount $M; sleep .5'; try closed_nosync 'head -c 200000 /dev/urandom > $M/late.bin'; try deleted_nosync 'rm $M/two.bin'; try deleted_sync 'rm $M/two.bin; sync';;
b) try open_nosync "$G none & W=\$!; sleep 3"; try open_sync "$G sync & W=\$!; sleep 3"; try open_fsync "$G fsync & W=\$!; sleep 3";;
c) try open_others_nosync "$G none \$M/s & W=\$!; sleep 3"; try open_others_sync "$G sync \$M/s & W=\$!; sleep 3"; try open_others_fsync "$G fsync \$M/s & W=\$!; sleep 3";;
d) S='chroot $R /qemu -E LD_LIBRARY_PATH=/lib /busybox dd if=/dev/null of=/mnt/$1/settle conv=notrunc,fsync'
   try replaced_sync 'head -c 300000 /dev/urandom > $M/new.bin; mv -f $M/new.bin $M/two.bin; sync'; try replaced_settled "head -c 300000 /dev/urandom > \$M/new.bin; mv -f \$M/new.bin \$M/two.bin; $S; sync"; try deleted_settled "rm \$M/two.bin; $S; sync"
   try deleted_rdonly 'rm $M/two.bin; python3 -c "import os,sys; f=os.open(sys.argv[1],os.O_RDONLY); os.fsync(f)" $M/logs/one.bin';;
esac

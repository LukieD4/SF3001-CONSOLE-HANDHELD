# how much work the check is: every instruction of a picture counted (the difference between two runs), so that it does not depend on this PC
R=/tmp/root; cd $R; q() { chroot . /qemu -cpu 74Kf "$@" -E LD_LIBRARY_PATH=/lib /achtest - /$S 0 only:$N 2>&1; }
for S in usual biggest; do N=2000; q | grep -a "achieve\]" | sed "s/^/$S, on this PC: /"; done
count() { S=$1; N=$2; q -singlestep -d exec,nochain | grep -ac "^Trace"; }
for S in usual biggest none; do for N in 4 10; do count $S $N > /tmp/c_${S}_$N & done; done; wait
for S in usual biggest none; do a=$(cat /tmp/c_${S}_4); b=$(cat /tmp/c_${S}_10); echo "$S: $(( (b - a) / 6 )) instructions a picture ($a, $b)"; done

R=/tmp/root; cd $R; cat > /tmp/cal.c <<'C'
#include <stdio.h>
#include <time.h>
int main(void) { static unsigned m[4096]; unsigned i, r = 1, s = 0; struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a); for (i = 0; i < 40000000; i++) { r = r * 1103515245u + 12345u; if (m[r >> 20] & 1) s++; else s += m[(r >> 20) ^ 5]; } clock_gettime(CLOCK_MONOTONIC, &b); printf("%u: this PC does the known loop at %.2f ns a turn\n", s, ((b.tv_sec - a.tv_sec) * 1e9 + b.tv_nsec - a.tv_nsec) / 4e7); return 0; }
C
mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -static-libgcc /tmp/cal.c -o $R/cal -lrt && chroot . /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /cal
count() { timeout 80 chroot . /qemu -cpu 74Kf -singlestep -d exec,nochain -D /dev/stdout -E LD_LIBRARY_PATH=/lib /achtest - /usual 0 only:$1 2>/dev/null | wc -l; }
mknod -m 666 $R/dev/stdout p 2>/dev/null; rm -f $R/dev/stdout; ln -s /proc/self/fd/1 $R/dev/stdout; mkdir -p $R/proc; mount -t proc proc $R/proc 2>/dev/null
cat > /tmp/none.txt <<< x; (count 2 > /tmp/a) & (count 12 > /tmp/b) & wait; echo "usual list: $(cat /tmp/a) and $(cat /tmp/b) lines, $(( ($(cat /tmp/b) - $(cat /tmp/a)) / 10 )) instructions a picture (about 2000 of them are the test's own)"

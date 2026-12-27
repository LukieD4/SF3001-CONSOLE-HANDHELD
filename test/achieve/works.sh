# earned, kept, not twice, saved places, resets; both emulators
R=/tmp/root; one() { local n=$1; shift; cp -r $R /tmp/r_$n; ( cd /tmp/r_$n; mkfifo tmp/osd; exec 5<>tmp/osd; timeout 50 chroot . /qemu -cpu 74Kf -E LD_LIBRARY_PATH=/lib /achtest "$@" > /out/$n.txt 2>&1; echo "== $n: exit $?" >> /out/$n.txt; timeout 1 cat <&5 >> /out/$n.txt; echo "-- got.txt" >> /out/$n.txt; cat achievements/got.txt >> /out/$n.txt 2>/dev/null ) & }
one 4all /4all.so /irqtest.exe 900 again:700; one rearmed /rearmed.so /irqtest.exe 900 again:700
one state /4all.so /irqtest.exe 900 save:450 load:500; one jump /4all.so /irqtest.exe 900 save:250 jump:280 reset:290; cp $R/irqtest.exe $R/other.exe; one none /4all.so /other.exe 400
wait; for n in 4all rearmed state jump none; do echo "##### $n"; grep -aE "achieve\]|saved|loaded|jumped|reset$|exit|toast|got|^1 1" /out/$n.txt; done

R=/tmp/root; cp /b/cubetest.exe $R/irqtest.exe; q() { ( cd $1; shift; timeout 45 chroot . /qemu -cpu 74Kf "$@" 2>&1 ); }
q $R -E FIND=1 -E LD_LIBRARY_PATH=/lib /achtest /rearmed.so /irqtest.exe 300 | grep -a counts | tee /tmp/f | head -5; A=$(awk 'NR==1{print $2}' /tmp/f); [ -n "$A" ] || exit
rm -f $R/achievements/got.txt; python3 -I /test/achieve/sets.py $R/achievements $A $A; mkfifo $R/tmp/osd; exec 5<>$R/tmp/osd
q $R -E LD_LIBRARY_PATH=/lib /achtest /rearmed.so /irqtest.exe 900 save:450 load:500 again:800 | grep -aE "achieve\]|saved|loaded"; timeout 1 cat <&5; cat $R/achievements/got.txt

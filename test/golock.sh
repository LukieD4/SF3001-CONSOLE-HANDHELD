#!/bin/bash
# golock.sh NAME front|media "keys.py words" : the 18+ lock on the made-up card (lock_card.py build/lock/card). Pictures in build/lock/NAME
P=$(cd "$(dirname "$0")/.." && pwd -W); FW="${SF_FIRMWARE:-$(cat "$P/firmware-path.txt")}"; export MSYS_NO_PATHCONV=1; O=$P/build/lock/$1; mkdir -p $O; rm -f $O/shot_*; S="$3"; [ "$2" = player ] || [ -n "$RAW" ] || S=$(python $P/test/keys.py "$3" ${FIRST:-20})
docker run --rm --network none --cap-add SYS_ADMIN --security-opt apparmor=unconfined -e WHO="$WHO" -e ARGS="$ARGS" -e RUN="$RUN" -e AT="$AT" -e PRE="$PRE" -e POST="$POST" -e LINES_="$LINES_" -v "$FW:/fw:ro" -v "$P/build:/b:ro" -v "$P/port:/port:ro" -v "$P/test:/test:ro" -v "$O:/out" sf3000-build bash /test/lock.sh "$1" "$2" "$S"
[ -n "$RAW" ] && true; python $P/test/view.py $O > /dev/null

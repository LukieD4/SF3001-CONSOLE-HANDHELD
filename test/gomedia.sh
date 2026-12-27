#!/bin/bash
# gomedia.sh NAME KIND PATH "keys.py words"
P=$(cd "$(dirname "$0")/.." && pwd -W); FW="${SF_FIRMWARE:-$(cat "$P/firmware-path.txt")}"; export MSYS_NO_PATHCONV=1; mkdir -p $P/build/media_$1; rm -f $P/build/media_$1/shot_*
docker run --rm --network none --cap-add SYS_ADMIN --security-opt apparmor=unconfined -e BLINK="$BLINK" -e QEMUX="$QEMUX" -e REAL="$REAL" -e FAKEP="$FAKEP" -e places="$places" -e reader="$reader" -e film="$film" -e settings="$settings" -e OSDSEQ="$OSDSEQ" -e XENV="$XENV" -e PRE="$PRE" -e POST="$POST" -e LIMIT="$LIMIT" -e STEP="$STEP" -e FAKES="$FAKES" -e LINES_="$LINES_" -v "$FW:/fw:ro" -v "$P/build:/b:ro" -v "$P/build/samples:/s:ro" -v "$P/port:/port:ro" -v "$P/test:/test:ro" -v "$P/build/media_$1:/out" sf3000-build bash /test/media.sh "$1" "$2" "$3" "$(python $P/test/keys.py "$4")"
python $P/test/view.py $P/build/media_$1 > /dev/null

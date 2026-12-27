#!/bin/bash
# go.sh NAME SCRIPT [args] : run one test container
N=$1; shift; P=$(cd "$(dirname "$0")/.." && pwd -W); FW="${SF_FIRMWARE:-$(cat "$P/firmware-path.txt")}"; export MSYS_NO_PATHCONV=1
docker run --rm -e PRE="$PRE" -e FAST="$FAST" -e PLAYER="$PLAYER" -e SETTINGS="$SETTINGS" -e RABIN="$RABIN" -e XENV="$XENV" --network none --cap-add SYS_ADMIN --security-opt apparmor=unconfined -v "$FW:/fw:ro" -v "$P/build:/b:ro" -v "$P/port:/port:ro" -v "$P/test:/test:ro" -v "$P/build/${OUT:-test}:/out" sf3000-build bash /test/run.sh $N "$@"

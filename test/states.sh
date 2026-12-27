#!/bin/bash
# states.sh [CORE GAME PICTURES] : saved places of pcsx4all, see test/psx4all/states.sh
P=$(cd "$(dirname "$0")/.." && pwd -W); export MSYS_NO_PATHCONV=1; mkdir -p $P/build/states
docker run --rm --network none -e ATS="$ATS" -e OFTEN="$OFTEN" --cap-add SYS_ADMIN --security-opt apparmor=unconfined -v sf3000-sdk:/opt/sdk:ro -v sf3000-work:/work:ro -v "${SF_FIRMWARE:-$(cat "$P/firmware-path.txt")}:/fw:ro" -v "$P/build:/b:ro" -v "$P/test:/test:ro" -v "$P/build/states:/out" sf3000-build bash /test/psx4all/states.sh "$@"

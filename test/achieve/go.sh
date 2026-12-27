#!/bin/bash
# go.sh works.sh|cost.sh : the achievements trial on the PC
cd "$(dirname "$0")/../.."; W=$(pwd -W); export MSYS_NO_PATHCONV=1; mkdir -p build/achieve
docker run --rm --network none --cap-add SYS_ADMIN --security-opt apparmor=unconfined -v sf3000-sdk:/opt/sdk:ro -v "$W/downloads/RetroArch:/ra:ro" -v "$W/port:/port:ro" -v "$W/test:/test:ro" -v "$W/build:/b:ro" -v "$W/build/achieve:/out" -v "${SF_FIRMWARE:-$(cat firmware-path.txt)}:/fw:ro" sf3000-build bash /test/achieve/run.sh $1

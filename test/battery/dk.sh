#!/bin/bash
# dk.sh SCRIPT ARGS: run a script of this folder in the build container (from the project folder)
export MSYS_NO_PATHCONV=1; W=$(pwd -W); FW="${SF_FIRMWARE:-$(cat "$W/firmware-path.txt")}"; S=$1; shift
docker run --rm --privileged --network none -v sf3000-sdk:/opt/sdk:ro -v "$FW:/fw:ro" -v "$W/port:/port:ro" -v "$W/test:/test:ro" -v "$W/build:/b" sf3000-build bash /test/battery/$S "$@"

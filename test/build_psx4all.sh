#!/bin/bash
# build_psx4all.sh : pcsx4all (build/emus/gameblabla, from github.com/gameblabla/pcsx4all) as a core in build/cores4
cd "$(dirname "$0")/.."; W=$(pwd -W); export MSYS_NO_PATHCONV=1; mkdir -p build/cores4
docker run --rm --network none -e LINES_ -e MORE="$MORE" -v sf3000-sdk:/opt/sdk:ro -v sf3000-work:/work:ro -v "$W/build/emus/gameblabla:/src:ro" -v "$W/port:/port:ro" -v "$W/build/cores4:/out" sf3000-build bash /port/psx4all/build.sh

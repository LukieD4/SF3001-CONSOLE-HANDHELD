#!/bin/bash
export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; W=$(pwd -W); mkdir -p build/media
docker run --rm --network none -v sf3000-sdk:/opt/sdk:ro -v "$W/port:/port:ro" -v "$W/build/front:/assets:ro" -v "$W/build/media:/out" sf3000-build bash /port/media/build.sh > build/media/log.txt 2>&1
grep -E "error|undefined|fatal" build/media/log.txt | head -${1:-60}; grep "warning" build/media/log.txt | grep -v third/ | head -${2:-30}; tail -8 build/media/log.txt

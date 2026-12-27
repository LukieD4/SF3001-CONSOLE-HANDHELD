#!/bin/bash
# from the project folder: the menu and the media program with the lock, into build/lock, so that build/front and build/media stay as they are
export MSYS_NO_PATHCONV=1; W=$(pwd -W); mkdir -p build/lock; python port/bump.py; (cd port/front && python assets.py ../../build/lock) || exit 1
docker run --rm --network none -v sf3000-sdk:/opt/sdk:ro -v "$W/port:/port:ro" -v "$W/build/lock:/out" -v "$W/build/lock:/assets" sf3000-build bash -c 'bash /port/front/build.sh; bash /port/media/build.sh' > build/lock/log.txt 2>&1
grep -E "error|undefined|fatal" build/lock/log.txt | head -40; grep warning build/lock/log.txt | grep -v third/ | head -20; ls -la build/lock/front build/lock/media

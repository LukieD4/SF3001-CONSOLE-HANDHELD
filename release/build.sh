#!/bin/bash
# build.sh SOURCES SDK WORK OUT : builds every program of the console into OUT. The build number is the one in port/build_number.h; this script does not raise it.
# SOURCES has RetroArch and pcsx_rearmed. SDK and WORK are folders or Docker volumes. Python needs numpy and pillow.
set -e; export MSYS_NO_PATHCONV=1; cd "$(dirname "$0")/.."; W=$(pwd -W 2>/dev/null || pwd); SRC=$1 SDK=$2 WORK=$3 OUT=$4; PY=$(command -v python3 || command -v python); python -V > /dev/null 2>&1 && PY=python
mkdir -p "$OUT"/{front,osd,media,record,cores,launcher}
(cd port/front && $PY assets.py "$OUT/front" > /dev/null); PYTHONIOENCODING=utf-8 $PY port/lang/make.py "$OUT/lang.txt" || exit 1; $PY port/osd/icons.py "$OUT/osd/icons.h" > /dev/null
part() { local name=$1 script=$2; shift 2; docker run --rm --network none -v "$SDK:/opt/sdk:ro" -v "$W/port:/port:ro" -v "$W/test:/test:ro" "$@" sf3000-build bash $script > "$OUT/$name.log" 2>&1 || { echo "$name failed:"; tail -30 "$OUT/$name.log"; return 1; }; echo "$name built"; }
part retroarch "/port/build.sh fresh" -v "$WORK:/build" -v "$SRC/RetroArch:/src:ro" -v "$OUT:/out" & A=$!
part pcsx "/port/build_psx.sh fresh" -v "$WORK:/build" -v "$SRC/pcsx_rearmed:/src:ro" -v "$OUT/cores:/out" & B=$!
part front /port/front/build.sh -v "$OUT/front:/out"
part media /port/media/build.sh -v "$OUT/front:/assets:ro" -v "$OUT/media:/out"
part record /port/record/build.sh -v "$OUT/record:/out"
part osd /port/osd/build.sh -v "$OUT/osd:/out"
part launcher /port/launcher/build.sh -v "$OUT/launcher:/out"
wait $A; wait $B

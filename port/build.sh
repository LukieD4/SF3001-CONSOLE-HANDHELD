#!/bin/bash
# Runs inside the sf3000-build container. /src = RetroArch (read-only), /port = this folder, /build = work volume, /out = result
set -e
export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH
if [ "$1" = fresh ] || [ ! -d /build/ra ]; then
  rm -rf /build/ra && mkdir -p /build/ra
  tar -C /src --exclude=.git --exclude=pkg --exclude=media --exclude=ui/drivers/qt -cf - . | tar -C /build/ra --no-same-owner -xf -
  python3 -I /port/apply.py /build/ra
else
  for f in $(cd /port/files && find . -type f); do cmp -s /port/files/$f /build/ra/$f || cp /port/files/$f /build/ra/$f; done
fi
cd /build/ra
make -f Makefile.sf3000 -j"$(nproc)" -k > /build/build.log 2>&1 && ok=1 || ok=0
grep -nE 'error:|undefined reference|No rule|Error [0-9]|cannot find' /build/build.log | head -40
grep -nE 'sf3000.*warning' /build/build.log | head -20
[ $ok = 1 ] || { tail -5 /build/build.log; exit 1; }
cp retroarch /out/retroarch.debug && mips-mti-linux-gnu-strip --strip-unneeded -o /out/retroarch retroarch
file /out/retroarch; ls -l /out/retroarch
mips-mti-linux-gnu-readelf -d /out/retroarch | grep NEEDED

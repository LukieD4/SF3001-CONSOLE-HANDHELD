#!/bin/bash
# inside sf3000-build: /port, /out = build/media, /assets = build/front (assets.py has already run)
set -e; T=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot; export PATH=$T/bin:$PATH; S=$T/mipsel-buildroot-linux-gnu/sysroot/usr; cd /assets
mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -ffast-math -Wall -Wextra -Wno-misleading-indentation -Wno-deprecated-declarations -I/assets -I/port/front -I/port/media/third -I$S/include/freetype2 -o /out/media /port/media/media.c -lfreetype -ljpeg -lz -ldl -lm -lpthread
mips-mti-linux-gnu-strip /out/media; ls -l /out/media; mips-mti-linux-gnu-readelf -d /out/media | grep NEEDED

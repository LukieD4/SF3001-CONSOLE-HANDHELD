#!/bin/bash
# inside sf3000-build: /port, /out = build/front (assets.py has already run)
set -e; T=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot; export PATH=$T/bin:$PATH; cd /out
mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -ffast-math -Wall -Wextra -I/out -I/port/front -I$T/mipsel-buildroot-linux-gnu/sysroot/usr/include/freetype2 -o front /port/front/front.c -ldl -lm -lpthread
mips-mti-linux-gnu-strip front; ls -l front; mips-mti-linux-gnu-readelf -d front | grep NEEDED
